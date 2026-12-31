# name.h / name.cpp

## 职责

`Name`是某个具体`NameMod`实例的薄包装——构造时向`NameFactory`要一个实例（按id，如
`"name_chinese"`），把`GetType`/`GetName`/`GetSurname`/`GenerateName`（两个重载）原样
转发出去，析构时交还给Factory销毁。写法照抄`Core/map/terrain.h/.cpp`的`Terrain`类
——`Populace`只通过这层转发访问取名算法，不直接持有`NameMod*`，和`Terrain`/
`Roadnet`/`Zone`/`Building`/`Script`等聚合类"上层只操作Core层包装类"的既有架构一致。

Name和Roadnet一样是"单选"concept（`Config::GetUniqueConceptMod`）——Name这个
concept只需要唯一一个"当前生效"的取名算法给`Populace`用，不是Terrain/Zone/Building
那种按`GetPriority()`/权重多mod叠加。`config.json`的`"name_mods"`数组列出哪个id就用
哪个，见`populace.md`"InitNames"一节。

## 关键设计

- **姓名全局唯一是硬要求**(2026-11-28)：`GenerateName`两个重载都带一个可选的`taken`回调(`Name::TakenFn`)，
  生成的候选撞上`reserve`(脚本占位名)或`taken`返回true(已经被别人用了)就重试，最多`kMaxRetryAttempts`(1000)次；
  仍然没有可用的名字就`THROW_EXCEPTION(ModException, ...)`退出本局——不能静默返回撞名结果，也不能放弃
  (运行时出生的孩子不能删掉)。重试这么多次还撞名是取名mod词库太小，所以归到mod错误(`common/error.md`)；
  开局生成时由`BeginPlay()`的`try/catch`处理(打日志+退出游戏)，运行中(出生/迁入)由CoreGuard回主菜单。
  mod返回空串时原样返回空串(调用方当作这次取名失败)。两个重载都是`const`，`reserve`只读。
  - `Populace::GenerateCitizens`：`taken`=这一轮年表里已经生成过的名字(含之后死掉、没物化成市民的)。
  - `Populace::SpawnNewborn`/`SpawnImmigrant`：`taken`=`FindCitizenByName`(所有已有市民，死亡/离城的市民对象也不删，名字一直占着)。
- **`ReserveName`**：`reserve`（`std::unordered_set<std::string>`成员）+`ReserveName(name)`，剧情脚本的占位名，
  生成器永远不会返回它们。

  调用方是`Populace::InitNames()`——`new Name(...)`之后遍历`Config::GetMainStoryScriptPaths()`，
  对每个主线脚本的`name_reserve`字段（`Script::GetNameReserve(path)`）逐个调`ReserveName`，
  早于`GenerateCitizens(target)`生成任何citizen，见`story/script.md`、`populace.md`"InitNames"一节。

## 依赖关系

- 依赖：`name_mod.h`、`name_factory.h`、`common/error.h`（`DataException`/
  `ModException`）。
- 被谁依赖：`Source/Core/populace/populace.h/.cpp`（`Populace::InitNames()`构造
  `Name*`+调`ReserveName`，`GenerateCitizens()`调`name->GenerateName(...)`/
  `name->GetSurname(...)`）。
