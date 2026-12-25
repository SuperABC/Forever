# component_stall.h / component_stall.cpp

## 职责

`StallComponent`(`component_stall`)：路边摊摊位的component，`room_stall`自带它，每个摊位各一个。由路边摊组织(`organization_stall`)认领，一个组织一个。

无字段、无逻辑的trivial占位，只有`GetId()`/`GetType()`/`GetName()`和命名计数器。

## 关键设计

- 每个类只有`GetId()`/`GetType()`/`GetName()`和命名计数器(`count`/`id`)。`GetName()`按`<类名><id>`现拼，保证全进程唯一(见`CONVENTIONS.md` §5)。
- `GetInstanceCounter()`/`SetInstanceCounter()`供存档保存/恢复`count`，见`Source/Dependence/common/mod.md`。
- `.cpp`里只有计数器定义、构造函数和`GetName()`，没有其它逻辑；保留它是为了满足"每个`.h`配一份`.cpp`"的约定(header self-contained检查)。

## 依赖关系

- 依赖：`Source/Dependence/map/component_mod.h`(`ComponentMod`基类)。
- 被谁依赖：`Source/Basic/basic.cpp`(`RegisterModComponents`注册全部 component)；`building_*.cpp`里`Layout()`以字符串形式引用各`GetId()`(Basic层文件间不互相`#include`)。
