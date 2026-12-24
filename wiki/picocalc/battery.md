# 底板电量与 BK 电量计

[PicoCalc](../picocalc.md) · [English](../en/picocalc/battery.md) · [在线阅读](https://peterpanstechland.github.io/zh-Hans/docs/projects/2026/bk-pico/picocalc/battery)

**在 PicoCalc 状态页看到的 BAT 对应底板电池。** BK 板的 J11 则有独立的电量计和充电器。两套数据不应相加，也不应在读数无效时互相替代。

| 数据源 | 总线与信号 | 读取入口 |
| --- | --- | --- |
| PicoCalc 底板 | STM32，P35/P36，`0x1F` | `pc_read_battery` |
| BK 板 J11 | CW2015，P12 SDA / P13 SCL，`0x62`，P30 低有效告警 | `bk_fg_wake`、`bk_fg_read` |
| BK 板充电状态 | BQ25185，P18 STAT1 / P19 STAT2 | `bk_charge`、`rm_power` |

## 底板电池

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

`0x0B` 请求应回显寄存器号，第二字节的 bit 7 是充电标志，低 7 位是百分比。百分比超过 100 或返回头不符都会报错。出错时显示 `--`，保留上次有效值时应标注过期。

## BK 电池

在单板自检应用里，`rm_pin_setup()` 初始化引脚后才能访问下方接口。电量计读寄存器用重复 START，时序与底板不同。

```c
#include "board.h"

int sample_bk_cell(bk_fg_sample *out)
{
    const bk_fg_bus bus = { .read = rm_fg_read, .write_byte = rm_fg_write };
    int rc = bk_fg_wake(&bus);
    return rc == BK_FG_OK ? bk_fg_read(&bus, out) : rc;
}
```

`BK_FG_WAIT` 表示等待下一个轮询周期，不要循环复位。`millivolts` 为毫伏，`soc_centi_percent` 为百分之一百分点，5625 即 56.25%。`bk_charge` 按 STAT1/STAT2 顺序将 00、01、10、11 映射到锁存故障、暂时故障、充电中、完成或未活动。不能只凭 11 判断电池在位或满电。

底板装机时使用单路供电，BK USB-C 拔下，J11 留空。空口读数不能用来判断整机续航。底板 BAT 数字已观察到，电量计转换、异常和告警有主机测试；实际电芯曲线及续航仍需按电池验证。

[电量计定义](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/bk_battery.h) · [板级轮询](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/ap/board.c) · [电量计测试](https://github.com/peterpanstechland/RoboMon-BK-Pico/blob/main/firmware/picocalc_bk7258/tests/test_battery.c)
