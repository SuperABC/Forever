# room_terrace.h / room_terrace.cpp

## 职责

`TerraceRoom`(`room_terrace`)：露台：遮阳伞桌椅、躺椅、茶桌藤椅、花箱和盆栽，喝茶晒太阳。2026-12-16新增。

## 关键设计

- 没有工位、房租、仓储，不影响经济；市民也不会被分到这里。
- 声明tag `terrace`(权重1)，没有自带component：以后加同tag的新房间，把这里的权重改成0就会被取代。
- **内饰**：`Layout()`用共用布局库摆(`room_furnish.md`)，只看房间大小、门窗和障碍区，不认识具体建筑；全是静态网格，没有选项和脚本。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`、同目录的`room_furnish.*`、`room_furniture_catalog.h`(生成的尺寸表)。
- 被谁依赖：`basic.cpp`注册；低密度办公的屋顶、中密度商业退台和错位叠盒的露台，按`terrace` tag分配，component由建筑给(`component_empty`)。
