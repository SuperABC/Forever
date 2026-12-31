# Perf：性能基线的运行和分析脚本

配合 `Source/Test/UE` 的带画面性能套件用(套件和各开关的说明见 `Source/Test/README.md` 的"性能基线和细分采集")。2026-12-19 做完整优化之前建的，基线结果和方案清单在仓库根目录 `OPTIMIZATION.md`。优化前后对比都用这一套，配置固定用 `Source/Test/perf_config.json`。

跑之前关掉编辑器和其它吃显卡/内存的程序；结果写到 `Saved/PerfBaseline/<时间>_<模式><标签>/`(被忽略，不进 git)。脚本里是本机绝对路径。

| 文件 | 用途 |
|---|---|
| `run_perf.ps1` | 跑一个进程：`-Mode clean\|deep\|sample`、`-Suites`、`-Seconds`、`-Tag`、`-Ride plane\|train`、`-RideHour`、`-IdleFlow`、`-ExtraArgs`(原样追加到命令行，比如 `-dpcvars=<变量>=<值>` 对比单个画质变量)。同时每 5 秒记一次 `nvidia-smi`(显存、占用、温度、功耗)到 `gpu.csv` |
| `run_all.ps1` | 一整套基线：主四场景(白天室内/夜晚室内/出门潮/路口)两遍、飞机、火车(各自一个进程，上车前跳到 10:00)、走钟的静息、细分采集、堆栈采样。约 25 分钟 |
| `summ.py` | `python summ.py <运行目录>...`：把各目录的 `ue_*.json` 汇成一张表(帧时间分布、各单元耗时、内存) |
| `parse_gpu.py` | `python parse_gpu.py <game.log> [最小ms]`：解析 deep 模式里 `ProfileGPU` 的表格，按采样段列出 GPU 各阶段耗时 |
| `parse_hitch.py` | `python parse_hitch.py <game.log> [条数]`：解析 deep 模式里 `stat dumphitches` 的慢帧统计树，按采样段汇总 |
| `stack_tree.py` | `python stack_tree.py <stacks_*_folded.txt> <平均帧ms> [根函数正则] [最小占比] [最大深度]`：sample 模式的堆栈采样，按函数的包含占比排序并打印调用树 |
| `asset_audit.py` | UE 无界面 Python(关着编辑器跑)：`UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript=<本文件> -unattended -stdout -FullStdOutLogOutput -nosplash`，把 `/Game` 下贴图、静态网格、骨骼网格、材质、声音的尺寸/面数/Nanite/材质槽等写成 csv 到 `Saved/PerfBaseline/asset_audit/`。只读，不保存资产。贴图尺寸看 `dimensions_tag` 列(流式贴图没加载时接口返回的是占位尺寸) |

三种模式：`clean` 是干净基线(只有逐帧数据和内存报告，数字用来比对)；`deep` 带 Insights 追踪、慢帧统计树、GPU 分段、截图、场景普查(统计和 LLM 很重，帧时间不能当基线)；`sample` 只多一个游戏线程堆栈采样线程。
