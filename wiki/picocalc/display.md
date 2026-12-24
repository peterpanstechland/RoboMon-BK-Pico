# 屏幕与 SPI

[PicoCalc](../picocalc.md) · [English](../en/picocalc/display.md) · [在线阅读](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc/display)

原厂屏幕为 320 × 320。`pc_hw_setup()` 配置 SPI1，目标 8 MHz、模式 0、MSB 先发。`pc_lcd_init()` 完成复位和控制器配置。调用前确认同一时刻只有一个任务操作显示接口，驱动复用一行 960 字节的缓冲区。

| 信号 | 物理脚 | Pico | BK7258 |
| --- | --- | --- | --- |
| SCK | 14 | GP10 | P2 |
| MOSI | 15 | GP11 | P4 |
| MISO | 16 | GP12 | P5 |
| CS | 17 | GP13 | P3 |
| DC | 19 | GP14 | P8 |
| RESET | 20 | GP15 | P25 |

## 画一个测试色块

以下函数给已有的 `pc_run()` 调用。若端口和面板已经初始化，直接调用 `pc_lcd_fill` 和 `pc_lcd_blit` 即可。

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

- 内存颜色使用 RGB565。`pc_lcd_blit` 的 `count` 是像素个数，窗口不能越过 320 × 320。总线上每像素发三个字节，格式为 RGB666。
- `pc_lcd_indexed` 用 256 组 RGB888 调色板，把 320 × 200 索引帧放在 y=60。完整 320 × 320 帧需要 307,200 字节，可优先更新发生变化的矩形。
- 小智 LCD1 还有自己的 DMA 局部刷新实现。[小智显示逻辑](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/xiaozhi_bk7258/build.py) 选择的传输方式与这里的自检不同。

## 背光亮、屏幕白

先检查 DC 与复位。实测版本的复位顺序为高 20 ms、低 30 ms、高 150 ms，`0x3A=0x66`，`0x36=0x48`。退出休眠和开屏后各等待 125 ms。背光由 STM32 单独控制，能调亮度还需用彩条确认像素通路。P8 已分配给 DC，避免让 PWM 默认映射或 I²S 接收占用它。

[显示实现](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/picocalc.c) · [BK 端口](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_port.c) · [模拟屏幕测试](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/tests/test.c)
