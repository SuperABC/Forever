# CoreTest

## 职责
无画面的 Core 自动化测试程序(`x64/Release/CoreTest.exe`)，用法与套件说明见 `Source/Test/README.md`。
工程是 `CoreTest.vcxproj`，在本目录的 `CoreTest.sln` 里(连同 Dependence/Core/Basic 和 `FaultMod`，编这个 sln 就把要测的库一起编了)。

## 文件分工
- `main.cpp`：参数解析、套件表、子进程分发、汇总与退出码。
- `test_framework.*`：`TestRun`(Check/Metric/Note，写 json/txt 报告，子进程导出/父进程导入)、FNV 哈希、`ReadProcessMemory`/`RecordMemory`(进程私有内存 MB 与相对上次记录的增量，各套件在关键点调用)。
- `test_options.h`：命令行选项与 quick/full 默认值(地图 256/1024、3/24 个月、种子 {11,12}/{11..14})。
- `process_util.*`：自身路径、起子进程(重定向输出+超时)、崩溃过滤器(打印模块+RVA，配合 .map 解析)。
- `world_build.*`：`LoadTestConfig`(注入顶层 seed 并给每个 mod 条目注入派生 `--seed`)、`BuildWorld`(与 UE 同顺序，逐阶段计时/漏包计数/签名)、`ComputeFingerprint`。
- `child_world.*`：世界/套件子进程的入口与父进程驱动、指纹比较。
- `suite_mods.cpp`：只查 mod 接进 Core 之后的事(id 全局唯一、Registry 认得、计数器复位、Config 的 mod 参数)；对 mod 本身的测试在 `Source/Test/Mod`(ModTest，给 mod 作者用，不依赖 Core)。
- `suite_unload.cpp`：一局结束后的泄漏和mod dll卸载/重载(唯一会销毁世界的套件)，见`Source/Test/README.md`的unload条目。
- `suite_scheduler.cpp`：日程mod的保底人数和选档(`SelectService`)，假scheduler注册进`Registry`的工厂，在子进程的世界里跑，跑两遍比对挑中的人。
- `suite_dialog.cpp`：对话的`record`/`label`/`voice`解析、对话历史(`Core/story/dialog_history`)的搜索正确性(和暴力子串查找比对)、存档往返和搜索耗时，在本进程里跑，见`Source/Test/README.md`的dialog条目。
- `FaultMod/`：fault套件专用的mod dll(地形mod`terrain_fault`在`DistributeTerrain`时抛`DataException`)，输出到所有dll_paths之外的`x64/FaultMod`，见`FaultMod/FaultMod.md`。
- `suite_fault.cpp`：故障注入，验证异常体系的规则(三类异常、`ErrorScope`、`GuardData`、坏数据、mod里抛异常(测试自带的假mod，不经过dll)、出错后的收尾)，见`Source/Test/README.md`的fault条目。和unload一样会销毁世界。
- `suite_rail.cpp`(2026-12-21)：有轨载具和轨道排队(`Core/traffic/rail.md`)。不建世界的部分用手搭的小轨道图测岔道选择(最左/最右、直角、往回折不选)、车身链前进/倒车(车尾选岔道、车厢间距不变、走到头停住)、占用表(交叉冲突、相距0.5的平行轨道不冲突)；子进程`rail_world`在默认测试世界里：存车线上的车都吸附成有轨载具，开一列出站停到线路轨道上、没人管，模拟到它被送回车位(全程车身不重叠、后面的线路车晚点)，再模拟一天看晚点追回。
- `suite_*.cpp`：各套件；在子进程里跑的套件主体在 `FindSuiteBody`(suite_random.cpp)里登记。`plateau`等按对象循环的检查改成按全城汇总成一条(违规数/总数/第一个样本)，避免几千条同名的通过记录；只验证测试夹具是否还原的检查删掉。

## 关键设计
- 多种子在子进程里跑：Registry/mod 计数器/DLL 静态状态不会复位，同进程第二个世界无法比较；崩溃也只标记该种子失败。
- quick档为省时间：polit/demography/econ/save 只跑第一个种子(显式--seed/--seeds照用户给的)；polit/demography/econ 跳过只为“同种子日志/摘要逐字节一致”的第二遍重跑。full仍跑全部种子和比对。
- 每日推进用 Core `WorldStep`，与 UE 的 StepWorld 是同一份实现。
- 世界不析构(Core 对象互持裸指针，进程随后退出)。

## 注意
- 含 C++ 转义的文件不要用 shell heredoc 写(转义会被破坏)，用 Write/Edit。
- `suite_green.cpp`的套件父进程自己派生一份config(只换路网/地形为MapEditor的demo)，再用`RunSuiteInChildren`起子进程，所以子进程读的是派生config。
- 新增套件：写 `XxxSuiteBody` + `RunXxxSuite`，在 suites.h、`FindSuiteBody`、main.cpp 套件表、vcxproj/filters 里各登记一处。
