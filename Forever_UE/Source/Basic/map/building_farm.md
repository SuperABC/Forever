# building_farm.h / building_farm.cpp

## 职责

`FarmBuilding`(`building_farm`)：农场，2026-12-08 替换原来的低密度工业建筑(`building_industry_low`，已删)。只在工厂低密度分区(`AREA_INDUSTRY_LOW`)上有权重。临街一角一间小屋(`room_farm` + `component_farm`，由`organization_farm`经营)，地块其余部分成排种卫矛灌木。

原低密度工业建筑里随机出现的牧场已经单独做成`building_ranch`(和农场各占一半，共用小屋模板，见`building_ranch.md`)；汉堡厂(`room_burger_factory`)放进高密度工业的`building_burger_factory`。

## 关键设计

- **静态方法**：`RandomAcreage()=2000*(1+rand)^2`(2000~8000，平方随机)，`GetAcreageMin()=2000`，`GetAcreageMax()=8000`，`GetPower`只在`AREA_INDUSTRY_LOW`返回1，`Assign`不显式占位。
- **朝向**：`direction<0`(权重CDF/`FillRemainder`落地)时从`boundaryRoads`里有路的边里随机挑一条(先排序再随机，同seed可复现)；都没路就按原样朝北。小屋靠这条街。
- **小屋**：沿街宽`kHutWidth=1.0`、进深`kHutDepth=0.8`(地图单位)，离街边、侧边各`kHutInset=0.2`，随机靠西角或东角；地上1层(层高0.4)，没有地下室。位置先在朝北坐标系里算(原点quad西北角，+X东+Y南)，再按`facing`换成`footprint`的quad局部比例(换算同`BuildingLayoutLibrary::InversePoint`；朝西/东时宽深和quad的X/Y互换)。
- **小屋模板**`preset_farm_hut_fg`：整个楼体就是一个single，北墙正中2m门，另外三面墙开窗；地面+屋顶；行人导航一个节点(0.5,0)连outside和这个single。几何由`Saved/FarmLayoutGen/gen_farm.py`生成(复用OfficeHighLayoutGen的`Level`)，标签由`Tools/Internal/Building/tag_layouts.py`打。
- **灌木田**(`LayoutTrees`)：用`Layout`存下的`facing`和小屋矩形(朝北坐标系，植被进存档、读档不再调`LayoutTrees`，所以不用存)。每个农场整块田只种一种变体(A~J随机)；田离地块边`kFieldMargin=0.3`，离小屋`kHutClearance=0.3`。行方向随机(沿街或垂直于街)，株距=`max(冠径*1.1, 0.1)`，行距=株距+`kRowPath=0.1`，行在田里居中；和小屋避让区相交的行切成两段。每段一个`AddTreeLine`，Core的`Vegetation`给每株随机朝向和缩放抖动。
- **灌木资产**：`/Game/3rdParty/European_Spindle_wk1ncbxja/Low/wk1ncbxja_tier_3/StaticMeshes/SM_wk1ncbxja_Var{A..J}`。2026-12-08原地减面：A B C D E J 用资产自带的LOD1当唯一一级，F G H I 只留LOD0，然后开Nanite(保持面积)。材质：原`MI_wk1ncbxja`挂在Fab插件的`/Fab/Materials/Standard/M_MS_Foliage`上(没开Nanite/ISM使用标记、插件目录存不进去，游戏里显示不出材质)，改挂项目里新建的`Materials/M_wk1ncbxja_Foliage`(遮罩+双面植被，`BaseColorTexture`底色×`Tint`，`Mask`=ORT：R不透明度遮罩/G粗糙度/B透射×`TranslucencyStrength`；风摆读苔藓树同一张`MPC_Wind`，按离根高度`saturate(h/WindHeight=150cm)^2`加权，幅度=`WindStrength×WindScale(0.25)`，参数都能在MI里调)；网格第二个槽(原广告牌LOD用的`MI_wk1ncbxja_Billboard`)也指向`MI_wk1ncbxja`，广告牌MI和贴图现在没人用。`kPlants`里的半径是各变体包围盒XY半长的较大值(地图单位)，换资产要跟着改。渲染设置(剔除距离/投影/碰撞)由UE植被组件按网格大小统一定，见`Source/Forever/Framework/ForeverVegetationFrameworkComponent.md`。
- **空调外机**(2026-12-16，用户要求)：小屋背面墙外靠西角放一台`AcOutdoor`(`AddDecoration`)，屋里的挂机由`room_farm`摆。

## 外观

小屋整个是一个结构`hut`，外墙和屋面成套，每栋从`kHutStyles`里随机一套。材质名见`Tools/Internal/Building/materials.py`，共用部分见`building_style.md`。

| 外墙 `outside_hut` | 屋面 `roof` |
|---|---|
| Mud | WoodSlatDark |
| WoodSlat | SteelGrey |
| Rubble | Slate |
| BrickWhite | SteelBlue |

- **地面**：小屋以外整块地(`gapMaterial`)是泥土`Dirt`，上面种灌木。
- **室内**：住宅类默认(`Interior::Residence`)，地板固定橡木`FloorOak`。
- **室外布置**：住宅花园(`yard::Style::Garden`，密度0.6)，只摆在小屋周围`kHutClearance`=0.3(3m)以内，不占灌木田，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`BuildingMod`基类、`AddTreeLine`)、`common/utility.h`(`GetRandom`)；用字符串引用`room_farm`/`component_farm`。
- 被谁依赖：`Source/Basic/basic.cpp`(注册；依赖表声明`component_farm`、`room_farm`)。
