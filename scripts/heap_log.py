#!/usr/bin/env python3
"""Nightly heap logger + leak analyzer for OpenSonos controllers.

Discovers controllers via fleet_update's scanner, appends one JSON line per
controller to its own file ~/.opensonos-heaplog/heap-<device_id>.jsonl, then analyzes the history and
writes ~/.opensonos-heaplog/report.txt. A macOS notification fires if a leak
or fragmentation trend is flagged. Stdlib only.

Usage: heap_log.py [--analyze-only] [--until YYYY-MM-DD] [--watch SECONDS]

--watch keeps running and samples every SECONDS (probing the known addresses
first, so it is cheap); use it for a day of dense data around an update test.
"""
import argparse
import datetime
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fleet_update  # noqa: E402

LOG_DIR = os.path.expanduser("~/.opensonos-heaplog")
LOG_PREFIX = "heap-"   # one file per device: heap-<device_id>.jsonl
REPORT_FILE = os.path.join(LOG_DIR, "report.txt")
FIELDS = ["heap_internal_free", "heap_internal_min_free", "heap_internal_largest",
          "psram_free", "psram_largest"]

SLOPE_FLAG_BYTES_PER_DAY = -1024      # sustained loss faster than 1 KB/day
LOW_INTERNAL_FREE = 40 * 1024
LOW_LARGEST_BLOCK = 20 * 1024
EXTRA_FIELDS = ["dip_count", "alloc_fail_count", "alloc_fail_last", "heap_dips",
                "tls_psram_allocs", "tls_fallback_allocs", "wifi_rssi",
                "wifi_bssid", "wifi_channel", "wifi_reselects", "fetch_mem",
                "tls_headroom_waited", "tls_headroom_gave_up",
                "wifi_power_save", "task_stacks", "online_update", "image_sha256"]
MIN_FREE_FLOOR = 4 * 1024             # low-water mark below this = near-OOM at some point
STACK_FLAG_BYTES = 1024               # a task stack with less than this free since boot
STACK_WATCH_BYTES = 2048              # ... and a softer note below this


RETRY_ROUNDS = 3              # extra attempts to find a known device that did not answer
RETRY_DELAY_S = 60
STALE_AFTER_H = 36            # flag a device with no sample for this long


def _find_all(known):
    """Discover controllers; keep the freshest record per device_id.
    `known` is {device_id: last_ip}. A device missed by the scan is retried by
    probing its last-known address, then by rescanning (it may have a new
    DHCP lease), so a single dropped probe never leaves a gap in the log."""
    found = {}

    def scan_once(passes):
        try:
            subnets = fleet_update.local_subnets()
        except Exception as e:  # network not ready, no interface, etc.
            print("could not determine subnets: %s" % e)
            return
        for c in fleet_update.discover(subnets, passes=passes):
            if c.get("device_id"):
                found[c["device_id"]] = c

    scan_once(2)
    for rnd in range(RETRY_ROUNDS):
        missing = [d for d in known if d not in found]
        if not missing:
            break
        for d in missing:
            c = fleet_update.probe_status(known[d])
            if c and c.get("device_id") == d:
                found[d] = c
        missing = [d for d in known if d not in found]
        if not missing:
            break
        print("missing %s; retry %d/%d in %ds" % (", ".join(missing), rnd + 1, RETRY_ROUNDS, RETRY_DELAY_S))
        time.sleep(RETRY_DELAY_S)
        scan_once(1)
    for d in known:
        if d not in found:
            print("WARNING: %s (last seen at %s) not found this run" % (d, known[d]))
    return list(found.values())


def collect(quick=False):
    """One sample of every controller. quick=True probes only the known
    addresses (no subnet scan); devices that miss are caught by a full run."""
    now = datetime.datetime.now().astimezone().isoformat(timespec="seconds")
    known = {dev: recs[-1]["ip"] for dev, recs in load().items() if recs and recs[-1].get("ip")}
    if quick and known:
        controllers = [c for c in (fleet_update.probe_status(ip) for ip in known.values())
                       if c and c.get("device_id")]
        if len(controllers) < len(known):
            controllers = _find_all(known)
    else:
        controllers = _find_all(known)
    os.makedirs(LOG_DIR, exist_ok=True)
    for c in controllers:
        dev = c.get("device_id")
        if dev:
            rec = {"ts": now, "device_id": dev, "room": c.get("home_room_name") or "",
                   "ip": c["ip"], "fw": c.get("firmware_version"), "uptime_s": c.get("uptime_s")}
            for k in FIELDS + EXTRA_FIELDS:
                rec[k] = c.get(k)
            with open(os.path.join(LOG_DIR, "%s%s.jsonl" % (LOG_PREFIX, dev)), "a") as f:
                f.write(json.dumps(rec) + "\n")
    return len(controllers)


def load():
    """{device_id: [records]} from the per-device log files."""
    by_dev = {}
    if not os.path.isdir(LOG_DIR):
        return by_dev
    for name in sorted(os.listdir(LOG_DIR)):
        if not (name.startswith(LOG_PREFIX) and name.endswith(".jsonl")):
            continue
        dev = name[len(LOG_PREFIX):-len(".jsonl")]
        with open(os.path.join(LOG_DIR, name)) as f:
            for line in f:
                try:
                    by_dev.setdefault(dev, []).append(json.loads(line))
                except ValueError:
                    continue
    return by_dev


