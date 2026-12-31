#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <lvgl.h>

#include "bsp/bsp.h"
#include "bsp/input.h"
#include "ui/layout/layout.h"
#include "ui/screens/placeholder.h"
#include "ui/screens/now_playing.h"
#include "ui/screens/fault_overlay.h"
#include "ui/nav.h"
#include "services/prefs.h"
#include "services/display_recovery.h"
#include "services/portal.h"
#include "services/screenshot.h"
#include "services/ota.h"
#include "services/rooms.h"
#include "services/status.h"
#include "services/fw_version.h"
#include "services/diag.h"
#include "services/tls_mem.h"
#include "services/wifi_roam.h"
#include "services/release/state.h"
#include "services/release/device/update_task.h"
#include "services/release/device/health.h"
#include "services/input_activity.h"
#include "services/task_stacks.h"
#include "app/sonos/state.h"
#include "app/sonos/discovery.h"
#include "app/sonos/soap.h"
#include "app/sonos/playback.h"
#include "app/sonos/art.h"
#include "app/lyrics/service.h"
#include "app/sonos/favorites.h"
#include "app/sonos/eventing.h"

/* ── Task configuration ─────────────────────────────────────────────────────
 *
 * ui_task    — core 1, owns ALL lv_* calls.  Never call LVGL from any other task.
 * cmd_task   — core 0, drains user commands; higher priority than sonos_task so
 *              a tap preempts an in-flight poll and executes immediately.
 * sonos_task — core 0, SSDP discovery + topology polling loop.
 * event_task — core 0, GENA subscriptions + NOTIFY listener (eventing.cpp);
 *              while healthy, sonos_task's steady-state polls are suspended.
 * web_task   — core 0, runs WebServer::handleClient loop for screenshot + OTA.
 */

static constexpr uint32_t kUiTaskStackBytes    = 12 * 1024;
static constexpr uint32_t kSonosTaskStackBytes = 8 * 1024;   // peak 5.0 KB
static constexpr uint32_t kCmdTaskStackBytes    = 6 * 1024;   // peak 3.5 KB
static constexpr uint32_t kWebTaskStackBytes    = 6 * 1024;   // peak 3.4 KB
static constexpr UBaseType_t kUiTaskPriority    = 5;
static constexpr UBaseType_t kCmdTaskPriority   = 4;   // above sonos_task so commands preempt polls
static constexpr UBaseType_t kSonosTaskPriority = 3;

// Queue for worker → UI results (placeholder — actual message type defined per change)
static QueueHandle_t s_worker_to_ui = nullptr;
static constexpr uint32_t kWorkerQueueDepth = 8;
static constexpr uint32_t kWorkerQueueItemBytes = 64;  // placeholder size

static bool s_wifi_ok = false;
static WebServer s_web_server(80);

// Pointer to the active screen (used to guard intent delivery)
static lv_obj_t* volatile s_active_scr = nullptr;

// Last playback version seen by the UI task; used to detect state changes
static uint32_t s_playback_version = 0;

// ── Encoder long-press / factory-reset state (UI task only) ─────────────────
static bool        s_btn_held      = false;
static uint32_t    s_btn_down_ms   = 0;
static lv_obj_t*   s_reset_overlay = nullptr;
static lv_timer_t* s_reset_timer   = nullptr;

// ── OTA overlay (UI task only) ────────────────────────────────────────────────
static lv_obj_t*   s_ota_overlay   = nullptr;

