# building_ranch.h / building_ranch.cpp

## 职责

`RanchBuilding`(`building_ranch`)：牧场(2026-12-08)。和农场(`building_farm`)一样只在工厂低密度分区(`AREA_INDUSTRY_LOW`)上有权重(都是1，各占一半)，面积2000~8000平方随机。临街一角一间小屋(`room_ranch` + `component_ranch`，由`organization_ranch`经营)，地块其余部分随机铺满矮灌木，地里放两头奶牛。

## 关键设计

- **朝向/小屋同农场**：朝向从有路的边里随机挑(排序后随机)，小屋沿街宽1.0、进深0.8、离边0.2、随机靠西角或东角，用农场的`preset_farm_hut_fg`模板。小屋几何(朝北坐标系 → footprint的换算)和农场是两份拷贝(Basic一个mod一组文件)，见`building_farm.md`。
- **草场**：地块离边`kFieldMargin=0.3`、离小屋`kHutClearance=0.3`，挖掉小屋避让区后拆成不重叠的矩形(`FieldRects`：避让区以南整条 + 避让区东西两侧)。`LayoutTrees`在每个矩形里给卫矛灌木最矮的四个变体F/G/H/I各一个`AddTreeArea`(矩形内均匀随机)，株数=面积(平方米)×`kPlantsPerSquareMeter=2`×权重(F 0.35、G 0.3、H 0.2、I 0.15)。游戏配置下全城建筑植被约3~4万株、测试配置约13万株，嫌多先调`kPlantsPerSquareMeter`。
- **奶牛**：`Layout`里在最大的草场矩形(再内缩`kCowMargin=0.3`)里随机撒`kCowCount=2`头，彼此至少`kCowSpacing=0.4`(重试几次，放不下就少放)；`AddDecoration`带`animationPath`(骨骼网格+动画，见`Source/Dependence/map/feature.md`"带动画的模型")。装饰的`position`是楼体(小屋)局部朝北坐标，所以写成相对小屋西北角的偏移(在楼体外也行)。朝向随机，统一循环播放组合动画`A_Cow_EatIdleBreak_01`(吃草接待机小动作，烘焙拼成，见下)，`kCowScale=2`(资产原尺寸长2m高0.93m偏小，2026-12-08用户从1.3改)；每头起始时间随机，所以不同步。只在建筑近处LOD显示。
- 资产：`/Game/3rdParty/Realistic_Cow/Models/Cow/SK_Cow_01` + `Animations/Cow/A_Cow_EatIdleBreak_01`，材质是包里自带的(不依赖Fab插件)。碰撞在资产里(2026-12-08)：物理资产`PHYS_Cow_01`原来是27个碰撞体的布娃娃，改成胯部骨骼`DEF-spine_004`(根骨骼下第一节，动画里几乎不动)上一个紧贴牛身的立方体(45×139×93cm，跟着缩放2倍；排除了尾巴顶点：尾巴在绑定姿势里水平往后伸直约60cm，动画里会垂下来，资产自带的`GetBounds()`把它算进去了，盒子会比尾巴尖还长出一截)、运动学，其余碰撞体的形状清空(Python删不掉碰撞体)；脚本`Saved/CowAnimGen/cow_box_collision.py`。组合动画是我们烘出来的AnimSequence：复制`A_Cow_Eating_01`，把`A_Cow_IdleBreak_01`逐帧接在后面，共6.6秒(吃草2.33+小动作4.27)。两段接缝差很多(吃草低头、小动作抬头，脖子spine_012差128度)，两处接缝(吃草末->小动作首、小动作末->吃草首即循环处)各做20帧(约0.67秒)smoothstep过渡，过渡里每帧最大转角不超过原动画自身(18.2度，在吃草的耳朵动作上)；最后一帧=第一帧，循环无缝。脚本`Saved/CowAnimGen/bake_eat_idlebreak.py`(无界面编辑器跑，编辑器要关)。原地动画，没有根运动。
- **空调外机**(2026-12-16，用户要求)：同农场，小屋背面墙外靠西角一台`AcOutdoor`(`AddDecoration`)，屋里的挂机由`room_ranch`摆。

## 外观

小屋和农场一样：整个是一个结构`hut`，外墙和屋面成套，每栋从`kHutStyles`里随机一套(和农场同一张表，各存一份)。材质名见`Tools/Internal/Building/materials.py`，共用部分见`building_style.md`。

| 外墙 `outside_hut` | 屋面 `roof` |
|---|---|
| Mud | WoodSlatDark |
| WoodSlat | SteelGrey |
| Rubble | Slate |
| BrickWhite | SteelBlue |

- **地面**：小屋以外整块地(`gapMaterial`)是草地`Grass`。
- **室内**：住宅类默认(`Interior::Residence`)，地板固定橡木`FloorOak`。
- **室外布置**：住宅花园(`yard::Style::Garden`，密度0.6)，只摆在小屋周围`kHutClearance`=0.3(3m)以内，不占草场，见`building_yard.md`。

## 依赖关系

- 依赖：`Source/Dependence/map/building_mod.h`(`AddTreeArea`/`AddDecoration`)、`common/utility.h`(`GetRandom`)；用字符串引用`room_ranch`/`component_ranch`。
- 被谁依赖：`Source/Basic/basic.cpp`(注册；依赖表声明`component_ranch`、`room_ranch`)。
