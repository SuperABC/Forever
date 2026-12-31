# station_train.h / station_train.cpp

## 职责

`TrainStation`(`station_train`)：station域的默认实现之一。

## 关键设计

- 端口坐标/朝向的换算见`station_common.md`(`NearRoadPoint`/`AlongAxisHeadingDegrees`)。
- **端口模型**(`station_mod.md`)：每条轨道 t(t=0/1)有 `inlet t`、`outlet t`、`stop t`，下标=轨道号。`inlet`/`outlet` 在沿路比例 0/1(轨道 0)、1/0(轨道 1)，`stop` 靠近出站口(见下面"停靠位")；深度两档：有存车线的站 0.35/0.65(紧贴两侧站台，中间放存车线)，没有的站还是 0.45/0.55(`TrainStationHasDepot`，见下面"存车线")，端口/连线 z=1.5(3楼地面)。同一条轨道的三个端口朝向相同，两条连线退化成直线。`Route`/`TrainRoute::LayoutRoute` 按"轨道 t = 端口下标 t"取，不再依赖固定的4接口顺序。
- **停靠位**(2026-12-20)：火车是四节编组，总长约 84 米，停靠位是车头那一节的原点，后面三节在它后方。以前停在轨道正中，
  沿路不到 147 米的车站里最后一节就伸到站外。现在让车头前端对齐 3 楼候车厅靠出站口的一端(沿路 0.9 处)：
  从进站口量的比例 = `0.9 - 1.05/沿路长度`(1.05=半节车厢，地图单位)，两条轨道各自按自己的行进方向算。
  候车厅长 0.8 倍沿路长度，车站沿路 >=105 米时整列车都在站台边；更短的车站最后一节仍会超出候车厅。改编组节数或车厢长度时要一起看这里。
- **站内连线**(每条轨道两条，`StraightConnection`)：inlet→stop、stop→outlet 带 `mesh=kTrainTrackMesh`、`meshUnit=kTrainTrackUnit`(0.25，在 `station_train.h`)。没有直通连线(2026-12-21 去掉)：过站不停的线路车直接经过同下标的停靠位，见 `Core/traffic/route.md`。
- **进出站口**(2026-12-21)：每条轨道(线路轨道0/1，有存车线的站再加存车线2/3)各有自己的进出站口，都在楼体两端，站内都是直线。存车线口2+t和线路口t同向，由线路mod(`route_train`)把它和同向的线路口一起用扁S连到站外同一个点(自动布局的O'/I'、手绘线路缺口连到的节点)，岔道在那里。
- **存车线**(2026-12-21)：只有沿路、进深都够的站有(`station_train.h`的`TrainStationHasDepot`：沿路>=11、进深>=5，`building_train_station`据此选3楼模板`preset_station_train_depot_fu-`/`preset_station_train_fu-`，两边同一个判断)。3楼中间两排，深度 0.45/0.55(和同向的线路轨道相邻，`swapDepths` 一起换)，线路轨道这时让到0.35/0.65。下标2+t和轨道t同向：进站口2+t→停靠位2+t→出站口2+t。线路只停 0/1，Core 规划过站不停时也只经过线路停靠过的下标，所以线路车不会开进来。`building_train_station` 在 3 楼对应位置声明车位，开局停的火车吸附到存车线上(见 `Core/traffic/rail.md`)，玩家从这里开出去，在站外的岔道并进线路轨道。
- **火车站：楼体占满整个Building区域**，轨道端口落在楼体范围内：楼体是1楼`preset_station_train_fg+`(大厅+4间`room_empty`，层高0.75)+2楼`preset_station_train_fl+-`(层高0.75)+3楼`preset_station_train_fu-`(层高1.0)，没有地下层，三层各4台电梯，端口 z=1.5(恰是3楼地面，0.75+0.75)。端口世界坐标换算不受楼体 footprint 偏移影响(见`Core/traffic/station.md`)。
- **靠右行驶**：`FACE_NORTH`/`FACE_EAST` 时两条轨道的深度对调(`swapDepths`)，使任何朝向下沿航向走时另一条轨道都在左手边(局部坐标+X东+Y南，右手边=(-hy,hx))。`TrainRoute` 的两端站间铁轨(中轴线两侧偏移)据此保证出站轨在行驶方向右手边，见 `route_train.md`。

## 依赖关系

- 依赖：`Dependence/traffic/station_mod.h`、`Dependence/map/geometry.h`
  (`FACE_DIRECTION`/`PointParams`/`Road`)。
- 被谁依赖：`Basic/map/building_*.cpp`的`TrainStationBuilding`/`AirportBuilding`
  (`stationMod`字段分别指向`"station_train"`/`"station_air"`，依赖表里是站点依赖楼：没有楼就不会生成站点)；
  `TrainRoute::LayoutRoute`/`AirRoute::LayoutRoute`依赖"轨道/跑道 t 的端口下标=t"；`Basic/basic.cpp`注册这三个类型进
  `config.json`的`"station_mods"`。
