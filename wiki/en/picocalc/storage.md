# microSD, external RAM and UART

[PicoCalc](../picocalc.md) · [简体中文](../../picocalc/storage.md) · [Online guide](https://peterpanstechland.github.io/docs/projects/2026/bk-pico/picocalc/storage)

Use the `board` application. Verify the panel and keyboard first, then exercise F5, F6 and F7 separately. Storage uses software SPI while the LCD owns hardware SPI1.

| Feature | Signal order | Pico GP | BK P |
| --- | --- | --- | --- |
| microSD | MISO / CS / CLK / MOSI / DET | 16 / 17 / 18 / 19 / 22 | 17 / 15 / 14 / 16 / 34 |
| RAM | MOSI / MISO / IO2 / IO3 / CS / CLK | 2 / 3 / 4 / 5 / 20 / 21 | 32 / 33 / 43 / 42 / 39 / 38 |
| UART2 | TX / RX | 0 / 1 | 41 / 40 |

## F5 · Read one microSD sector

```c
#include "picocalc.h"

int read_first_sector(uint8_t sector[512])
{
    pc_sd card = {0};
    int rc = pc_sd_open(&card);
    return rc == PC_OK ? pc_sd_read(&card, 0, sector) : rc;
}
```

`pc_sd_open` initializes the card and selects addressing. `pc_sd_read` reads a 512-byte logical block and checks CRC16. Expect `PC_NO_CARD` on removal. Reopen after insertion. The example reads LBA 0 without writing or mounting a filesystem. If detection fails, check active-low P34 before chip select and supply. For CRC errors check clock and contacts.

## F6 · Identify the external RAM

`pc_ram_id` sends `0x9F`, reads eight bytes and checks `id[1] == 0x5D`. An ID match leaves capacity, random access and throughput untested. The `pc_frame_alloc` allocator used by the voice example uses PSRAM inside the BK module.

## F7 · Transmit one test line

`pc_console_test` opens UART2 on demand and sends 115200 8N1 text over the default carrier route. This test has no RX loopback. The BK USB-C CH340K uses a different UART0 download path.

[Storage protocol](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/storage.c) · [Software SPI and UART2](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_port.c) · [Diagnostic app](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/demo.c)

Host tests exercise the storage protocol. Verify your actual card, external device and USB serial path individually.
