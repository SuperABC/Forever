# class.h / class.cpp

## 职责

Core 层跨文件常用类型的**前向声明汇总**，按 `// Common`、`// Map`、`// Populace`、`// Society`、`// Story`、`// Industry`、`// Traffic`、`// Player`、`// Polit` 分组。`Common` 组是 `Time`、`JsonValue`；`Story` 组还有 `ScriptContext` 结构体；`Polit` 组是 `Polit`、`Party`、`Service`。

## 关键设计

- 只包含 `class Foo;` / `struct Foo;` 声明，没有类型定义。需要完整类型的文件仍要自己包含对应头文件。
- `class.cpp` 只有 `#include "class.h"`：让这个头有一个自己的编译单元，检查头文件自包含，也保持 Core 的 `.h`/`.cpp`/`.md` 配套约定。
- 这份表是共享声明的首选位置：新增被多个头文件前向引用的类型时，加到对应 domain 分组。它不是编译器强制的唯一入口——当前仍有头文件在文件内局部前向声明（例如 `story/script.h`、`industry/industry.h`、`player/player.h`）；这些声明目前仍能编译，但同名类型改动时要一起检查。

## 依赖关系

- 依赖：无。
- 被谁依赖：Core 下需要前向声明的头文件和 `.cpp`。
