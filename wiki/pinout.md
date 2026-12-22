# 02 · 40 针和 11 个测试点

[目录](index.md) · [上一章](hardware.md) · [下一章](build.md) · [English](en/pinout.md)

## 找对脚号

**正面看，USB-C 向上**。左上从 1 数到左下 20，右下从 21 数到右上 40。写 BK 驱动用 P 号。例如物理 14 = Pico GP10 = BK P2 = LCD 时钟。模块焊盘序号是第四套编号，单独查[模组表](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/Module.csv)。

![RoboMon BK Pico 正面引脚和 PicoCalc 用途](../assets/pinout.svg)

[打开矢量图](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/assets/pinout.svg) · [下载 Pinout.csv](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/Pinout.csv)。此图用于定位排针，尺寸以 CSV 和实物为准。表中复用功能来自设计表，实际用途由固件配置。星号表示需确认引脚复用，GP20/21 在底板上已接 RAM。

| 脚号 | Pico | 网络 | BK | 设计复用或用途 |
| --- | --- | --- | --- | --- |
| 1 | GP0 | GP0 | P41 | UART2 TX |
| 2 | GP1 | GP1 | P40 | UART2 RX |
| 3 | GND | GND | — | GND |
| 4 | GP2 | GP2 | P32 | PWM1_0 |
| 5 | GP3 | GP3 | P33 | PWM1_1 |
| 6 | GP4 | GP4 | P43 | I2C1 SDA |
| 7 | GP5 | GP5 | P42 | I2C1 SCL |
| 8 | GND | GND | — | GND |
| 9 | GP6 | GP6 | P35 | PWM1_3 |
| 10 | GP7 | GP7 | P36 | PWM1_4 |
| 11 | GP8 | GP8 | P0 | UART1 TX |
| 12 | GP9 | GP9 | P1 | UART1 RX |
| 13 | GND | GND | — | GND |
| 14 | GP10 | GP10 | P2 | SPI1 SCK |
| 15 | GP11 | GP11 | P4 | SPI1 MOSI |
| 16 | GP12 | GP12 | P5 | SPI1 MISO |
| 17 | GP13 | GP13 | P3 | SPI1 CS |
| 18 | GND | GND | — | GND |
| 19 | GP14 | GP14 | P8 | PWM0_2 |
| 20 | GP15 | GP15 | P25 | PWM0_5 |
| 21 | GP16 | GP16 | P17 | SPI0 MISO |
| 22 | GP17 | GP17 | P15 | SPI0 CS |
| 23 | GND | GND | — | GND |
| 24 | GP18 | GP18 | P14 | SPI0 SCK |
| 25 | GP19 | GP19 | P16 | SPI0 MOSI |
| 26 | GP20 | GP20 | P39 | I2C1 SDA∗ |
| 27 | GP21 | GP21 | P38 | I2C1 SCL∗ |
| 28 | GND | GND | — | GND |
| 29 | GP22 | GP22 | P34 | PWM1_2 |
| 30 | RUN | RST | — | RST |
| 31 | GP26 | GP26 | P22 | ADC5 |
| 32 | GP27 | GP27 | P23 | ADC3 |
| 33 | AGND | GND | — | GND |
| 34 | GP28 | GP28 | P24 | ADC2 |
| 35 | ADC_VREF | ADC_VREF | — | RC OUT |
| 36 | 3V3 | 3V3 | — | OUT |
| 37 | 3V3_EN | PWR_EN | — | EN |
| 38 | GND | GND | — | GND |
| 39 | VSYS | VSYS | — | BUCK-BOOST INPUT / AFTER D1 |
| 40 | VBUS | VBUS | — | USB 5V / NOT BATTERY |

## 哪些引脚已占用

- 接着 PicoCalc 时，GP2–5 和 GP20/21 接外置 RAM，GP6/7 接键盘和背光，GP10–15 接屏幕，GP16–19 和 GP22 接卡槽，GP26/27 接底板音频，GP0/1 走底板串口。关掉驱动后，底板走线仍在。外接设备前先检查两端是否同时驱动。
- 独立板载功能另走 P37（LED3）、P29（功放开关）、P6/7/9（I²S 发送）、P12/13/30（电量计）、P18/19（充电状态）和 P10/11（下载）。P8 与屏幕 DC 有关，开启默认 I²S 接收映射会抢脚。P22/23 上的 PWM 也要查 `usr_gpio_cfg.h`。
- 33 的 AGND 接地网，35 为滤波参考输出。37 是使能，30 是复位。J6 依次为 SWCLK/P20、GND、SWDIO/P21，调试器连接尚未验证。切勿把 **P20** 与 **GP20** 混用。

## 探针从哪一面下

[下载 TestPoints.csv](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/TestPoints.csv)。圆形裸铜直径 0.85 mm，无锡膏。下表单位均为 mm。让 USB 始终朝上，沿长轴左右翻面。X 从**当前看到的一面左边**算，Y 从天线端向 USB 算。背面 TP3 的正面投影 X 为 13.45，翻到背面就是 21 − 13.45 = 7.55。请先确认版本和板边基准。

| 编号 | 丝印 | 网络 | 探测面 | X | Y |
| --- | --- | --- | --- | --- | --- |
| TP1 | G | GND | 背面 | 11.25 | 55.02 |
| TP2 | V | 3V3 | 背面 | 11.25 | 53.5 |
| TP3 | S | VSYS | 背面 | 7.55 | 53.5 |
| TP4 | R | RST | 背面 | 9.45 | 55.02 |
| TP5 | RX | UART0_RX | 背面 | 14.15 | 50.8 |
| TP6 | TX | UART0_TX | 背面 | 13.05 | 51.95 |
| TP7 | EN | AMP_EN | 背面 | 13.4 | 15.3 |
| TP8 | D | I2S_DOUT | 背面 | 7.0 | 21.5 |
| TP9 | L | I2S_LRCK | 背面 | 13.05 | 23.7 |
| TP10 | B | I2S_BCLK | 正面 | 7.35 | 23.25 |
| TP11 | M | MIC_OUT | 正面 | 14.85 | 24.75 |

接收日志时，用 3.3 V 电平串口适配器的 RX 接 TP6，GND 接 TP1。先断电接线，适配器电源脚悬空。板上 CH340K 和外接 TX 不能同时驱动 TP5。观察 J9 数字输入，依次看 TP7 使能、TP10 位时钟、TP9 帧时钟和 TP8 数据。TP11 只引出 MK1 的信号。
