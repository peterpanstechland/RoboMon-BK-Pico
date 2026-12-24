# 键盘与背光

[PicoCalc](../picocalc.md) · [English](../en/picocalc/keyboard.md) · [在线阅读](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc/keyboard)

底板 STM32 管理按键、两路背光和底板电量。7 位地址 `0x1F`。SDA 是 9 脚 GP6 → P35，SCL 是 10 脚 GP7 → P36。软件开漏总线只主动拉低，释放靠底板上拉。

| 请求 | 用途 | 接口 |
| --- | --- | --- |
| `0x01` | BIOS 版本 | `pc_keyboard_version` |
| `0x09` | 状态、键码 | `pc_keyboard_read` |
| `0x0B` | 电量、充电标志 | `pc_read_battery` |
| `0x85` / `0x8A` | 屏幕 / 键盘背光 | `pc_light` |

每次 `pc_exchange` 都是写请求 → STOP → 等待 16 ms → 单独读 2 字节。调用会阻塞，放在任务里，别从音频采样中断轮询。`pc_light(false,160,&actual)` 调屏幕，`true` 调键盘。屏幕接受 16–240，键盘接受 0–240。`actual` 保存底板回读值。

## 一次按下只触发一次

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

状态值为 0 空闲、1 按下、2 长按、3 抬起。菜单切换只处理 `PC_DOWN`，方向键连发可单独处理 `PC_HOLD`。BIOS 版本读取成功后再处理事件。左侧滚轮是模拟电位器，键盘不会上报转动事件。

若出现 `I2C ERROR`，先关机，断开 BK USB-C 和 J11，只用底板重新上电。看 BIOS 和 BAT 是否恢复，再按 A。若仍失败，检查方向、总线释放和 16 ms 等待。不要把异常响应转换成键码。

[键盘协议](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/picocalc.c) · [总线实现](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_port.c) · [原厂 STM32 源码](https://github.com/clockworkpi/PicoCalc/blob/master/Code/picocalc_keyboard/picocalc_keyboard.ino)
