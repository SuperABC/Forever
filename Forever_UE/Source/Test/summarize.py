"""汇总一次测试运行的全部报告：python summarize.py <run_dir> [<baseline_run_dir>]
<run_dir> 是 run_tests.bat 的一次运行目录(Saved/TestReports/<时间>)，递归收集里面所有报告 json(core、mod、ue、ue_rendered、
ue_changes、package...，跳过 child 子目录和不是报告的 json)，按"子目录/套件"区分。
输出 <run_dir>/summary.md：每份报告通过/失败、失败项(含复现命令)、notes 里的提示，以及和基线的指标差异(>25% 标出)。
基线：给了 <baseline_run_dir> 就用它；否则每份报告各自找 Saved/TestReports 下比本次早、档位相同(运行目录里的 mode.txt，
quick/full 的地图、种子、月数都不同，不能互相比)、最近一次有同一份报告的运行(UE、打包这类不是每次都跑的报告也能和上一次
跑它的那次比)。没有 mode.txt 的旧运行不当基线。stage.*(生成阶段耗时/内存)抖动大，不比。
"""
import json
import os
import re
import sys

RUN_NAME = re.compile(r"^\d{8}_\d{6}$")
# 漂移的绝对门槛(按单位)：变化量小于它就不报，免得毫秒级、几MB的抖动刷屏。
NOISE_FLOOR = {"s": 0.05, "ms": 1.0, "MB": 16.0, "B": 65536.0, "%": 5.0}


def load(run_dir):
    reports = {}
    for root, dirs, files in os.walk(run_dir):
        dirs[:] = [d for d in dirs if d != "child"]
        for name in sorted(files):
            if not name.endswith(".json"):
                continue
            try:
                with open(os.path.join(root, name), encoding="utf-8") as f:
                    data = json.load(f)
            except (OSError, ValueError):
                continue
            if not isinstance(data, dict) or "checks" not in data:
                continue
            rel = os.path.relpath(root, run_dir).replace("\\", "/")
            key = (rel + "/" if rel != "." else "") + str(data.get("suite", name[:-5]))
            reports[key] = data
    return reports


def metrics_of(data):
    return {m["name"]: m["value"] for m in data.get("metrics", [])}


def run_mode(run_dir):
    try:
        with open(os.path.join(run_dir, "mode.txt"), encoding="utf-8") as f:
            return f.read().strip()
    except OSError:
        return None


def previous_runs(run_dir):
    parent = os.path.dirname(os.path.abspath(run_dir))
    current = os.path.basename(os.path.abspath(run_dir))
    mode = run_mode(run_dir)
    names = sorted(n for n in os.listdir(parent) if RUN_NAME.match(n) and n < current)
    runs = [os.path.join(parent, n) for n in reversed(names)]
    return [r for r in runs if run_mode(r) is not None and run_mode(r) == mode]


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    run_dir = sys.argv[1]
    current = load(run_dir)
    baselines = {}
    if len(sys.argv) > 2:
        fixed = load(sys.argv[2])
        baselines = {key: (sys.argv[2], fixed[key]) for key in current if key in fixed}
    else:
        for prev in previous_runs(run_dir):
            missing = [key for key in current if key not in baselines]
            if not missing:
                break
            older = load(prev)
            for key in missing:
                if key in older:
                    baselines[key] = (prev, older[key])

    lines = ["# Test summary", "", "| report | passed | failed | compared with |", "|---|---|---|---|"]
    failed_total = 0
    for key, data in current.items():
        base = os.path.basename(baselines[key][0]) if key in baselines else "-"
        lines.append("| %s | %d | %d | %s |" % (key, data.get("passed", 0), data.get("failed", 0), base))
        failed_total += data.get("failed", 0)
    lines.append("")
    if failed_total:
        lines += ["## Failures", ""]
        for key, data in current.items():
            for check in data.get("checks", []):
                if not check.get("passed", True):
                    lines.append("- **%s** %s — %s  \n  repro: `%s`" % (key, check["name"], check.get("detail", ""), data.get("repro", "")))
        lines.append("")
    notes = [(key, note) for key, data in current.items() for note in data.get("notes", []) if "WARNING" in note or "not exercised" in note]
    if notes:
        lines += ["## Notes", ""] + ["- %s: %s" % (key, note) for key, note in notes] + [""]
    drift = []
    for key, data in current.items():
        if key not in baselines:
            continue
        old = metrics_of(baselines[key][1])
        units = {m["name"]: m.get("unit", "") for m in data.get("metrics", [])}
        for name, value in metrics_of(data).items():
            if name.startswith("stage.") or " delta" in name or " hist " in name or name not in old or old[name] <= 0:
                continue
            # 绝对变化太小的不算(0.001s->0.002s、几MB内存、个位数计数这类抖动)
            if abs(value - old[name]) < NOISE_FLOOR.get(units.get(name, ""), 2.0):
                continue
            if abs(value - old[name]) / old[name] > 0.25:
                drift.append("- %s / %s: %.3f -> %.3f %s" % (key, name, old[name], value, units.get(name, "")))
    if drift:
        lines += ["## Metric drift vs baseline (>25%)", ""] + drift + [""]
    path = os.path.join(run_dir, "summary.md")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    print("\n".join(lines))
    return 1 if failed_total else 0


if __name__ == "__main__":
    sys.exit(main())
