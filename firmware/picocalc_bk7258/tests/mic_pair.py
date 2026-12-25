"""双麦近讲对照。仅采集电平统计，不开功放，不更改增益。"""
import argparse
import json
from math import log10

from bench_audio import collect, open_board, parse

STEPS = (
    ("room", "保持安静，测 3 秒背景"),
    ("mk1", "对准远离 USB-C 的 MK1 声孔约 2 厘米，正常说「一二三」"),
    ("mk2", "对准 USB-C 旁的 MK2 声孔约 2 厘米，正常说「一二三」"),
)


def compare(rows):
    if len(rows) != 3 or any(r["command"] != "levels" for r in rows):
        raise ValueError("需要三次 levels，顺序为背景、MK1、MK2")
    if len({(r["adc"], r["pga"], r["sync"]) for r in rows}) != 1:
        raise ValueError("三次采集的增益或同步设置不同，请重测")
    report = []
    for ch in ("ch1", "ch2"):
        data = [r[ch] for r in rows]
        base, first, second = [m["p95"] for m in data]
        report.append(f"{ch.upper()}  P95  背景 {base}   近 MK1 {first}   近 MK2 {second}")
        if any(m["clip"] or m["flat"] for m in data):
            report.append("  有削顶或恒值帧，请检查输入并重测。")
            continue
        threshold = max(2 * base, base + 4)
        for label, level in (("MK1", first), ("MK2", second)):
            diff = f"{20*log10(level/base):+.1f} dB" if level and base else "幅值含零，无法计算 dB"
            state = "有明显变化" if level >= threshold else "变化未达提示线"
            report.append(f"  近 {label} 相对背景 {diff}，{state}")
        if max(first, second) >= threshold and max(first, second) >= 2 * min(first, second):
            report.append("  靠近 " + ("MK1" if first > second else "MK2") + " 时更强，建议交换测试次序复核。")
        else:
            report.append("  无法区分两个声孔。")
    return "\n".join(report)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("--reverse", action="store_true", help="先测背景，再测 MK2、MK1")
    parser.add_argument("--json", help="另存三组统计值，文件名不可重复")
    args = parser.parse_args()
    rows = []
    print("请先关闭蓝牙音箱，固定板子。全程无需按板上按键。")
    with open_board(args.port) as port:
        order = (0, 2, 1) if args.reverse else (0, 1, 2)
        for i in order:
            prompt = STEPS[i][1]
            input(f"\n{prompt}。准备好后按电脑回车，看到 LEVEL 后开始。")
            rows.append(parse("levels", collect(port, "levels")))
    if args.reverse:
        rows[1], rows[2] = rows[2], rows[1]
    print("\n" + compare(rows))
    print("结果受说话响度和串扰影响，不能单独判定麦克风损坏。")
    if args.json:
        with open(args.json, "x", encoding="utf-8") as out:
            json.dump(dict(zip((name for name, _ in STEPS), rows)), out, indent=2)


if __name__ == "__main__":
    main()
