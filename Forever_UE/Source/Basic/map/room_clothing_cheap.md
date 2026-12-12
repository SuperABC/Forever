# room_clothing_cheap.h / room_clothing_cheap.cpp

## 职责

`CheapClothingRoom`(`room_clothing_cheap`)：廉价服装店营业room(2026-12-11)。中/高密度商业按`shop` tag抽房间时抽到它，`organization_clothing_cheap`认领它的组件、在这里配`job_clothing_cheap_saler`。

## 关键设计

- **tag**：`GetTags()`声明`shop`(权重0.5)，自带component `component_clothing_cheap`(`GetComponent()`)，注册时交给RoomFactory；自带component写进了它的存在依赖(`basic.cpp`)。同tag的退化房间`room_shop`权重是0，只在没有候选时兜底。
- 属性：工位2、房租20元/天、`isStorage`+`storageType="storage_clothing_cheap"`(廉价服装的库存，见`industry/storage_clothing_cheap.md`)；门同`room_shop`(名字"廉价服装店大门"、挂`door_shop_entrance`脚本)。不摆家具(同`room_shop`)。

## 依赖关系

- 依赖：`Source/Dependence/map/room_mod.h`。
- 被谁依赖：`basic.cpp`注册；`building_commerce_high/middle`按`shop` tag抽到；`organization_clothing_cheap`按`component_clothing_cheap`配岗。
