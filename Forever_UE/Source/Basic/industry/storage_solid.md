# storage_solid.h / storage_solid.cpp

## 职责

`SolidStorage`(`storage_solid`)：固体仓库(2026-12-08)，收所有带`solid`标签的货(现在是小麦/牛肉/汉堡)。由固体仓库建筑(`building_storage_solid`)的库房`room_storage_solid`生成，每间一个。原来按大类分的`storage_wheat`/`storage_beef`/`storage_burger`(没有房间用、没启用)已删。

## 关键设计

- `categories={"solid"}`，`capacity=1000`(单间库房，共享容量池；2026-12-15从500翻倍)，可取可放=**独立仓库**：不设补货需求，工坊内销之后剩下的货全部先存进来(都满了才出口)，之后工坊不够时优先于进口供出去。
- 进出货由Society自动让经营它的仓储组织付款/收款：工厂卖剩的货全部按出口价存进来，工厂不够时按批发价卖出，赚差价(2026-12-15，规则见`Core/industry/industry.md`"物流")。
- `GetName()`全局唯一(static计数器+id+现拼)，计数器存档见`Dependence/common/mod.md`。
- 每种货的存储上限按上个月的城内消耗比例分容量，不会被某一种过剩的货占满(`Core/industry/industry.md`"独立仓库的存储上限")。`solid`是大类，三种货分一间库房。

## 依赖关系

- 依赖：`industry/storage_mod.h`。
- 被谁依赖：`basic.cpp`注册；消费依赖`room_storage_solid`(没有这种房间就不会生成)和三种产品(标签匹配)。
