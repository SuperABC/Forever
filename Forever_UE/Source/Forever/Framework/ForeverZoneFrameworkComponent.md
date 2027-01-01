# ForeverZoneFrameworkComponent.h / .cpp

## 职责

`GenerateZones(Map*)`在`Map::InitZones()`之后调用一次，遍历`map->GetZones()`并对每个`Zone`生成：

1. `GetWalls()`里的围墙实例(`BuildWallSegment`)；
2. `ZoneMod::internalRoads`里的园区内部道路路面(`BuildInternalRoad`)；
3. 进出园区的检测碰撞盒(`BuildCollisionBox`)；
4. 自定义模型(`BuildDecorations`)；
5. `GetGapMaterialPath()`指定的园区空隙地面(`BuildGround`)。

**这个组件不画园区内部建筑**：`map->GetBuildings()`里的所有建筑(包括园区内部建筑)统一由`ForeverBuildingFrameworkComponent`渲染。**园区大门也不在这里**：门由`ForeverDoorFrameworkComponent`按玩家距离流式加载。园区内部建筑只经由`Zone::GetInternalBuildings()`参与碰撞盒Z范围的合并。

## 关键设计

- **共享ISM**：`GetOrCreateWallISM(meshPath)`按网格资产路径在`wallMeshInstances`里缓存`UInstancedStaticMeshComponent`，网格经`UModAssetSubsystem::LoadStaticMesh`加载。围墙和内部道路共用同一缓存；每个ISM设`Static`(注册前)、`SetGenerateOverlapEvents(false)`，挂在组件所属Actor的Root下。
- **围墙分段**(`BuildWallSegment`)：`wall.direction`决定参考边(局部坐标原点在园区矩形中心，WEST/EAST为竖向、NORTH/SOUTH为横向)。`marginStart`/`marginEnd`从两端沿边收缩，`depth`沿法线偏移；`depthInward=true`时向园区中心量，否则向外。**进深用完整的`wall.depth`，不是一半**：沿边方向的端点收缩也按完整`depth`，两轴用同一个值，相邻墙的中心线端点才能重合；否则墙角露缝或两堵墙相交。局部点按园区旋转转到世界，`Z=zone.GetGroundZ()*1000+ZONE_HEIGHT_EPSILON`(`ZONE_HEIGHT_EPSILON`=10cm，用于避免和地形共面)。
分段数量用和Core车道、路面、内部道路、轨道共用的`MapGeometry::FitTileCount`：每节缩放后长度在`[0.75,1.5]×unit`内，取最接近`len/unit`的合法整数`n`，每节沿长度轴缩放`actualSegLen/unit`；`n<=0`(连一节unit都铺不出)时这段跳过。围墙是直线段，直接线性插值端点，不走Connection的弧长参数化。边的起止和进深中心也用与Core `Zone::BuildDoors`共享的`MapGeometry::MakeZoneEdge`。
- **内部道路路面**(`BuildInternalRoad`)：每条`ZoneInternalRoadSpec`从`(x1,y1)`到`(x2,y2)`沿路铺网格(和围墙共用ISM缓存)。长度按`meshUnit`分块：用共享的`MapGeometry::FitTileCount`；无合法节数时保留旧行为至少放1块，把整段按该块缩放。横向缩放`width/meshWidth`。高度为`ZONE_GROUND_TOP(20cm)+zone.GetGroundZ()*MapGeometry::kMapUnitCm`，放在园区铺地顶面之上；局部到世界同样按园区原点+旋转换算。`mesh`为空或`meshUnit`/`meshWidth`不为正时跳过(这种内部道路仍可有导航，只是不画)。
- **进出检测碰撞盒**(`BuildCollisionBox`)：每园区一个`UBoxComponent`，组件所有者是框架Actor而不是per-zone Actor(Zone数量远小于Room，盒常驻)。水平=Zone自己的矩形；垂直=全部内部建筑Z范围的并集：按楼层高度累加地下/地上部分，`grade=zone.GetGroundZ()*1000+ZONE_HEIGHT_EPSILON`，底部=grade−总地下深度，顶部=grade+总地上高度。**没有内部建筑的Zone不建盒**；内部建筑指针全为空导致范围无效时也不建。碰撞Profile为`"Trigger"`，`Static`，在注册前设好位置/旋转/尺寸。
  Overlap回调只对玩家Pawn响应；从`zoneBoxNames`(组件→注册时拷下的园区名)取名字，再通过框架Actor的Story组件发`enter_zone`/`leave_zone`事件。事件目标脚本不是生成时保存的指针：回调经`GetFrameworkActor()`缓存/找到框架Actor，调用`Map::GetZone(name)`和`Zone::GetScript()`现查。`FindZoneNameOfBox`供`DescribeLocation`按世界坐标反查园区名。
- **自定义模型**(`BuildDecorations`)：`Zone::GetDecorations()`的世界摆位Core已经按园区朝向换算好，组件按`(x,y,z)×1000`放世界坐标后Z再加`ZONE_HEIGHT_EPSILON`。资产经`UModAssetSubsystem::Load(assetPath, animPath)`加载。静态网格用`ModProp::Place`常驻；骨骼网格和Actor交给`UForeverPropFrameworkComponent::AddProp`按相机距离生成/销毁。园区的树不在这里画，由全图统一的`UForeverVegetationFrameworkComponent`负责。
- **园区地面**(`BuildGround`)：只有`zone.GetGapMaterialPath()`非空才生成。材质运行时`LoadObject`，再建MID并把`Frame=(cos(zoneRot),sin(zoneRot),0,0)`写入，供铺地材质对齐园区朝向(程序网格没有逐实例数据)。在园区局部系里，用Zone的轴对齐矩形减去所有内部建筑的旋转矩形(道路不扣，路面自己盖在上面)：水平扫描线的断点取Zone边界、所有障碍角点的Y，以及不同障碍边两两交点的Y；每个水平带内用障碍的X区间排序，从左到右切出空隙梯形，三角化成一块`UProceduralMeshComponent`。Z固定为`ZONE_GROUND_TOP`(20cm，和建筑1楼gap条带顶面同高)。`Static`、不投影(贴地薄片影子看不见，程序网格也不是Nanite)、正反两种绕序都加、`CreateMeshSection`开碰撞并设`BlockAll`、不产生重叠事件。不能整块铺一片平面：会盖住建筑1楼的楼梯口/地下室入口。

## 依赖关系

- 依赖：`map/map.h`(`Map::GetZones`)、`map/zone.h`(`Zone`的墙/内部道路/内部建筑/装饰/空隙材质)、`Dependence/map/zone_mod.h`(`ZoneWallSpec`/`ZoneInternalRoadSpec`)、`map/building.h`(算碰撞盒Z范围)、`map/geometry.h`(`FACE_DIRECTION`)、`Element/ModProp`与`ForeverPropFrameworkComponent`(装饰)、`Mod/ModAssetSubsystem`(网格/资产加载)、`ForeverStoryFrameworkComponent`(进出事件)、`UInstancedStaticMeshComponent`/`UProceduralMeshComponent`/`UBoxComponent`/`UMaterialInstanceDynamic`。
- 被谁依赖：`AForeverFrameworkActor::GenerateZoneMesh()`(阶段“生成园区模型”，在`GenerateRoadnetMesh()`之后、`GenerateBuildingMesh()`之前)；Story组件通过本组件的Overlap事件收到进出园区通知。