def slope_per_day(points):
    """Least-squares slope (units/day) over [(t_days, value)]."""
    n = len(points)
    if n < 3:
        return None
    mt = sum(t for t, _ in points) / n
    mv = sum(v for _, v in points) / n
    den = sum((t - mt) ** 2 for t, _ in points)
    return None if den == 0 else sum((t - mt) * (v - mv) for t, v in points) / den


def merged_dips(recs):
    """Union of heap_dips across samples of one boot. The firmware keeps only a
    short ring, so a dip can roll off between two samples; keep every one seen."""
    seen, out = set(), []
    for r in recs:
        for d in r.get("heap_dips") or []:
            key = (d.get("up_s"), d.get("floor"))
            if key not in seen:
                seen.add(key)
                out.append(d)
    return sorted(out, key=lambda d: d.get("up_s") or 0)


def stack_lows(recs):
    """{task: lowest min_free seen} across samples of one boot, plus its size."""
    low, size = {}, {}
    for r in recs:
        for name, v in (r.get("task_stacks") or {}).items():
            if not isinstance(v, dict):
                continue
            mf = v.get("min_free")
            if mf is None:
                continue
            if name not in low or mf < low[name]:
                low[name] = mf
            size[name] = v.get("size")
    return low, size


def update_summary(recs):
    """Distinct online-update outcomes in order, e.g. ['installed', 'downgrade_refused']."""
    out = []
    for r in recs:
        ou = r.get("online_update") or {}
        res = ou.get("last_result")
        if res and (not out or out[-1] != res):
            out.append(res)
    return out


