# scheduler_factory.h / scheduler_factory.cpp

## 职责

`SchedulerFactory`是`SchedulerMod`(Scheduler(下班调度))的注册表/工厂：负责创建、销毁、枚举已启用的Scheduler(下班调度)类型。

## 关键设计

- **最小注册表**：只有`registries`(id->注册项)和`liveInstances`(实例->id)两张表；全部公开方法(含析构函数)都是`virtual`，调用永远落在构造这个Factory实例的那一侧，registries内部节点的分配和析构使用同一侧的堆分配器，不会跨DLL堆损坏。详见`Source/Dependence/README.md`"关键设计"一节。
- **`creator`/`deleter`是裸函数指针，不用`std::function`**：mod侧注册的都是无捕获lambda，天然可以转成函数指针；`std::function`内部堆缓冲由一侧分配、另一侧释放，实测会在Factory析构时崩溃。
- **`DestroyScheduler`必须走注册时mod提供的`deleter`**，不能Factory直接`delete`：通过`liveInstances`反查实例对应的注册id再取出`deleter`调用，保证跨DLL的`new`/`delete`成对。
- **"启用"的含义**：已注册且在`config.json`的`scheduler_mods`数组里列出(即`configuredArgs`里有这个id)才算启用，`CreateScheduler`/`CheckRegistered`/`GetRegisteredIds`都据此判断，见`Source/Core/story/script.md`"mod_dependences"一节。
- **`GetRegisteredIds()`按id排序返回**(2026-12-08)：`registries`是无序表，遍历顺序随桶数/插入历史变，卸载重载mod之后会和第一局不同；Core按这个顺序加权随机、依次占位，所以必须稳定(CoreTest unload套件"重建的世界和第一次一致"就是因为这个挂过)。
- **参数传递**：调用方在`RegisterConcept`之前调用`SetModArgs`，把`config.json`数组解析出的(id, 参数字符串)表交给Factory，一直保留在`configuredArgs`里；`CreateScheduler`直接按id查出参数字符串传给`creator`，由mod自己的`creator`决定怎么用，Factory不替mod调用任何"创建后初始化"钩子。
- **`GetLiveInstances()`**：返回当前存活实例和它们的注册id，存档收集各mod的命名计数器/状态版本用，见`Source/Dependence/common/mod.md`。
- `RegisterScheduler`多一个`PowerFunc power`(static、无捕获、返回float，裸函数指针)，`GetPower(id)`转发调用，id未注册返回0.f：`Populace::AssignSchedulers`按CDF加权给市民随机分配调度器类型，不能为查权重去构造实例，和`OrganizationFactory::GetPower`同一个模式。**权重必须在[0,1]**(2026-12-11)：ModTest检查，游戏运行时Core用`ClampModWeight`夹紧到[0,1]并警告(见`Core/common/registry.md`"权重上限")。
- **保底人数**(2026-12-16)：`RegisterScheduler`最后两个参数可以不给。`CountFunc count`(`static int GetCount()`)：开局先保证这么多市民分到它；`AcceptFunc accept`(`static bool AcceptCitizen(int age, bool female)`)：这几个人只从返回true的市民里随机挑，不给就是谁都行(开局分配时还没有工作和住处，只知道年龄和性别)。按权重抽到的人不看条件。
  和权重互不影响，开局先按数量分，剩下的人再按权重抽：

  | 数量 | 权重 | 效果 |
  |---|---|---|
  | 0(或不给) | >0 | 只按权重抽 |
  | N | 0 | 恰好N个，以后出生、迁入的人抽不到 |
  | N | >0 | 至少N个，其余的人和以后的新市民也可能抽到 |

  符合条件的人不够就有几个分几个(打警告)；保底只在开局做一次，这些人死亡或离城不补。剧情用`spawn_npc`写明scheduler的不受影响、不占名额。例(全城唯一一个成年女性)：
  ```cpp
  static float GetPower() { return 0.f; }
  static int GetCount() { return 1; }
  static bool AcceptCitizen(int age, bool female) { return age >= 18 && female; }
  // 注册
  factory->RegisterScheduler(MyScheduler::GetId(), create, destroy, &MyScheduler::GetPower, &MyScheduler::GetCount, &MyScheduler::AcceptCitizen);
  ```

## 依赖关系

- 依赖：`populace/scheduler_mod.h`。
- 被谁依赖：`Source/Core/common/registry.h`的`Registry`持有唯一实例，由各域管理类通过引用使用——`Core/populace/populace.h`(`Populace::schedulerFactory`引用)、`Core/populace/scheduler.h`。
