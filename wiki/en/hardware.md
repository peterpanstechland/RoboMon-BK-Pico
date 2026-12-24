# 01 · Hardware and first power

[Home](index.md) · [Next](pinout.md) · [简体中文](../hardware.md)

## Identify the revision

| Item | A9.5 EVT R1 |
| --- | --- |
| Module | [LC-OPEN-BK7258-MOD](https://wiki.lckfb.com/zh-hans/bk7258md/bk7258-mod/hardware.html), 16 MiB PSRAM reported by this unit |
| PCB | Four layers, 21 × 72 mm, 2 × 20 through holes on 2.54 mm pitch, 17.78 mm between rows, no castellations |
| Programming | J1 USB-C → U3 CH340K → UART0. SW1 and header 30 reset the board |
| Power | U4 BQ25185DLHR, D1 SS14, U6 TPS63000DRCR, U5 CW2015CHBD |
| Audio | Two top-port LMA2718T381-OAC02 microphones, NS4168 at U8, differential speaker pads at J9 |

The silkscreen still reads **A9.5**. R1 identifies the reviewed project. Confirm U6, R50 (560 kΩ) and R51 (100 kΩ) before using this guide. Keep metal, battery and wiring away from the module antenna. Allow space for the longer tail and the rear J11 connector, about 5.6 mm high. Dry-fit the case, check plug engagement and make sure the reset button springs back.

## First power on the bench

1. Disconnect USB, battery and carrier. Wait for zero volts. Inspect J1, U4 and U6 for orientation, bridges and open joints. With power off measure the resistance of 40, 39 and 36 to 38. Let each settle. Investigate a persistent near short before powering up.
2. Connect only the board USB-C with a known data cable. Switch to DC volts and clip the black lead to pin 38 or TP1. Disconnect immediately on abnormal heat, smell or current limiting.
3. With USB-C at the top, the right row starts **40 VBUS, 39 VSYS, 38 GND, 37 EN, 36 3V3**. Probe in the order below and stop at the first missing rail.
4. Check CH340K and the 115200 8N1 boot log. USB enumeration alone confirms little about the module supply.

| Step | Red lead | Check |
| --- | --- | --- |
| 1 | 40, both sides of F1, C30.1 | About 5 V from USB to U4.10. Check the fuse and joints if it disappears |
| 2 | C32.1 or D1.2 | SYS_CHG at U4.1. Record separately from USB input |
| 3 | D1.1, TP3 or 39 | VSYS after the Schottky diode. Drop varies with load |
| 4 | 37 and TP2 or 36 | Check enable and the 3.3 V output. Never feed pin 36 |

An early reading was 5.1 V on C30 and 0.1 V on C32. See [bench notes](validation.md), the [BQ25185 data sheet](https://www.ti.com/lit/ds/symlink/bq25185.pdf) and [TPS63000 product information](https://www.ti.com/product/TPS63000).

## J11 and two battery indicators

J11 is a rear horizontal PH2.0 connector. **1 is BAT_P and 2 is GND**. Pads 3 and 4 are anchors. Verify polarity with a meter even when the plug fits. Design targets are a protected 4.2 V single cell, at least 500 mAh and a nominal 150 mA charge setting. Check the allowed charge current independently. Cell selection, actual current, hot/cold cutoffs and charging under load remain unqualified. RT1 measures board temperature. Evaluate thermal contact with the cell. Leave J11 empty for first tests.

- Diagnostics read VCELL and SOC from U5 on P12/P13 at 7-bit address `0x62`. P30 signals a low level. The cell profile is uncalibrated. A reading alone cannot establish pack presence.
- P18/P19 read STAT1/STAT2 respectively. `10` charging, `11` done or inactive, `01` temporary fault, `00` latched fault. Investigate faults before attaching a cell.
- PC2 reads the **PicoCalc STM32** for the upper-right indicator. A failed read shows two dashes. A reported 0% alone does not prove that a cell is installed.

## Assembly and CAD review

Headers, wires and 0603 parts are accessible. U4 has a 0.4 mm WSON pitch and U5, U6 and U8 have pads underneath. Prefer stencil printing, controlled reflow and magnified inspection. Keep both microphone openings clear.

Bulk footprint replacement once introduced 185 clearance issues and two ground connectivity issues. R1 retained project footprints for J1, J11, SW1, U4, U5, U6, R38, R39, R50 and R51. We checked 335 physical pads and 328 logical connections. After refilling copper, two PCB runs each reported zero issues across 126 checks. One schematic footprint warning group remains. Repeat slot, paste, polarity, copper and output checks after edits. See the [EDA standardization guide](https://prodocs.lceda.cn/cn/schematic/device-standardization/). Production qualification is still pending.
