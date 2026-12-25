# ForeverMemoryReport — 内存泄漏怎么查

## 职责

内存泄漏排查工具：一行日志快照 + 控制台命令，没有运行时逻辑、不持有任何对象。实现在`ForeverMemoryReport.h/.cpp`（命名空间函数`Log(UWorld*, const TCHAR* tag)`加一个
`FAutoConsoleCommandWithWorld`）。快照包含进程内存、UObject数和当前 World 里的几类游戏Actor数：`ACitizenElement`/`ABuildingElement`/`AVehicleElement`/`AAssetElement`
（车辆里有`Route`的线路车另计一个 route 数，仍算在 vehicles 里）。

## 内置的快照

`ForeverMemoryReport::Log(world, tag)`往日志（`Saved/Logs/Forever.log`）打一行：

```
ForeverMemory[<tag>]: used physical X MB (peak Y), used virtual Z MB, UObjects N, actors N (citizens N, buildings N, vehicles N (route N), assets N).
```

- `used physical/peak/used virtual`来自`FPlatformMemory::GetStats()`；`UObjects`是`GUObjectArray.GetObjectArrayNumMinusAvailable()`。
- `actors`是`world`里全部`AActor`；citizens/buildings/vehicles/assets 只在`world`非空时用`TActorIterator<AActor>`遍历并按`IsA`/`Cast`分类（`world`为空时这些数都是0）。
- 进入主菜单关卡时（`AForeverMenuController::BeginPlay`）先`CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS)`再自动打一行，tag=`menu`。
- 控制台命令`Forever.MemoryReport`随时手动打一行（带当前 World），tag=`console`。

## 查泄漏的步骤（反复进出几轮）

1. 开游戏进菜单（第 0 行基线）→ 点开始游戏 → 玩一会儿（走几步、让市民/建筑流式生成一下）→ Tab → **退出游戏** → 回到菜单（又一行）。重复 4~5 轮。
2. 看每次回到菜单那一行：
   - 市民/建筑/载具/资产 Actor 数应当全是 0（世界已经销毁）；不是 0 说明有 Actor 被静态容器或 UPROPERTY 引用拿住没销毁。
   - `UObjects`和`used physical`第一轮会涨（一次性缓存：着色器、资产等），**从第二轮起应当基本持平**；每轮稳定地涨几百 MB/几万个 UObject 就是泄漏。
3. 用同一个存档或同一份 config 对比，别每轮换配置/换随机种子的话数量波动会大。

## 定位是哪一类在泄漏

- UObject 级：游戏里按 `` ` `` 开控制台：`obj list class=StaticMeshComponent`（换成别的类）看数量；`obj list`看总数分布；`obj gc`手动 GC。回菜单后某类数量不降就是它。
- 内存分布：`memreport -full`（输出到`Saved/Profiling/MemReports/`），回菜单前后各一次对比。`stat memory`/`stat memoryplatform`看实时。
- 分配来源（最准）：用`-llm`启动 + `stat llm`，或 Unreal Insights 的 Memory Insights（`-trace=memory`）抓一次完整的「开始→退出→再开始」，在 Insights 里看退出之后仍然存活的分配和调用栈。
- Core里的C++泄漏（`new`没`delete`）：Core静态链接进Forever模块，用的是UE的FMemory，所以反映在`used physical`里；`AForeverFrameworkActor::EndPlay`会同步 delete
  `player/traffic/industry/polit/society/story/populace/map`这8个顶层域对象，各域的析构函数负责释放自己拥有的子对象。更深层（每个类的成员是否都被释放）没有逐个审，用上面的数据说话。

## 设计上不随一局结束销毁的东西

- `Registry`单例（`Registry::Get()`里的函数内 static）、`Config`静态状态等进程级的Core/UE状态：留在进程里；它们的内容每局按当前配置刷新。
- mod DLL：`AForeverFrameworkActor::EndPlay`在各域都销毁之后调`Registry::UnloadMods()`，**正常回到菜单时进程里没有任何mod dll**，所以菜单里可以随意添加/去掉/替换dll，下一次开局
  `RefreshMods()`按当前配置重新加载。卸载不掉的只有还存在活mod实例的dll（连同它的注册项留下），`Registry::UnloadMods`会打`LogForeverCore: Warning`——那是泄漏信号，不是常态。
- mod的`static`命名计数器：dll每局重新加载时随静态数据归零；新开局"加载模组"阶段还调`SaveGame::ResetInstanceCounters()`兜底（因泄漏被留下的dll不会重载）。读档时由存档恢复计数器。

## 依赖关系

- 依赖：各`Element/*Element.h`、`traffic/vehicle.h`（只用`IsA`/`Cast`/`GetVehicle`/`GetRoute`计数）、`EngineUtils`、`HAL/PlatformMemory`、`UObject/UObjectArray`。
- 被谁调用：`AForeverMenuController::BeginPlay`（tag=`menu`）；控制台命令`Forever.MemoryReport`在本`.cpp`注册。
