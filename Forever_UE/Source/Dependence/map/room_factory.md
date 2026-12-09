# room_factory.h / room_factory.cpp

## 职责

`RoomFactory`是`RoomMod`(Room(房间))的注册表/工厂：负责创建、销毁、枚举已启用的Room(房间)类型。

## 关键设计

- **最小注册表**：只有`registries`(id->注册项)和`liveInstances`(实例->id)两张表；全部公开方法(含析构函数)都是`virtual`，调用永远落在构造这个Factory实例的那一侧，registries内部节点的分配和析构使用同一侧的堆分配器，不会跨DLL堆损坏。详见`Source/Dependence/README.md`"关键设计"一节。
- **`creator`/`deleter`是裸函数指针，不用`std::function`**：mod侧注册的都是无捕获lambda，天然可以转成函数指针；`std::function`内部堆缓冲由一侧分配、另一侧释放，实测会在Factory析构时崩溃。
- **`DestroyRoom`必须走注册时mod提供的`deleter`**，不能Factory直接`delete`：通过`liveInstances`反查实例对应的注册id再取出`deleter`调用，保证跨DLL的`new`/`delete`成对。
- **"启用"的含义**：已注册且在`config.json`的`room_mods`数组里列出(即`configuredArgs`里有这个id)才算启用，`CreateRoom`/`CheckRegistered`/`GetRegisteredIds`都据此判断，见`Source/Core/story/script.md`"mod_dependences"一节。
- **`GetRegisteredIds()`按id排序返回**(2026-12-08)：`registries`是无序表，遍历顺序随桶数/插入历史变，卸载重载mod之后会和第一局不同；Core按这个顺序加权随机、依次占位，所以必须稳定(CoreTest unload套件"重建的世界和第一次一致"就是因为这个挂过)。
- **参数传递**：调用方在`RegisterConcept`之前调用`SetModArgs`，把`config.json`数组解析出的(id, 参数字符串)表交给Factory，一直保留在`configuredArgs`里；`CreateRoom`直接按id查出参数字符串传给`creator`，由mod自己的`creator`决定怎么用，Factory不替mod调用任何"创建后初始化"钩子。
- **tag与自带component(2026-12-09)**：`RegisterRoom`多两个可选的static函数指针(默认nullptr，老的注册调用不用改)，同`OrganizationFactory`注册static函数的做法，不用建实例就能查：
  - `TagsFunc`返回tag->权重表(mod里static变量的const引用，只读)；`GetTags(id)`转发，`GetTagCandidates(tag)`返回已启用、带这个tag且权重>0的(id, 权重)，按id排序(加权随机要稳定)，字符串在宿主这一侧拷贝。
  - `ComponentFunc`返回房间自带的component id；`GetComponent(id)`转发(没注册/没启用/没声明返回空串)。建筑分配房间没给component时Core用它，见`building_mod.md`"按tag分配"。
  - 约定：tag非空、权重不为负(ModTest检查)。权重0=不参与抽签，只当建筑的退化房间用(Basic的通用房间room_flat/room_shop/room_restaurant/room_stall/room_office就是各自tag的退化房间，以后加了同tag的房间想取代它就把它的权重改成0)。自带component可以不声明(2026-12-09用户放宽：office/flat只声明tag，component由建筑给；建筑按tag抽到它又没给component时Core抛异常)；声明了就要写进这个房间的存在依赖(ModTest只查它存在，依赖声明要作者自己写)。房间mod的写法：`static const std::unordered_map<std::string, float>& GetTags()`、`static const char* GetComponent()`，注册时`&Xxx::GetTags, &Xxx::GetComponent`。
- **`GetLiveInstances()`**：返回当前存活实例和它们的注册id，存档收集各mod的命名计数器/状态版本用，见`Source/Dependence/common/mod.md`。

## 依赖关系

- 依赖：`map/room_mod.h`。
- 被谁依赖：`Source/Core/common/registry.h`的`Registry`持有唯一实例，由各域管理类通过引用使用——`Core/map/map.h`(`Map::roomFactory`引用)、`Core/map/room.h`、`Core/map/building.h`(`Layout`里创建房间)。
