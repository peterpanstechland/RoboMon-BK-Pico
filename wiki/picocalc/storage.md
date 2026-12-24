# microSD、外部 RAM 与串口

[PicoCalc](../picocalc.md) · [English](../en/picocalc/storage.md) · [在线阅读](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc/storage)

用 `board` 示例执行以下检查。先测试屏幕和键盘，再逐个执行 F5、F6 和 F7。存储访问使用软件 SPI，LCD 使用硬件 SPI1。

| 功能 | 信号顺序 | Pico GP | BK P |
| --- | --- | --- | --- |
| microSD | MISO / CS / CLK / MOSI / DET | 16 / 17 / 18 / 19 / 22 | 17 / 15 / 14 / 16 / 34 |
| RAM | MOSI / MISO / IO2 / IO3 / CS / CLK | 2 / 3 / 4 / 5 / 20 / 21 | 32 / 33 / 43 / 42 / 39 / 38 |
| UART2 | TX / RX | 0 / 1 | 41 / 40 |

## F5 · 只读 microSD

```c
#include "picocalc.h"

int read_first_sector(uint8_t sector[512])
{
    pc_sd card = {0};
    int rc = pc_sd_open(&card);
    return rc == PC_OK ? pc_sd_read(&card, 0, sector) : rc;
}
```

`pc_sd_open` 按卡类型完成初始化并处理寻址。`pc_sd_read` 读取一个 512 字节逻辑块并校验 CRC16。无卡返回 `PC_NO_CARD`，移除后重新插卡要再次初始化。示例只读 LBA 0，不会写卡或挂载文件系统。若检测不到卡，先查低有效的 P34，再检查片选与供电。CRC 错误时复查时钟和连接。

## F6 · 识别外置 RAM

`pc_ram_id` 向底板外置器件发送 `0x9F`，读取 8 字节，检查 `id[1] == 0x5D`。此项只看 ID。没有验证整片容量、随机读写或吞吐量。语音示例的 `pc_frame_alloc` 使用 BK 模组自己的 PSRAM。

## F7 · 发送一行串口测试字

`pc_console_test` 用 UART2 在底板默认路由发一行 115200 8N1 文本，仅在触发后初始化。这里没有接收回环测试。BK 自己 USB-C 上的 CH340K 使用 UART0 下载，两条路径分开使用。

[存储协议](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/storage.c) · [软件 SPI 和 UART2](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_port.c) · [自检应用入口](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/demo.c)

主机模拟已覆盖存储协议路径。具体卡、外部芯片和底板 USB 串口仍应逐项在实物上确认。
