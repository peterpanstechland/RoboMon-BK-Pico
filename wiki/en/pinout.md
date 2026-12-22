# 02 · 40 pins and 11 test points

[Home](index.md) · [Previous](hardware.md) · [Next](build.md) · [简体中文](../pinout.md)

## Read the header

**Component side up, USB-C at the top.** Count 1–20 down the left and 21–40 up the right. Write BK code with P numbers. Physical 14 = Pico GP10 = BK P2 = LCD clock. Module pad numbers use a separate [module map](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/Module.csv).

![Top view with PicoCalc routes](../../assets/pinout.svg)

[Vector diagram](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/assets/pinout.svg) · [Pinout.csv](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/Pinout.csv). Use the diagram for orientation. The table shows design multiplexing options. Firmware selects the active route. Check starred mappings before use. The carrier uses GP20/21 for RAM.

| Pin | Pico | Net | BK | Design function |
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

## Check ownership before adding hardware

- PicoCalc routes GP2–5 and GP20/21 to external RAM, GP6/7 to the keyboard controller, GP10–15 to LCD, GP16–19 and GP22 to the card slot, GP26/27 to audio and GP0/1 to the carrier UART. These traces remain connected when a driver is idle. Check for competing outputs.
- On-board functions use P37 (LED3), P29 (amp enable), P6/7/9 (I²S TX), P12/13/30 (gauge), P18/19 (charger status) and P10/11 (programming). Enabling the default I²S receive map can steal P8 from LCD DC. Verify the P22/23 PWM mapping in `usr_gpio_cfg.h` too.
- AGND at 33 joins ground. Pin 35 is a filtered reference output, 37 is enable and 30 is reset. J6 carries SWCLK/P20, GND and SWDIO/P21 in that order. Debug probe operation is unverified. **P20** and **GP20** refer to different pins.

## Probe coordinates

[TestPoints.csv](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/hardware/TestPoints.csv). Exposed pads are 0.85 mm across with no paste. Dimensions below are mm. Keep USB up as you flip the board left to right. X starts at the left edge **of the face being probed**, Y starts at the antenna end toward USB. TP3 projects to X 13.45 from above, giving X 21 − 13.45 = 7.55 from the back. Verify the outline and revision first.

| ID | Silk | Net | Face | X | Y |
| --- | --- | --- | --- | --- | --- |
| TP1 | G | GND | Bottom | 11.25 | 55.02 |
| TP2 | V | 3V3 | Bottom | 11.25 | 53.5 |
| TP3 | S | VSYS | Bottom | 7.55 | 53.5 |
| TP4 | R | RST | Bottom | 9.45 | 55.02 |
| TP5 | RX | UART0_RX | Bottom | 14.15 | 50.8 |
| TP6 | TX | UART0_TX | Bottom | 13.05 | 51.95 |
| TP7 | EN | AMP_EN | Bottom | 13.4 | 15.3 |
| TP8 | D | I2S_DOUT | Bottom | 7.0 | 21.5 |
| TP9 | L | I2S_LRCK | Bottom | 13.05 | 23.7 |
| TP10 | B | I2S_BCLK | Top | 7.35 | 23.25 |
| TP11 | M | MIC_OUT | Top | 14.85 | 24.75 |

For receive-only logs power down first, wire a 3.3 V UART adapter RX to TP6 and GND to TP1 and leave its power lead open. Avoid two transmitters on TP5. Probe TP7 enable, TP10 bit clock, TP9 frame clock and TP8 data to check the digital path toward J9. TP11 exposes MK1 only.
