# ForeverGreenFrameworkComponent

绿化区(`Green`，设计见`Source/Core/map/green.md`)的UE层。画**自定义装饰物**和**地面**：

- **地面**(2026-12-21，`BuildGrounds`)：对`GetGroundMaterialPath()`非空的绿化区调`Map::BuildGreenGround`拿三角形(只在可建设格子上，z=格子高度)，全部绿化区共用一个`UProceduralMeshComponent`(Static、`RF_Transient`、BlockAll碰撞、不生成重叠事件、**不投影**——程序网格不是Nanite，投影会走虚拟阴影的非Nanite路径，贴地薄片的影子也看不见)，每块绿化区一个section。z=高度×1000+`GREEN_GROUND_HEIGHT`(19.95cm：编辑器填充时贴着路的边往路里伸了0.5m压在人行道下面，比人行道顶面的20cm低0.05cm免得打架；低0.01cm远处还会闪)；**侧壁**：`BuildGreenGround`顺带给出地面外轮廓的线段(多边形边落在铺了地面的格子上的部分+铺/没铺格子之间的格子边)，从地面顶往下立到地形下5cm(`GREEN_WALL_DEPTH`)，法线朝外、正反绕序都加，不加下表面；法线全部朝上(材质靠`VertexNormalWS`判断水平面)；Core的三角形面积>0，按(a,c,b)传给UE才是正面朝上(同路口网格)；UV=世界xy占位(`M_Building`按世界坐标平铺)。材质`LoadObject`后建MID，`Frame=(cos,sin)`按`GetGroundRotation()`，和相邻那栋楼的楼体空隙地面对齐。重新生成时先销毁旧的网格。

- `GenerateGreens(Map*)`：遍历`Map::GetGreens()`，把每个`Green::GetDecorations()`(Core已按包围盒换算成世界坐标、多边形外的已丢弃)静态网格按网格合并成`UInstancedStaticMeshComponent`(Static，`RF_Transient`，挂在FrameworkActor上)。骨骼网格和Actor交给`ForeverPropFrameworkComponent`按相机距离生成/销毁。
  Z = `Map::SampleHeight(x,y)` + `decoration.z`(离地高度，地图单位)，再乘1000转cm；缩放是资产原尺寸的倍数；`yaw`是弧度(Core已乘过π/180)，UE侧转度。
- 静态网格常驻、不做LOD(数量少)；加载失败只警告一次(`UModAssetSubsystem`)。
- 树不在这里：`Map::InitVegetation`把绿化区的树请求并进全图植被，由`ForeverVegetationFrameworkComponent`渲染。
- 活动圆、导航点不画；玩家导航线见`ForeverTrafficFrameworkComponent.md`"绿化区目标"。
- 调用时机：`AForeverFrameworkActor::GenerateGreenMesh()`，在"生成植被模型"之前(Z取地形高度，必须在地形生成之后)。读档同样重画(装饰物来自存档)。
