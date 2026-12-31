# station_bus.h / station_bus.cpp

## 职责

`BusStation`(`station_bus`)：路边公交站。公交站不走Building/Lot路径：自动站由`AssignRoads`按路网放置，编辑器里的站由`AssignManualRoads`放置。

## 关键设计

- `stationType="bus"`；站牌模型`signAssetPath`=`/Game/Asset/Basic/Roadnet/Traffic/SM_BusStop_Sign.SM_BusStop_Sign`(`Tools/Internal/Props/fam_traffic.py`生成，立杆+双面标志+空白线路板，无文字)，立杆离人行道内侧边缘1.25米，和行道树对齐。
- **`AssignRoads`(棋盘格大路公交站)**：只放在4车道大路(`GetVehicleLanes(0/1).size()>=2`)、长度`CalcDistance()`在[24,96]的`Road`上，靠中点两侧各放一个站(`rightSide`=side0)。井字路网没有4车道大路，所以没有自动公交站。
  - 只放在平直地面段：资产名以`_t`结尾(隧道)、端点z<0、两端高度差>0.05(坡道)的不放。
  - 每侧单独找位置(`BusFindStopPosition`)：把路口缩进(`GetSetback`)和本侧车辆开口(`GetOpenings()`里`isVehicle`且`forwardSide`同侧，含小路接入和建筑出入口)当堵点，在补集里长度>2的路段中取离路中点最近的，站距段端至少1；任一侧没有合格路段就整条路不放站(成对才能掉头)。站在每侧最外侧车道上由Core的`ResolveAccessLane`保证。
  - 站名=路名+该路名下的序号(`RoadStationRequest::name`，如`东西第3路1`)，按路名计数，同名路(同一条横/竖线被路口切成多段`Road`)序号接着往下走。
- **手动站`AssignManualRoads`**：编辑器“路网路线”里`station=="station_bus"`的站由它摆放(`StationFactory::RegisterManualAssign`登记；Core发现数据里有本mod的站且登记了手动函数时只调它、跳过自动`AssignRoads`)。每站：`roads[stop.road]`→`BusProjectToRoad`(64段采样找(x,y)的垂足，线性插值出弧长t)→`BusFindStopPosition`从目标t往两侧找最近的合格位置；整条路都没有合格段就硬放在t上并告警。单行道空侧兜底换到有车行道的一侧(两侧都没有则丢弃)。`RoadStationRequest::name`=`BusStopName(线下标,站下标)`(`bus_stop_name.h`，`BusStop_L<线>_S<站>`，下标是`roadLines`全局下标)，`display`是编辑器里起的站名(`TransitData::RoadStop::name`)；route_bus按`name`连线。

## 依赖关系

- 依赖：`Dependence/traffic/station_mod.h`、`Dependence/map/geometry.h`(`FACE_DIRECTION`/`PointParams`/`Road`)。
- 被谁依赖：`basic.cpp`注册；`route_bus`按`stationType`匹配站点。
