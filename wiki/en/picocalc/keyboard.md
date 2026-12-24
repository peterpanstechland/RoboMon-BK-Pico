# Keyboard and lights

[PicoCalc](../picocalc.md) · [简体中文](../../picocalc/keyboard.md) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico/picocalc/keyboard)

The STM32 serves keys, both lights and carrier battery status at the 7-bit address `0x1F`. SDA is pin 9, GP6 → P35. SCL is pin 10, GP7 → P36. The software bus drives low and releases each line to the carrier pull-ups.

| Request | Meaning | API |
| --- | --- | --- |
| `0x01` | BIOS version | `pc_keyboard_version` |
| `0x09` | State and code | `pc_keyboard_read` |
| `0x0B` | Charge level and flag | `pc_read_battery` |
| `0x85` / `0x8A` | Display / keyboard lights | `pc_light` |

Each `pc_exchange` writes a request, sends STOP, waits 16 ms and reads two bytes in a separate transaction. Call it from a task, outside the audio interrupt. Use `pc_light(false,160,&actual)` for the display and `true` for the keyboard. Allowed ranges are 16–240 and 0–240 respectively. Inspect the readback in `actual`.

## Trigger once per press

```c
#include "picocalc.h"

int poll_press(uint8_t *code)
{
    if (!code) return PC_INVALID;
    *code = 0;
    pc_key event = {0};
    int rc = pc_keyboard_read(&event);
    if (!rc && event.state == PC_DOWN) *code = event.code;
    return rc;
}
```

States are 0 idle, 1 down, 2 hold and 3 up. Act on `PC_DOWN` for menu changes. Handle `PC_HOLD` separately for repeating movement. Read BIOS before accepting keys. The analog volume wheel has no keyboard event.

If `I2C ERROR` appears, power down and disconnect BK USB-C and J11. Restart on carrier power alone. Check BIOS and BAT, then press A. If the problem persists, check orientation, line release and the 16 ms delay. Ignore invalid responses.

[Keyboard protocol](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/picocalc.c) · [Bus implementation](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_port.c) · [Factory STM32 source](https://github.com/clockworkpi/PicoCalc/blob/master/Code/picocalc_keyboard/picocalc_keyboard.ino)