// Fires every 1 s while the encoder button is held.
// Creates / updates the countdown overlay after kResetCountdownStartMs,
// triggers factory_reset() at kResetTotalMs.  All LVGL calls run on core 1.
static void reset_tick(lv_timer_t*) {
    if (!s_btn_held) return;

    uint32_t elapsed = millis() - s_btn_down_ms;

    if (elapsed >= prefs::kResetTotalMs) {
        prefs::factory_reset();  // clears NVS, calls ESP.restart() — never returns
        return;
    }

    if (elapsed >= prefs::kResetCountdownStartMs) {
        uint32_t rem = (prefs::kResetTotalMs - elapsed) / 1000;

        if (!s_reset_overlay) {
            s_reset_overlay = lv_obj_create(lv_layer_top());
            lv_obj_set_size(s_reset_overlay, LV_PCT(100), LV_PCT(100));
            lv_obj_set_style_bg_color(s_reset_overlay, lv_color_black(), 0);
            lv_obj_set_style_bg_opa(s_reset_overlay, LV_OPA_70, 0);
            lv_obj_set_style_border_width(s_reset_overlay, 0, 0);
            lv_obj_clear_flag(s_reset_overlay, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t* lbl = lv_label_create(s_reset_overlay);
            lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
            lv_label_set_text_fmt(lbl, "Hold to reset\n%u s", (unsigned)rem);
            lv_obj_center(lbl);
        } else {
            lv_obj_t* lbl = lv_obj_get_child(s_reset_overlay, 0);
            if (lbl) lv_label_set_text_fmt(lbl, "Hold to reset\n%u s", (unsigned)rem);
        }
    }
}

/* ── Web task (core 0) ──────────────────────────────────────────────────────
 *
 * Serves /screenshot and /update via the Arduino WebServer.
 * Runs only when s_wifi_ok is true (started in setup() after WiFi connects).
 */
static void web_task(void* /*arg*/) {
    for (;;) {
        s_web_server.handleClient();
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

/* ── Command task (core 0, priority above sonos_task) ───────────────────────
 *
 * Blocks until enqueue_command/enqueue_volume_delta notifies it, then drains
 * the command queue (transport, volume, mute, grouping, favorites) against the
 * home room speaker.  Because it outranks sonos_task on core 0, a user command
 * preempts an in-flight poll and executes within tens of ms instead of waiting
 * for the poll's SOAP calls to finish.  After draining it nudges sonos_task to
 * re-poll so the display reflects the new state quickly.
 */
static void cmd_task(void* /*arg*/) {
    sonos::playback::set_cmd_notify_task(xTaskGetCurrentTaskHandle());
    for (;;) {
        uint32_t bits = 0;
        xTaskNotifyWait(0, UINT32_MAX, &bits, portMAX_DELAY);
        SonosState st = sonos::state::snapshot();
        if (st.home_room_idx < 0 || st.home_room_idx >= (int)st.speakers.size()) continue;
        const SpeakerInfo& speaker = st.speakers[st.home_room_idx];
        bool did_cmd    = false;
        bool did_volume = false;

        // Transport / grouping / favorites — drain immediately, no debounce
        if (bits & sonos::playback::kNotifyCommand) {
            sonos::playback::drain_commands(speaker);
            did_cmd = true;
        }

        // Volume — 80ms quiet-window debounce; 150ms cap so audio tracks during sustained spin
        if (bits & sonos::playback::kNotifyVolume) {
            uint32_t spin_start = millis();
            uint32_t extra;
            while (xTaskNotifyWait(0, UINT32_MAX, &extra, pdMS_TO_TICKS(80)) == pdTRUE) {
                bits |= extra;
                if (!(extra & sonos::playback::kNotifyVolume)) break;
                if (millis() - spin_start >= 150) break;
            }
            // Handle any command that arrived during the debounce window
            if (bits & sonos::playback::kNotifyCommand) {
                sonos::playback::drain_commands(speaker);
                did_cmd = true;
            }
            sonos::playback::flush_volume(speaker);
            did_volume = true;
        }

        if (did_volume || did_cmd) sonos::playback::notify_poll_task();
    }
}

/* ── Sonos task (core 0) ────────────────────────────────────────────────────
 *
 * Runs SSDP discovery + zone-group topology refresh on boot, then repeats
 * every kDiscoveryIntervalMs.  Results are published to sonos::state (mutex-
 * protected); the UI task reads state via sonos::state::snapshot().
 */
static void sonos_task(void* /*arg*/) {
    // Register this task as the boost-repoll target; cmd_task notifies us after a command
    sonos::playback::set_poll_notify_task(xTaskGetCurrentTaskHandle());

    uint8_t  s_volume_skip       = 0;
    uint32_t s_last_heap_log_ms  = 0;
    uint32_t s_last_pos_resync_ms = 0;    // event mode: last GetPositionInfo resync
    uint32_t s_home_room_unresolved_since_ms = 0;  // 0 = resolved; else when it first went missing
    bool     s_favorites_loaded  = false; // latches once fetch succeeds — avoids
                                           // a FavoritesState deep-copy every poll

    for (;;) {
        sonos::discovery::run_cycle();

        // Heap observability for long-unattended runs: logging only, never acts on
        // this — a slow leak should be diagnosable from serial history, not papered
        // over by a self-triggered reboot.
        if (millis() - s_last_heap_log_ms >= 60000) {
            s_last_heap_log_ms = millis();
            Serial.printf("[Heap] free=%u min_free=%u\n",
                          (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
        }
        SonosState st = sonos::state::snapshot();
        uint32_t cycle_start_ms = millis();
        while (millis() - cycle_start_ms < sonos::discovery::kDiscoveryIntervalMs) {
            if (st.home_room_idx >= 0) {
                s_home_room_unresolved_since_ms = 0;  // resolved — clear retry backoff
                const SpeakerInfo& hr = st.speakers[st.home_room_idx];

                // When home room is a group member, poll the coordinator for track info.
                // Members mirror transport state but their GetPositionInfo returns
                // x-rincon:<coordinator> instead of actual track metadata.
                {
                    sonos::PlaybackState pb_cur = sonos::playback::snapshot();
                    const SpeakerInfo* poll_target = &hr;
                    if (!pb_cur.group_coordinator_uuid.isEmpty() &&
                        pb_cur.group_coordinator_uuid != hr.uuid) {
                        for (const auto& sp : st.speakers) {
                            if (sp.uuid == pb_cur.group_coordinator_uuid) {
                                poll_target = &sp;
                                break;
                            }
                        }
                    }
                    if (!sonos::eventing::healthy()) {
                        // Fallback mode — GENA subscriptions down: full-state polling
                        // at the pre-eventing cadence is the sole state source.
                        sonos::playback::poll(*poll_target);
                        // Volume: always home room, but only every 4th cycle (saves ~200ms/cycle)
                        // TODO(cleanup): skip poll_volume when poll_target == &hr (standalone) —
                        //   poll() already called GetVolume on the same speaker that cycle, making
                        //   this a redundant 2-SOAP-call round-trip; only needed for group members.
                        if (++s_volume_skip >= 4) {
                            s_volume_skip = 0;
                            const SpeakerInfo* vol_src = (poll_target != &hr) ? &hr : poll_target;
                            sonos::playback::poll_volume(*vol_src);
                        }
                    } else {
                        // Event mode — transport/metadata/volume/mute arrive by push.
                        // The only residual poll is a position resync: position is not
                        // evented. Runs on evented transport/track changes (flag), after
                        // user commands (boost wakes this loop), and every 30s while
                        // Playing to correct interpolation drift.
                        bool resync = sonos::playback::take_position_resync();
                        bool playing = pb_cur.transport_state == sonos::TransportState::Playing;
                        if (!resync && playing &&
                            millis() - s_last_pos_resync_ms >= 30000) {
                            resync = true;
                        }
                        if (resync) {
                            sonos::playback::poll_position(*poll_target);
                            s_last_pos_resync_ms = millis();
                        }
                    }
                }

                // Fetch favorites after each successful poll until it succeeds once.
                // Retrying on every cycle (instead of a fire-once flag set before the
                // call) means a failed first attempt — e.g. a transient hiccup during
                // boot — doesn't abandon favorites permanently. The local latch avoids
                // re-checking favorites::snapshot() (a full FavoritesState deep-copy)
                // on every ~2s poll for the rest of the device's uptime once loaded.
                if (!s_favorites_loaded) {
                    favorites::fetch(hr);
                    s_favorites_loaded = favorites::snapshot().fetched;
                }

                // Signal art_task when URI changes — art_task runs at lower priority
                {
                    sonos::PlaybackState pb  = sonos::playback::snapshot();
                    ArtState             art_cur = art::snapshot();
                    if (!pb.album_art_uri.isEmpty() ? pb.album_art_uri != art_cur.uri
                                                    : !art_cur.uri.isEmpty()) {
                        art::notify_new_uri();     // new art, or art that must now be cleared
                    }
                    // Signal lyrics task when the track identity changes. The task
                    // itself de-dupes and caches negatives, so a bare notify on any
                    // identity mismatch is safe and cheap. Compare against the held
                    // key only — never snapshot() here, which would deep-copy the
                    // whole lyric doc every poll.
                    if (lyrics::service::enabled() && !pb.title.isEmpty() &&
                        lyrics::service::track_key(pb) != lyrics::service::published_track_key()) {
                        lyrics::service::notify_new_track();
                    }
                }
                // Use task notification instead of plain delay: enqueue_command()
                // notifies us, so we wake immediately when a command arrives instead
                // of waiting the full poll interval.
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(sonos::playback::poll_interval_ms()));
                // A home-room change requests an out-of-cycle topology refresh so
                // the coordinator this device polls/subscribes/fetches-art from is
                // re-derived for the NEW room now, not up to kDiscoveryIntervalMs
                // later. Runs here on core 0 (SOAP I/O off the interface task).
                if (sonos::discovery::take_topology_refresh())
                    sonos::discovery::refresh_topology_via_soap();
                // Re-snapshot so a freshly resolved home room is picked up mid-cycle
                st = sonos::state::snapshot();
            } else {
                // Home room absent from this discovery cycle (e.g. a battery Sonos
                // Roam that was asleep). Retry discovery on a short cadence — fast at
                // first, then backing off — instead of idling the full
                // kDiscoveryIntervalMs, so the controller recovers within seconds of
                // the speaker rejoining. Break to re-run discovery immediately.
                if (s_home_room_unresolved_since_ms == 0)
                    s_home_room_unresolved_since_ms = millis();
                uint32_t unresolved_for = millis() - s_home_room_unresolved_since_ms;
                uint32_t retry_ms =
                    (unresolved_for < sonos::discovery::kHomeRoomFastWindowMs)
                        ? sonos::discovery::kHomeRoomFastRetryMs
                        : sonos::discovery::kHomeRoomSlowRetryMs;
                Serial.printf("[Playback] no home room — retrying discovery in %lus\n",
                              (unsigned long)(retry_ms / 1000));
                vTaskDelay(pdMS_TO_TICKS(retry_ms));
                break;
            }
        }
    }
}

/* ── UI task (core 1) ───────────────────────────────────────────────────────
 *
 * Owns the LVGL event loop. Never yields to blocking I/O.
 * Drains:
 *   • lv_timer_handler()
 *   • bsp::pop_event()  → delivers intents to active screen
 *   • s_worker_to_ui queue (placeholder — consumed but not yet acted on)
 */
static void ui_task(void* /*arg*/) {
    lv_init();
    bsp::display_init();
    bsp::input_init();

    lv_obj_t* scr = screens::now_playing_create();
    lv_screen_load(scr);
    s_active_scr = scr;
    screens::now_playing_init_art();

    display_recovery::take();   // anything raised before the panel existed needs no rebuild
    bsp::backlight(200);

    // Event loop
    for (;;) {
        release::health::heartbeat();
        // Show a static overlay the moment a firmware write begins and quiesce all
        // further rendering — flash writes are CPU-intensive and stall mid-flush,
        // so zero dirty regions == zero flicker during the update.
        if (ota::is_active()) {
            if (!s_ota_overlay) {
                s_ota_overlay = lv_obj_create(lv_layer_top());
                lv_obj_set_size(s_ota_overlay, LV_PCT(100), LV_PCT(100));
                lv_obj_set_style_bg_color(s_ota_overlay, lv_color_black(), 0);
                lv_obj_set_style_bg_opa(s_ota_overlay, LV_OPA_COVER, 0);
                lv_obj_set_style_border_width(s_ota_overlay, 0, 0);
                lv_obj_remove_flag(s_ota_overlay, LV_OBJ_FLAG_SCROLLABLE);
                lv_obj_add_flag(s_ota_overlay, LV_OBJ_FLAG_CLICKABLE);
                lv_obj_t* lbl = lv_label_create(s_ota_overlay);
                lv_label_set_text(lbl, "Updating firmware\nDo not power off");
                lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
                lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
                lv_obj_center(lbl);
            }
            lv_timer_handler();
            vTaskDelay(pdMS_TO_TICKS(16));
            continue;
        }
        if (s_ota_overlay) {
            // A failed or aborted update: remove the notice and repaint the screen
            // underneath. (A successful update reboots and never gets here.)
            lv_obj_delete(s_ota_overlay);
            s_ota_overlay = nullptr;
            lv_obj_invalidate(lv_screen_active());
        }

        // A flash write may have shifted the panel's scan-out. Rebuild now, unless the
        // screen is dark: the wake path rebuilds before the backlight comes on, and the
        // request stays pending until then. Never mid-firmware-write (handled above).
        // A settings-write request waits while the settings screen, its pickers or the
        // favorites screen is open, and runs once when the last closes (no blank after
        // every toggle). Other reasons run immediately.
        if (!screens::now_playing_is_idle() &&
            !(display_recovery::peek() == display_recovery::Reason::kSettings &&
              screens::now_playing_modal_open())) {
            const display_recovery::Reason r = display_recovery::take();
            if (r != display_recovery::Reason::kNone) display_recovery::rebuild_now(r);
        }

        // If idle and a touch is active, wake the display and suppress this touch
        // (handled in the BSP touch callback via now_playing_consume_wake_touch()).
        if (screens::now_playing_is_idle()) {
            lv_indev_t* indev = lv_indev_get_next(nullptr);
            if (indev && lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED) {
                screens::now_playing_wake_from_touch();
            }
        }

        {
            lv_indev_t* touch_indev = lv_indev_get_next(nullptr);
            if (touch_indev && lv_indev_get_state(touch_indev) == LV_INDEV_STATE_PRESSED) input_activity::note();
        }

        uint32_t next_ms = lv_timer_handler();
        screenshot::poll(); // services pending screenshot requests from web_task

        // Drain input events.
        bsp::InputEvent evt;
        while (bsp::pop_event(evt)) {
            input_activity::note();
            switch (evt.intent) {
                case bsp::Intent::VolumeDelta: {
                    if (nav::has_modal()) {
                        nav::navigate(-evt.value);
                    } else {
                        sonos::playback::enqueue_volume_delta(-evt.value);  // negate: CW = up; updates s_desired_volume
                        sonos::PlaybackState pb = sonos::playback::snapshot();  // returns desired volume
                        screens::now_playing_update_volume_arc((int)pb.volume);
                    }
                    break;
                }
                case bsp::Intent::EncoderButtonDown:
                    s_btn_held    = true;
                    s_btn_down_ms = millis();
                    if (!s_reset_timer)
                        s_reset_timer = lv_timer_create(reset_tick, 1000, nullptr);
                    break;
                case bsp::Intent::EncoderButtonUp:
                    s_btn_held = false;
                    if (s_reset_timer)   { lv_timer_delete(s_reset_timer);    s_reset_timer = nullptr; }
                    if (s_reset_overlay) { lv_obj_delete(s_reset_overlay); s_reset_overlay = nullptr; }
                    if (millis() - s_btn_down_ms < prefs::kMuteShortPressMs) {
                        if (nav::has_modal()) {
                            if (nav::has_selection()) nav::select();
                        } else {
                            sonos::PlaybackState pb = sonos::playback::snapshot();
                            bool playing = pb.transport_state == sonos::TransportState::Playing;
                            sonos::playback::enqueue_command(
                                playing ? sonos::PlaybackCommand::Pause : sonos::PlaybackCommand::Play);
                            sonos::playback::optimistic_transport(
                                playing ? sonos::TransportState::Paused : sonos::TransportState::Playing);
                            screens::now_playing_dim_transport();
                        }
                    }
                    break;
                default:
                    (void)evt;
                    break;
            }
        }

        // Drain worker queue (results arrive here once Sonos etc. exist)
        uint8_t worker_msg[kWorkerQueueItemBytes];
        while (xQueueReceive(s_worker_to_ui, worker_msg, 0) == pdTRUE) {
            // Placeholder: ignore
        }

        // Update now-playing screen when playback state changes
        {
            sonos::PlaybackState pb = sonos::playback::snapshot();
            if (pb.version != s_playback_version) {
                // Only mark this version consumed if the screen actually painted.
                // While a modal overlay covers now-playing, now_playing_update()
                // returns false without touching the labels; leaving the version
                // pending makes the text catch up the instant the overlay closes,
                // instead of the bump being lost (stale text after a room change).
                if (screens::now_playing_update(pb))
                    s_playback_version = pb.version;
            }
        }

        // Apply freshly decoded album art independently of playback-state
        // changes. Under eventing, pb.version can stay quiescent for tens of
        // seconds between events, so gating art application on it left a
        // decoded frame unshown until the next bump. This is idempotent and
        // cheap when the art version is unchanged.
        screens::now_playing_refresh_art();

        // Apply freshly fetched lyrics independently of playback-state changes,
        // same rationale as art: the lyrics task publishes asynchronously.
        // Idempotent and cheap when the lyrics version is unchanged.
        screens::now_playing_refresh_lyrics();

        // Diagnose connectivity faults and show/hide the fault status layer
        // (no WiFi / no Sonos / home room offline), with silent auto-recovery.
        // Cheap and internally throttled; safe to call every tick on the UI task.
        screens::fault_overlay_tick();

        // Yield up to one LVGL refresh period. Encoder/button events are ISR-driven
        // so nothing is missed; LVGL governs render cadence via LV_DEF_REFR_PERIOD.
        uint32_t delay_ms = (next_ms < 1) ? 1 : (next_ms > 16 ? 16 : next_ms);
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}

/* ── Arduino entry points ───────────────────────────────────────────────────
 *
 * setup() runs on core 1, but we immediately hand off to FreeRTOS tasks
 * so that core assignment is explicit and not reliant on Arduino's default.
 */
void setup() {
    Serial.begin(115200);
    diag::begin();
    tls_mem::install();

    // Hardware init (I2C, PCF8574, backlight off) — runs on both portal and
    // normal boot paths so the display is available before the provisioning check.
    bsp::init();

    if (!prefs::is_provisioned()) {
        Serial.println("[boot] no credentials — starting captive portal");
        portal::run();  // blocks until ESP.restart(); never returns
    }
    Serial.println("[boot] provisioned — starting normal init");

    // WiFi station connect (blocking, 20 s timeout).
    // After ESP.restart() the WiFi driver is uninitialized — no disconnect needed.
    // setAutoReconnect(false) prevents the driver using cached IDF-NVS credentials
    // that could race with our WiFi.begin() call.
    WiFi.setAutoReconnect(false);
    // Mesh networks advertise one name from several nodes. The default joins the
    // first node that answers; scan every channel and join the strongest instead.
    // The same settings govern automatic reconnects after the initial join.
    // Mains-powered: keep the radio awake. Modem power save makes the access
    // point release held frames in beacon-aligned bursts, which fill the WiFi
    // driver's internal-RAM receive buffers at once.
    WiFi.setSleep(false);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    {
        String ssid = prefs::wifi_ssid();
        String pass = prefs::wifi_pass();
        Serial.printf("[WiFi] connecting to '%s'\n", ssid.c_str());
        WiFi.begin(ssid.c_str(), pass.c_str());
    }
    {
        uint32_t start = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
            vTaskDelay(pdMS_TO_TICKS(250));
        }
    }
    if (WiFi.status() == WL_CONNECTED) {
        s_wifi_ok = true;
        // The boot-race that setAutoReconnect(false) guarded against is over — the
        // initial WiFi.begin() has already completed. Re-enable it so the IDF
        // supplicant automatically recovers from AP reboots, roaming, and other
        // drops for the remaining weeks/months of uptime. discovery.cpp adds a
        // throttled WiFi.reconnect() backstop for disconnect reasons auto-reconnect
        // doesn't cover.
        WiFi.setAutoReconnect(true);
        Serial.printf("[WiFi] connected, IP: %s\n", WiFi.localIP().toString().c_str());
        Serial.printf("[boot] firmware version: %s\n", fw::version());
        Serial.printf("[boot] board: %s\n", fw::board());
    } else {
        Serial.println("[WiFi] connection failed — web services unavailable");
    }

    // Web services (screenshot + OTA) — only when WiFi is up
    if (s_wifi_ok) {
        screenshot::init();
        screenshot::register_handler(s_web_server);
        ota::register_handler(s_web_server);
        rooms::register_handlers(s_web_server);
        status::register_handler(s_web_server);
        s_web_server.begin();
        wifi_roam::begin(screens::now_playing_is_idle);
    }

    // Worker → UI queue
    s_worker_to_ui = xQueueCreate(kWorkerQueueDepth, kWorkerQueueItemBytes);

    // Shared Sonos state mutex — must exist before any task that reads state
    sonos::state::init();
    sonos::soap::init();       // SOAP serialization mutex — before any SOAP-calling task
    sonos::playback::init();
    sonos::eventing::init();   // NOTIFY body buffer (PSRAM)
    art::init();
    lyrics::service::init();
    favorites::init();
    art::start_task();
    lyrics::service::start_task();
    art::set_background_hook(release::update_tick);   // update work shares the art worker
    lyrics::service::set_enabled(prefs::lyrics_enabled());  // restore the saved on/off setting
    // Assess the boot first (pending confirmation / rolled back) from the stored
    // install record, then adopt "?" for an unsigned LAN install that is now running.
    const String stored_ver_before = prefs::install_source_version();
    release::state::init(prefs::online_update_enabled(),
                         prefs::update_channel() == 1 ? release::Channel::kPrerelease
                                                      : release::Channel::kProduction,
                         static_cast<release::InstallSource>(prefs::install_source()),
                         stored_ver_before == "?" ? fw::version() : stored_ver_before.c_str(),
                         fw::version());
    release::health::assess_at_boot();
    if (prefs::install_source_version() == "?") {
        prefs::set_install_source(prefs::install_source(), String(fw::version()));
    }

    // Spawn tasks. cmd_task first (priority 4) so its notify handle is registered
    // before the UI task can enqueue any command.
    xTaskCreatePinnedToCore(cmd_task, "Cmd", kCmdTaskStackBytes,
                            nullptr, kCmdTaskPriority, nullptr, 0);
    xTaskCreatePinnedToCore(sonos_task, "Sonos", kSonosTaskStackBytes,
                            nullptr, kSonosTaskPriority, nullptr, 0);
    xTaskCreatePinnedToCore(ui_task, "UI", kUiTaskStackBytes,
                            nullptr, kUiTaskPriority, nullptr, 1);
    task_stacks::track("Cmd", kCmdTaskStackBytes);
    task_stacks::track("Sonos", kSonosTaskStackBytes);
    task_stacks::track("UI", kUiTaskStackBytes);
    if (s_wifi_ok) {
        xTaskCreatePinnedToCore(web_task, "Web", kWebTaskStackBytes,
                                nullptr, kSonosTaskPriority, nullptr, 0);
        task_stacks::track("Web", kWebTaskStackBytes);
    }
    // GENA event subscriptions (core 0, prio 3). Started unconditionally — the
    // task idles until WiFi and a home room exist; sonos_task polls until
    // eventing::healthy() flips true.
    sonos::eventing::start_task();

    // main task (Arduino's setup/loop) is not needed after this point: delete it so
    // its 8 KB internal-RAM stack is returned. loop() below is never reached.
    vTaskDelete(nullptr);
}

void loop() {
    // Worker and UI are FreeRTOS tasks; loop() just yields forever.
    vTaskDelay(portMAX_DELAY);
}
