# Carrier and BK batteries

[PicoCalc](../picocalc.md) · [简体中文](../../picocalc/battery.md) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico/picocalc/battery)

**BAT on the PicoCalc status page belongs to the carrier.** The BK J11 connector has a separate gauge and charger. Show the source with each reading. Never add the percentages or substitute one for an unavailable reading.

| Source | Bus or signals | API |
| --- | --- | --- |
| PicoCalc | STM32 on P35/P36, `0x1F` | `pc_read_battery` |
| BK J11 | CW2015, P12 SDA / P13 SCL, `0x62`, active-low P30 alert | `bk_fg_wake`, `bk_fg_read` |
| BK charge state | BQ25185, P18 STAT1 / P19 STAT2 | `bk_charge`, `rm_power` |

## Carrier battery

```c
#include "picocalc.h"
#include <stdio.h>

void show_carrier_battery(void)
{
    pc_battery bat;
    char line[32];
    if (pc_read_battery(&bat) != PC_OK) {
        pc_log("BAT --");
        return;
    }
    snprintf(line, sizeof line, "BAT %u%% %s", (unsigned)bat.percent,
             bat.charging ? "+" : "");
    pc_log(line);
}
```

Register `0x0B` must be echoed. The high bit of byte two indicates charging and the lower seven bits hold percentage. Reject a mismatched header or percentage above 100. Show `--` on failure or mark a retained value stale.

## BK cell

In standalone board diagnostics, call `rm_pin_setup()` first. Gauge reads use a repeated START, unlike the carrier protocol.

```c
#include "board.h"

int sample_bk_cell(bk_fg_sample *out)
{
    const bk_fg_bus bus = { .read = rm_fg_read, .write_byte = rm_fg_write };
    int rc = bk_fg_wake(&bus);
    return rc == BK_FG_OK ? bk_fg_read(&bus, out) : rc;
}
```

On `BK_FG_WAIT` retry on a later poll. Avoid repeated resets. `millivolts` reports mV and `soc_centi_percent` uses hundredths of a percentage point. 5625 means 56.25%. In STAT1/STAT2 order, 00, 01, 10 and 11 mean latched fault, temporary fault, charging and done or inactive. The last state alone cannot establish cell presence or a full charge.

Use one supply on the carrier. Leave BK USB-C disconnected and J11 empty. The carrier reported BAT during the board test. Host tests cover conversions, error handling and alarms. Runtime and gauge accuracy require measurements on the selected cell.

[Gauge API](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_battery.h) · [Board polling](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/board.c) · [Gauge tests](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/tests/test_battery.c)
