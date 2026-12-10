## Context

`bsp::init()` sets LCD_PWR (PCF8574 P3) high, then pulses LCD_RST. After `esp_restart()` the panel stays powered and the expander keeps its latched outputs, so the ST7701S is never fully unpowered. A cold boot is the only path that was ever exercised from an unpowered panel.

## Decisions

- Drive P3 low, wait 200 ms, drive it high, wait 100 ms (the existing settle), then run the existing reset pulse unchanged. 200 ms is a conservative discharge time for the panel rail; the existing 100 ms settle is reused.
- Do it on every boot, including cold boot. One code path, no reset-reason branching, so the cold-boot path and software-reboot path are identical.
- Log `[BSP] LCD power cycled` once.

## Risks

- Cause is a hypothesis; the fault is intermittent. If it recurs, the next suspects are RGB timing and bounce-buffer underrun, not this change.
- If the LCD power rail also feeds something else on the expander, toggling it could glitch it. The touch controller has its own reset pulse after this step, which covers that.
