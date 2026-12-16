# room_furnish.h / room_furnish.cpp

## 职责

店铺、办公、仓库、工厂、车站、屋顶这些**公共房间**共用的家具布局库(2026-12-16)。每个房间mod在自己的`Layout()`里建一个`furnish::Planner`，按"靠墙一排""成排货架""桌子配椅子"这样的粒度摆，最后`Commit(*this)`交给`RoomMod::AddFurniture`。住宅不用它排家具(公寓在`room_flat.cpp`、别墅在`building_residence_low_furnish.h`，各有按户型的算法)，公寓只借它挂墙上的东西(空调、窗帘、画)。

它不是mod，是`Source/Basic/map`里几个房间共用的工具，和生成的尺寸表`room_furniture_catalog.h`同一类例外。

## 关键设计

- **门朝向坐标系**：所有布局都写成"主门(最宽的一扇)在y=0那面墙、y往里、x沿着门那面墙"，房间真实朝哪、门在哪面墙由`FromRoom`/`ToRoom`转90度的倍数处理，所以同一段布局在四个朝向都对。墙叫`Wall::Near/Far/Left/Right`。yaw约定和`FurnitureSpec`一样：0=正面朝里(+y)，180=朝主门，-90=朝+x，90=朝-x。
- **整体放大1.5倍**(`kScale`)：和住宅的`ROOM_FURNITURE_SCALE`一致。布局里写的都是真实米数，`Wide/Deep/Tall(名字)`返回放大后的尺寸。
- **`Free()`统一检查，摆不下就跳过、不报错**：不出房间、不压已摆的、不堵门(门前2.45m、两侧各0.92m)、不压障碍区(`RoomLayoutInfo::blocked`：楼梯口/电梯/坡道/停车位/屋顶楼梯间，四周再留0.6m)、**房间中心一块**和**每扇门到中心的直线通道**(半宽0.75m)留空——市民走直线到房间中心站着，不会绕家具。椅子这类配套件(`accessory`)可以进中心和通道。
- **整面敞开的一侧不算门**：门洞超过那面墙长的85%(摊位、站台边、大堂)就不清空门前，只留到中心的通道。
- **窗**：高过窗台(离地差0.25m以内不算)的家具不许挡窗，矮的可以放在窗前。住宅规则更严(任何高度都不许)，不走这里。
- **高处的东西**(`Hang/HangAny/HangAt`)：不占地，只要不出房间、不盖住门窗洞、不和别的挂件重叠、底下没有顶着它的高家具。`CeilingSign`是吊牌，只在层高不超过6.5m的房间挂。
- **露天**(`RoomLayoutInfo::openAir`)：不限高。
- **随机**：全走`GetRandom`(房间mod自己的随机流)。
- 组合件：`Table`(桌子+椅子，放不下整组就一件都不放)、`TableAny`(同上但自己从墙角找位置，小房间用)、`Pair`(靠墙一件+面朝墙的一件)、`Grid`(行列铺满)、`Scatter`(随机撒)、`Desks`(背靠背工位)、`FinishRoom`(空调、垃圾桶、绿植、挂画、钟、灭火器箱按面积收尾)。

## 验证

ModTest的`CheckRoomLayouts`对每个房间mod跑15种尺寸×8次(含带障碍区、露天的样本)：不出房间、不重叠、不堵门、不压障碍区、不挡窗、不顶天花板。

## 局限

- 房间不知道自己在几楼、哪面是外墙；没有隔墙。
- 家具不挡车(`FurnitureCollision`只挡人)，停车房的布局只沿墙放东西，绝不摆进车道。

## 依赖关系

- 依赖：`map/room_mod.h`、`common/utility.h`(`GetRandom`)、`room_furniture_catalog.h`。
- 被谁依赖：除`room_villa`外的全部`room_*.cpp`。
