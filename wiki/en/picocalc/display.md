# Display and SPI

[PicoCalc](../picocalc.md) · [简体中文](../../picocalc/display.md) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico/picocalc/display)

The factory panel is 320 × 320. `pc_hw_setup()` configures SPI1 for 8 MHz requested, mode 0, MSB first. `pc_lcd_init()` resets and programs the panel. Give one task ownership of the display. The driver reuses a 960-byte scanline.

| Signal | Header | Pico | BK7258 |
| --- | --- | --- | --- |
| SCK | 14 | GP10 | P2 |
| MOSI | 15 | GP11 | P4 |
| MISO | 16 | GP12 | P5 |
| CS | 17 | GP13 | P3 |
| DC | 19 | GP14 | P8 |
| RESET | 20 | GP15 | P25 |

## Draw a test patch

Call this function from `pc_run()`. Skip setup and initialization if the port and panel are already running.

```c
#include "picocalc.h"

int screen_check(void)
{
    static const uint16_t strip[] = {0xf800, 0x07e0, 0x001f};
    int rc = pc_hw_setup();
    if (!rc) rc = pc_lcd_init();
    if (!rc) rc = pc_lcd_fill(20, 20, 80, 40, 0x07e0);
    if (!rc) rc = pc_lcd_blit(20, 62, 3, 1, strip, 3);
    return rc;
}
```

- Callers supply RGB565. The `count` argument counts pixels. The entire rectangle must fit. Each pixel takes three bytes of RGB666 on the wire.
- `pc_lcd_indexed` centers a 320 × 200 indexed frame at y=60 with a 256-entry RGB888 palette. A full 320 × 320 transfer takes 307,200 bytes. Update only changed rectangles when possible.
- [XiaoZhi LCD1](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/build.py) uses a separate DMA path for partial refreshes.

## Backlight works but the screen stays white

Check DC and reset first. The driver holds reset high for 20 ms, low for 30 ms and high for 150 ms. It sets `0x3A=0x66` and `0x36=0x48`, then waits 125 ms after each of sleep-out and display-on. The STM32 controls brightness separately. Verify pixels with the color bars. Reserve P8 for DC and keep the default PWM assignment and I²S receive mapping away from this pin.

[Display implementation](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/picocalc.c) · [BK port](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_port.c) · [Display simulation](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/tests/test.c)
