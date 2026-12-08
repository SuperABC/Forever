# storage_solid.h / storage_solid.cpp

## 职责

`SolidStorage`(`storage_solid`)：固体仓库(2026-12-08)，收所有带`solid`标签的货(现在是小麦/牛肉/汉堡)。由固体仓库建筑(`building_storage_solid`)的库房`room_storage_solid`生成，每间一个。原来按大类分的`storage_wheat`/`storage_beef`/`storage_burger`(没有房间用、没启用)已删。

## 关键设计

- `categories={"solid"}`，`capacity=500`(单间库房，共享容量池)，可取可放=**独立仓库**：不设补货需求，只在工坊产出超过出口阈值时接收多余的货，之后有需求方缺货时优先于进口供出去(取货顺序先只能取的、再可取可放的，见`Core/industry/industry.md`)。
- 货物进出时Society按批发价让经营它的仓储组织付款/收款(同价买卖，不赚钱)；仓储组织目前只有工资和房租支出，收入见TODO.md。
- `GetName()`全局唯一(static计数器+id+现拼)，计数器存档见`Dependence/common/mod.md`。

## 依赖关系

- 依赖：`industry/storage_mod.h`。
- 被谁依赖：`basic.cpp`注册；消费依赖`room_storage_solid`(没有这种房间就不会生成)和三种产品(标签匹配)。
