# script_factory.h / script_factory.cpp

## 职责

`ScriptFactory`是`ScriptMod`(Script(剧情脚本))的注册表/工厂：负责创建、销毁、枚举已启用的Script(剧情脚本)类型。

## 关键设计

- **最小注册表**：只有`registries`(id->注册项)和`liveInstances`(实例->id)两张表；全部公开方法(含析构函数)都是`virtual`，调用永远落在构造这个Factory实例的那一侧，registries内部节点的分配和析构使用同一侧的堆分配器，不会跨DLL堆损坏。详见`Source/Dependence/README.md`"关键设计"一节。
- **`creator`/`deleter`是裸函数指针，不用`std::function`**：mod侧注册的都是无捕获lambda，天然可以转成函数指针；`std::function`内部堆缓冲由一侧分配、另一侧释放，实测会在Factory析构时崩溃。
- **`DestroyScript`必须走注册时mod提供的`deleter`**，不能Factory直接`delete`：通过`liveInstances`反查实例对应的注册id再取出`deleter`调用，保证跨DLL的`new`/`delete`成对。
- **`RegisterScript`重复注册同一id会拒绝覆盖并`debugf`警告**（保持第一次注册的creator/deleter）：已存活实例必须用创建它的那个deleter释放，覆盖会让它们被另一个mod的deleter释放。
- **`DestroyScript`找不到注册项（deleter）时保留`liveInstances`记录、只打日志，不销毁实例**：Factory绝不直接`delete`Mod DLL `new`出来的对象，宁可留着也不丢指针。
- **"启用"的含义**：已注册且在`config.json`的`script_mods`数组里列出(即`configuredArgs`里有这个id)才算启用，`CreateScript`/`CheckRegistered`/`GetRegisteredIds`都据此判断，见`Source/Core/story/script.md`"mod_dependences"一节。
- **`GetRegisteredIds()`按id排序返回**(2026-12-08)：`registries`是无序表，遍历顺序随桶数/插入历史变，卸载重载mod之后会和第一局不同；Core按这个顺序加权随机、依次占位，所以必须稳定(CoreTest unload套件"重建的世界和第一次一致"就是因为这个挂过)。
- **参数传递**：调用方在`RegisterConcept`之前调用`SetModArgs`，把`config.json`数组解析出的(id, 参数字符串)表交给Factory，一直保留在`configuredArgs`里；`CreateScript`直接按id查出参数字符串传给`creator`，由mod自己的`creator`决定怎么用，Factory不替mod调用任何"创建后初始化"钩子。
- **`CreateFunc = ScriptMod*(*)(const std::string&)`/`DestroyFunc`必须保持裸函数指针**，不要改成`std::function`。
- **`GetLiveInstances()`**：返回当前存活实例和它们的注册id，存档收集各mod的命名计数器/状态版本用，见`Source/Dependence/common/mod.md`。

## 依赖关系

- 依赖：`story/script_mod.h`。
- 被谁依赖：`Source/Core/common/registry.h`的`Registry`持有唯一实例，由各域管理类通过引用使用——`Core/story/story.h`(`Story::scriptFactory`引用)、`Core/story/script.h`、`Core/map/door.h`、`Core/traffic/traffic.h`、`Core/society/society.h`、`Core/populace/populace.h`(各实体创建自己的Script)。