def analyze():
    lines, flags = [], []
    by_dev = load()
    if not by_dev:
        return "No data yet.\n", []
    for dev, recs in sorted(by_dev.items()):
        recs = [r for r in recs if r.get("heap_internal_free") is not None]
        room = "%s [%s]" % (recs[-1]["room"] or "?", dev) if recs else dev
        lines.append("== %s ==  (%d samples)" % (room, len(recs)))
        if not recs:
            lines.append("  no heap data (firmware predates heap stats on /status)")
            continue
        t0 = datetime.datetime.fromisoformat(recs[0]["ts"])
        last = recs[-1]
        lines.append("  last: %s  fw=%s  uptime=%.1fd" % (
            last["ts"], last["fw"], (last.get("uptime_s") or 0) / 86400))
        reboots = sum(1 for a, b in zip(recs, recs[1:])
                      if (b.get("uptime_s") or 0) < (a.get("uptime_s") or 0))
        lines.append("  reboots detected: %d" % reboots)
        # Analyze only the current boot (since the most recent uptime reset).
        start = 0
        for i in range(1, len(recs)):
            if (recs[i].get("uptime_s") or 0) < (recs[i - 1].get("uptime_s") or 0):
                start = i
        cur = recs[start:]
        for k in FIELDS:
            pts = [((datetime.datetime.fromisoformat(r["ts"]) - t0).total_seconds() / 86400, r[k])
                   for r in cur if r.get(k) is not None]
            s = slope_per_day(pts)
            first_v, last_v = (pts[0][1], pts[-1][1]) if pts else (None, None)
            lines.append("  %-24s now=%-9s first=%-9s slope/day=%s" % (
                k, last_v, first_v, "n/a" if s is None else "%+.0f" % s))
            if s is not None and s < SLOPE_FLAG_BYTES_PER_DAY and k != "heap_internal_min_free":
                flags.append("%s: %s falling %.1f KB/day" % (room, k, -s / 1024))
        rssi = [r["wifi_rssi"] for r in recs if r.get("wifi_rssi") is not None]
        if rssi:
            lines.append("  wifi_rssi (dBm)          now=%s  min=%s  avg=%.0f  (%d samples)" % (
                rssi[-1], min(rssi), sum(rssi) / len(rssi), len(rssi)))
        if last.get("wifi_bssid"):
            lines.append("  wifi node: %s ch%s  reselects=%s" % (
                last["wifi_bssid"], last.get("wifi_channel"), last.get("wifi_reselects")))
        if last.get("tls_headroom_waited") is not None:
            lines.append("  tls headroom waits=%s gave_up=%s" % (
                last.get("tls_headroom_waited"), last.get("tls_headroom_gave_up")))
        if last.get("image_sha256"):
            lines.append("  image sha256: %s" % last["image_sha256"])
        low, size = stack_lows(cur)
        if low:
            lines.append("  stack headroom (lowest free this boot): " + "  ".join(
                "%s=%s/%s" % (n, low[n], size.get(n)) for n in sorted(low)))
            for n, v in sorted(low.items()):
                if v < STACK_FLAG_BYTES:
                    flags.append("%s: %s stack only %d B free since boot (of %s)" % (room, n, v, size.get(n)))
        ou = last.get("online_update") or {}
        if ou:
            lines.append("  online update: enabled=%s channel=%s last_result=%s latest=%s source=%s pending_verify=%s" % (
                ou.get("enabled"), ou.get("channel"), ou.get("last_result"), ou.get("latest_version") or "-",
                ou.get("install_source"), ou.get("pending_verify")))
            hist = update_summary(cur)
            if len(hist) > 1:
                lines.append("  update results this boot: " + " -> ".join(hist))
            if ou.get("pending_verify") and (last.get("uptime_s") or 0) > 600:
                flags.append("%s: firmware still pending verification after %d s" % (room, last["uptime_s"]))
        fm = last.get("fetch_mem") or {}
        for kind, v in sorted(fm.items()):
            if not (v and v.get("count")):
                continue
            def ph(name):
                x = v.get(name)
                if isinstance(x, dict):
                    return "%s/%s/%s" % (x.get("max"), x.get("avg"), x.get("big"))
                return str(x)  # older firmware: bare max
            extra = ""
            if v.get("connect_psram_avg") is not None:
                extra = "  tls connect psram allocs avg=%s max=%s" % (
                    v.get("connect_psram_avg"), v.get("connect_psram_max"))
            lines.append("  fetch_mem %-9s n=%-5s drop max/avg/big: connect=%s first_read=%s done=%s%s" % (
                kind, v["count"], ph("connect"), ph("first_read"), ph("done"), extra))
        dips = merged_dips(cur)
        lines.append("  dips since boot: %s   alloc failures: %s   (%d recorded)" % (
            last.get("dip_count", "n/a"), last.get("alloc_fail_count", "n/a"), len(dips)))
        if (last.get("dip_count") or 0) > len(dips):
            lines.append("    note: %d dip(s) rolled off the firmware ring before being sampled" %
                         (last["dip_count"] - len(dips)))
        for d in dips[-8:]:
            lines.append("    up=%.2fd floor=%dB largest=%dB dur=%dms new_low=%s active=%s" % (
                d["up_s"] / 86400, d["floor"], d["largest"], d["dur_ms"], d["new_low"],
                "+".join(d["active"]) or "none"))
        age_h = (datetime.datetime.now().astimezone() - datetime.datetime.fromisoformat(last["ts"])
                 ).total_seconds() / 3600
        if age_h > STALE_AFTER_H:
            flags.append("%s: no sample for %.0f h (last at %s) - device unreachable?"
                         % (room, age_h, last.get("ip")))
        if (last.get("alloc_fail_count") or 0) > 0:
            flags.append("%s: %d failed heap allocation(s), last %s" % (
                room, last["alloc_fail_count"], last.get("alloc_fail_last")))
        if last["heap_internal_min_free"] < MIN_FREE_FLOOR:
            flags.append("%s: internal heap low-water mark only %d bytes since boot (near-OOM)"
                         % (room, last["heap_internal_min_free"]))
        if len(cur) >= 2:
            d = cur[-2]["heap_internal_min_free"] - cur[-1]["heap_internal_min_free"]
            if d >= 4096:
                flags.append("%s: low-water mark dropped %d bytes since the previous sample (new low)"
                             % (room, d))
        if last["heap_internal_free"] < LOW_INTERNAL_FREE:
            flags.append("%s: internal heap low (%d KB)" % (room, last["heap_internal_free"] // 1024))
        if last["heap_internal_largest"] < LOW_LARGEST_BLOCK:
            flags.append("%s: largest internal block small (%d KB) - fragmentation"
                         % (room, last["heap_internal_largest"] // 1024))
    lines.append("")
    lines.append("FLAGS: " + ("; ".join(flags) if flags else "none"))
    return "\n".join(lines) + "\n", flags


def notify(title, msg):
    try:
        subprocess.run(["osascript", "-e",
                        'display notification "%s" with title "%s"' % (msg.replace('"', "'"), title)],
                       timeout=10)
    except (OSError, subprocess.SubprocessError):
        pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--analyze-only", action="store_true")
    ap.add_argument("--until", default="2026-12-15", help="stop collecting after this date")
    ap.add_argument("--watch", type=int, metavar="SECONDS",
                    help="keep sampling every SECONDS until --until (Ctrl-C to stop)")
    args = ap.parse_args()

    if datetime.date.today() > datetime.date.fromisoformat(args.until):
        print("Past --until date %s; nothing to do." % args.until)
        return 0
    if args.watch and not args.analyze_only:
        try:
            while datetime.date.today() <= datetime.date.fromisoformat(args.until):
                n = collect(quick=True)
                print("%s collected %d controller(s)" % (time.strftime("%H:%M:%S"), n), flush=True)
                time.sleep(args.watch)
        except KeyboardInterrupt:
            pass
    elif not args.analyze_only:
        print("collected %d controller(s)" % collect())
    report, flags = analyze()
    os.makedirs(LOG_DIR, exist_ok=True)
    with open(REPORT_FILE, "w") as f:
        f.write(report)
    print(report)
    if flags:
        notify("OpenSonos heap warning", "; ".join(flags)[:200])
    return 0


if __name__ == "__main__":
    sys.exit(main())
