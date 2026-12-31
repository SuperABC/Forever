# ForeverWeatherFrameworkComponent.h / .cpp

## 职责

天气的UE表现层。Core的`Weather`(`Player::GetWeather()`，类型`cloudy`/`rain`/`snow`+强度，见`Source/Core/player/weather.md`)和
`Wind`(`Player::GetWind()`，风力，见`wind.md`)只决定当前的天气和风，这里把它们翻译成云量、阳光/雾、树的风、雨雪粒子、水花、
地面变湿/积水/积雪、闪电和雷声、雨雪风的环境音，并在变化时按现实时间平滑过渡。雪地上的脚印和车辙由`UForeverTrailFrameworkComponent`记，这里的雪地贴花读。

分两处更新：
- **`UpdateWeather(dt, weather, wind)`**：由`AForeverFrameworkActor::Tick`在`player->Tick`之后调(先广播`weather_change`事件，再调它，再调
  `vegetation->UpdateWind`——风的倍数由它先写入)。推进天气状态：各项参数向目标过渡、地面状态(潮湿/积水/积雪)涨落。
- **组件自己的Tick**(`TG_PostUpdateWork`，排在相机更新之后，同水面组件)：跟着相机走的东西——遮挡图、水位图、地面贴花、粒子、环境音。

资产都由`Tools/Internal/Weather`生成(`/Game/Asset/Core/Effects/Weather`，材质里的算法见那里的README)，运行时`LoadObject`；缺了只警告一次，对应的效果跳过。
无画面运行(`-nullrhi`)时不创建任何画面相关的东西。

**加载阶段预热(`WarmUp`，2026-12-26)**：`AForeverFrameworkActor`的生成阶段最后调`WarmUp()`，提前`EnsureWeatherGenerated`加载全部材质/贴图/音效、建粒子网格和地形图，拍一次遮挡图并建水位图，再把地面贴花和雨雪粒子临时显示2帧并调`PrecachePSOs()`，把首次进入雨雪状态才发生的同步加载、材质/PSO首次使用和遮挡捕获开销放到加载界面后面。预热结束后正常路径(当前还是晴天)会重新隐藏它们；`TickComponent`只在预热帧临时抬可见性。

## 天气和风怎么换算成表现

Core给的四个0~1的量(`FWeatherState`，`current`是正在显示的值、向目标过渡)：

| 量 | 来源 | 决定什么 |
|---|---|---|
| `cloudiness` 云量 | `Weather::GetCloudiness()`：`cloudy`就是强度，`rain`/`snow`是0.5+0.5×强度 | 云、阳光、雾 |
| `rain` 雨 | `rain`天气的强度，否则0 | 雨丝/雨幕/水花的多少、雨声、地面湿到和积水到什么程度、水面涟漪 |
| `snow` 雪 | `snow`天气的强度，否则0 | 雪花/雪幕的多少、雪声、地面积雪积得多快 |
| `wind` 风力 | `Wind::GetIntensity()` | 树的摆动、雨雪斜多少、风声 |

**云量**按三个标定点分段线性(都是`EditAnywhere`)：

| 云量 | 云的铺满程度/密度(引擎材质的尺度) | 太阳强度× | 透过云的直射光 | 雾× | 看起来 |
|---|---|---|---|---|---|
| 0 | `clearCoverage`-0.4 / `clearDensity`0.008 | 1 | 1 | `clearFogScale`1 | 晴空，零星一两朵云 |
| 0.5 | `fullCoverage`0.36 / `fullDensity`0.012 | `fullLightScale`1.3 | `fullSunVisibility`0.1 | `fullFogScale`1.6 | 云刚好铺满整个天空，亮的阴天，影子很淡 |
| 1 | `thickCoverage`1.0 / `thickDensity`0.03 | `thickLightScale`0.65 | `thickSunVisibility`0.03 | `thickFogScale`3.5 | 厚厚的一层灰云，天很暗，没有影子 |

中间值：0.25大约半边天有云。**阴天的光照**(2026-12-23)：地面上的直射光不是靠调暗太阳，而是太阳开了**云影**(引擎按体积云算的云影图)，
云把太阳挡住多少、地面的直射光就少多少，影子跟着变淡；"太阳强度×"乘在太阳上，决定云和天空被照得多亮——环境光(天光)是实时捕获天空得来的，
所以它就是环境光的亮度：云刚铺满时比晴天还亮一点(整片天都是亮的云)，云再厚才暗下去。"透过云的直射光"是给不吃云影的东西用的估计值
(雾里的阳光散射、雨雪粒子和水面的高光)。同一个机位正午测到的平均场景亮度(截图测试`shot`打的EV100，相对晴天)：

| 云量 0.25 | 0.5 | 0.75 | 1.0 | 雨1.0 | 雪1.0(地面全白) |
|---|---|---|---|---|---|
| -1.3档 | -1.7档 | -2.6档 | -3.5档 | -3.1档 | -1.7档 |

铺满程度/密度是引擎体积云材质自己的尺度
(材质默认-0.2/0.008；越大越满，负数才是零散的云)；`fullCoverage`是2026-12-22按截图标的：0.2还露着几块蓝天，0.45已经是没有纹理的一整片。
雾倍数乘到天空组件的基准雾浓度上，1=薄雾(基准不能为0，远处LOD靠它遮)。

**天很暗**(`IsDarkWeather()`)：正在显示的云量到`darkOnCloudiness`(0.75)以上算暗得要开灯，降回`darkOffCloudiness`(0.70)以下才算不暗(留一段免得在边界上反复开关)。
FrameworkActor每帧把它传给路灯(`UpdateLamps`，车灯跟着路灯)和房间灯(`UpdateRoomLights`→Core的`RoomLights::Update`，置上给房间mod的"天黑了")。

**风力**：树的风力倍数=`Lerp(calmWindStrength 0.4, stormWindStrength 4, wind^0.8)`，风速倍数=`Lerp(calmWindSpeed 0.8, stormWindSpeed 1.8, wind)`
(倍数1是植被组件的基准)。微风(0.15)约1.2倍，中等风(0.5)约2.5倍。雨雪的水平速度也乘这个风力倍数。

## 过渡

`current`的四个量每帧按现实时间指数趋近目标(`transitionSeconds`，默认20秒走完约95%)，差得很少了就直接等于目标
(否则阳光/雾每帧都在变一点点，大气和全局光照得每帧重算)。

**直接到位**：`UpdateWeather`隔了几帧没被调(刚开局/读档，或者跳了一段时间——跳时间期间FrameworkActor不调它)时，各项参数和地面状态
直接取当前天气该有的值，不从上一个状态慢慢过渡。所以开局脚本里的`change_weather`一进游戏就是完整的效果，睡一觉醒来雪也已经积好了。
**读档例外**：存档里带了地面覆盖率时，恢复后的第一帧只跳过`UpdateGroundState`，保留恢复的潮湿/积水/积雪值；之后的帧照常推进。其余参数(云/光/雨雪强度)仍按天气直接到位。

## 光照/雾/风/云(借力已有组件)

- `UForeverSkyFrameworkComponent::SetWeatherScales(lightScale, fogScale, sunVisibility, overcast)`：太阳(月光)强度和补光乘`lightScale`，雾浓度乘`fogScale`，
  太阳在雾里的散射乘`sunVisibility`(不然云影下的雾比地面还亮)，天光按`overcast`(云量0.25→1平滑到1)往暖色校一点(阴天的天光偏蓝)。云影在天空组件里开，见它的.md。
- `UForeverVegetationFrameworkComponent::SetWindScale(strengthScale, speedScale)`：风力/风速倍数(由Core的风力换算，见上)，写进`MPC_Wind`，树的摆动跟着变。
- `UForeverWaterFrameworkComponent::SetRain(rain)`：雨的强度，水面组件写进`MPC_Water`，水面材质按它画雨点的涟漪(水面材质引用的参数集已经满了，读不了`MPC_Weather`)。
  反过来读它的`IsCameraSubmerged()`：相机整个在水下时雨雪粒子全部隐藏(半透明的粒子会直接画在水面前面，看着像悬在水里)。
- 云：关卡里有`AVolumetricCloud`就复用，没有就Spawn，材质用引擎自带`/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst`的动态实例，
  驱动标量参数`cloudCoverageParameter`=`Cloud_GlobalCoverage`、`cloudDensityParameter`=`Cloud_GlobalDensity`。参数名对不上时只警告一次并列出这个材质实际有的标量参数。

## 地面状态

三个0~1的量，写进参数集`MPC_Weather`(任何材质都能读)：

| 状态 | 怎么变 | 快慢(现实秒) |
|---|---|---|
| `wetness` 潮湿 | 向`clamp(雨×5)`匀速靠拢：雨强0.2以上就全湿，毛毛雨湿得少一点 | 涨`wetSeconds`20 / 退`drySeconds`150 |
| `puddle` 积水 | 向雨的强度匀速靠拢 | 涨`puddleSeconds`75 / 退`drainSeconds`300 |
| `snowCover` 积雪 | **只看下了多久**：下雪时每秒涨`max(雪,0.05)/snowSeconds`，不封顶地涨到1；不下了每秒退`1/meltSeconds` | `snowSeconds`100(大雪从0积满) / `meltSeconds`240 |

- 积水和雨的强度是一一对应的(材质里水位=0.84×`puddle`)：0.25约一成的平地有水坑，0.5约三分之一，0.75约四分之三，1.0约95%——最大的雨地面几乎全是水。
- 积雪：雪的强度只决定积得多快，小雪(0.3)约5分半积满，大雪(1.0)100秒；时间够长都能积满。0.5约四分之三的地面是白的，1.0全盖住。
- `wetness`/`puddle`/`snowCover`写进`SAVE_SECTION_UE`的`weatherWetness`/`weatherPuddle`/`weatherSnowCover`，读档由`AForeverFrameworkActor::RestoreControlledPawn`恢复到本组件(2026-12-29)。**跳时间后的直接到位**仍照旧：潮湿和积水取目标值，积雪在下雪时直接取1、不下雪取0(用户确认短跳也铺满/清掉没问题)；只有读档恢复不走这条覆盖。

## 遮挡图

雨雪落不到屋里、桥下，地面效果也不该出现在那些地方。办法是一张**遮挡图**：一个朝正下方看的正交`USceneCaptureComponent2D`
(在相机上方`occlusionCameraHeight`=1000米)拍场景深度，存进单通道浮点渲染目标(`occlusionSize`=204.8米见方，`occlusionResolution`=2048，一个像素10厘米)，
记下每个位置"从天上往下看到的第一个面"的高度。粒子低于这个面就不画，水花的落点高度直接取它，地面贴花只画在贴着这个面的像素上。
它只知道每个位置最高的那个面在哪；雨雪粒子、水花以及地面湿/积水/积雪的可见性都只看这一张图，不再从斜方向另拍天空可见度。

- 只在需要时手动拍(`UpdateOcclusion`)：相机离上次的中心超过`occlusionMoveDistance`(8米)，或者过了`occlusionInterval`(3秒，周围的楼和树是陆续加载出来的)。
  晴天且地面干透时不拍。触发后把遮挡图排进`captureQueue`：站着不动每3秒左右重拍一次，开快车时按移动距离触发。
- 中心对齐到16个像素的整数倍(重拍前后像素格子在世界里不动)，坐标是整数厘米(材质里和大世界坐标相减不丢精度)。
- 画面的右=世界+X、下=世界+Y：贴图坐标=(世界坐标-中心)/边长+0.5。
- 只拍不透明物体的深度：光照、阴影、后处理、半透明、贴花、雾都关掉。
- **全部植被不进遮挡图**(2026-12-27)：所有ISM植被(树、灌木等全部植被)和非静态树Prop都加进`HiddenComponents`/`HiddenActors`。
  所以树下不再被树挡住雨雪，也不会因树而少湿/积水/雪；树上本身不积水、不画水花。雨雪粒子、水花、地面贴花和湿地面都按没有植被处理。
  地形仍拍进遮挡图，因为水花落点和粒子落到地面要靠它取高度；山坡/坡脚的雪 mask 问题继续记在 `TODO.md` Bug。
- **会动的东西不拍进去**：骨骼网格(显示标志关掉)、所有Pawn(车、人)、停着的车的替身(`HiddenActors`)。遮挡图隔一阵才重拍，拍进去的话它们开走之后
  原地会留下一块"影子"。代价是车和人身上没有湿/雪的效果，雨也会穿过车身——所以另有一条：
  玩家坐着的载具，包围盒里不画雨雪(`UpdateParticles`里把各网格组件的包围盒在车身坐标系里合起来传给粒子材质)。
  地面贴花怎么认出它们(2026-12-23 改)：像素比附近8个遮挡图像素记的顶面**都**高出一截(14厘米起，36厘米全算)就是没拍进遮挡图的活动物体，不画。
  只看"离顶面多远"不够——那个容差是按表面的陡峭程度放宽的(山坡上相邻像素记的高度本来就差一截)，人腿、车身侧面这些陡的面会被放进来，小腿上就挂一层雪。

**粒子查遮挡图时留的余量**(2026-12-22，修"建筑里漏雨雪")：
- 一个粒子不只查自己那一个点：前后左右各隔`shelterMargin`(60厘米)再查一个点，取最高的顶面。屋檐、墙根、门窗洞外面这一圈不下雨雪。
- 远层的一片雨幕/雪幕有两三米宽，左右两边再各查两个点。原来只查中心：中心落在旁边矮一截的屋顶或室外时，半片雨幕会横着穿墙伸进旁边更高的屋子里。
- 粒子的四边形整个都得在顶面以上：斜雨丝按下边较低的那个角截断(有风时四边形是歪的，远层能低出半米)，雪花按四边形最低的角淡出，
  水花只画落点以上的部分。原来按中线/中心算，屋顶只有一层薄板的房间(顶层、单层的大厅)里能看到它们从天花板下面露出一小截。

**水位图**(`UpdateWaterLevels`)：相机周围128×128个地形格，每格存4个角"浪尖能到的高度"(`ForeverWater::CornerLevel`+`CornerAmplitude`×浪幅，没水的格是-1e9)，
相机离图中心超过四分之一张图才重填。地面贴花用它跳过水面以下和浪刷得到的岸边，水花用它跳过落在水面上的(水面材质自己画雨点的涟漪，
见`Tools/Internal/WaterMaterial`)。用浪尖而不是基准水位，是因为遮挡图会把水面连同那一刻的浪拍进去。

## 可见性掩码：单张遮挡图 + 贴雪时柔化(2026-12-26)

可见性只有一张图：上面那张204.8米见方、2048像素、每像素10厘米的**正上方遮挡深度图**。2026-12-23加的四张斜向
天空可见度图及其`SkyMap`/`SkyInfo`/`SkyCenter`参数已删除；不再从斜方向拍摄。好处是每轮重拍从最多五次捕获降到一次，
也不再受以前“只对离相机65米内生效”的限制。

- 可见性掩码仍只有这一层：每个像素以自己为中心，在**水平半径1米的圆盘**里取8个样点(按面积均匀、用像素/帧噪声旋转，
  靠TAA平均)，每个样点按遮挡深度判断是否贴着顶面，再按双线性权重回原像素。圆形邻域的平均露天比例就是模糊后的mask。
  `smoothstep(0.5,1)`再把“过半露天”映射到0~1，和旧的柔化一样只让渐变长在开放侧，屋顶/顶棚内侧不会因模糊渗进雪。
- **高度基准**：每个采样点独立判断它自己是不是地形——取该点的地形图高度(同`BuildTerrainMap`的插值)和该点遮挡图顶面比，对得上就是地形，按露天算(不拿旁边的坡面当遮挡)。
  不是地形的采样点才看中心像素：中心是地形时用该点地形高度作基准，否则直接用中心像素的Z和采样点顶面比。不做任何坡度外推。高度差另留**1米容差**，超出部分才进入原来上下14厘米贴合、36厘米以外的固定过渡带。
  非地形没有统一的坡度规律，按斜率补偿不可靠，所以已去掉(2026-12-27)。
- **不再按到相机的距离分层或截断**：只要顶视遮挡图还有效，远近、空中俯视脚下都用同一套1米柔化。遮挡图本身
  204.8米见方，边缘约13米用`inside`渐回“不做遮挡判断”；这是唯一还按范围收尾的地方，不是按到相机距离的阈值。
- **全部植被已经排除出遮挡图**(2026-12-27)：树、灌木等全部植被都不参与顶视深度，树下和露天一样积雪，不再有树冠投影的少雪带；
  树、灌木上也不会有水花/积水。顶棚、屋檐和建筑仍照常遮挡。地形保留在遮挡图中(粒子/水花要取它的高度)，山坡/坡脚的 mask 问题还记在 `TODO.md`。
- 雨雪粒子仍然只看遮挡图+余量；水面以下/浪刷的岸边仍由水位图排除。窗玻璃在天气正交深度里整片不透明仍服务于这唯一一张遮挡图。
- `Forever.WeatherInfo`只报告正上方遮挡图读数；`Forever.WeatherDump`只输出这一张深度图。

**地形图**(`BuildTerrainMap`，开局建一次)：整张地图一个格点一个像素的浮点贴图，R=高度、GB=按前后左右各一格算的平滑法线。地面贴花拿不到材质法线，
用的是从深度重建的(一个三角形一个朝向)；没细化的地形10米一格、两个大三角形，"太陡挂不住雪"按它算的话盖上雪后一个个面清清楚楚。
贴花里用同一条对角线规则(同`Map::SampleHeight`)算出像素位置的地形高度，对得上(近处60厘米内，每远100米再放宽4米——远处是低精度的地形网格)就认定是地形，
法线换成4个格点插值的平滑法线；楼、路、细化过的地形照旧用深度法线。256的地图约1MB，1024的约17MB。

## 地面贴花

三个`UDecalComponent`(颜色、法线、粗糙度各一个，三个通道要的不透明度不一样)，盒子跟着相机走、pitch=-90朝下投影，水平半径`decalRadius`(4公里)、垂直半高`decalHalfHeight`(1.5公里)。
贴花按屏幕像素算，盒子多大不影响开销，所以直接盖到看得见的最远处(站在高处也看不到雪的边界)；遮挡图范围以外的地方不做遮挡判断。
`SortOrder`=100盖在别的贴花上面。地面三个状态都≈0时隐藏。材质里的算法见`Tools/Internal/Weather/README.md`。

**人物、载具、植被不接天气贴花(2026-12-27)**：`AForeverCharacter`的身体和头像、`AVehicleElement`的主车网格和只给网格的线路车、`AParkedVehicleProxy`的各部件，以及全部植被ISM都设了`bReceivesDecals=false`；非静态树通过`UForeverPropFrameworkComponent::AddProp(..., false)`连生成后的组件一起关。这样地面贴花不会盖到人、车、树上。UE 只有这个逐组件总开关，所以这些表面也不接其它 decal(例如路灯的光斑)。

## 粒子

五层，都是普通的`UStaticMeshComponent`，每帧挪到相机位置，位置全由材质在顶点阶段算：

| 层 | 网格 | 材质 | 内容 |
|---|---|---|---|
| 近雨 | 近层(3万个，20米盒子) | `M_WeatherRain` | 一根根雨丝 |
| 远雨 | 远层(1.2万个，70米盒子) | `M_WeatherRain`+雨幕贴图 | 一个粒子是一小片雨幕，近层范围内不画 |
| 水花 | 水花(9千个，32米盒子) | `M_WeatherSplash` | 落点高度取遮挡图，循环播放序列帧，每轮换位置；离相机十来米就淡掉 |
| 近雪 | 近层(和近雨同一份网格) | `M_WeatherSnow` | 一片片雪花，带飘动、自转、贴近镜头虚化 |
| 远雪 | 远层(和远雨同一份) | `M_WeatherSnow`+雪幕贴图 | 一个粒子是一小片雪幕 |

- **网格**(`BuildParticleMesh`)开局时用`FMeshDescription`现拼成临时的`UStaticMesh`(快速构建：原样拷进顶点缓冲，不合并顶点、不剔除零面积三角形)：
  每个四边形的4个顶点都在盒子里同一个随机点上，UV0=角，UV1/UV2=4个随机数(全精度)。雨和雪共用网格，显存里只有三份。
- **每帧写给材质的**(`UpdateParticles`)：盒子边长、强度(显示多少比例的粒子)、累计下落位移(按速度逐帧累加，风变了粒子不会跳；除以盒子边长后对16取模)、
  相机位置在盒子里的小数部分、遮挡图相对相机的位置、载具包围盒。所有坐标都相对相机，不碰大世界坐标。
- **雨丝的方向和长度**按雨相对**观察目标(玩家操控的人或车)**的速度算(速度×`rainStreakSeconds`，相当于快门时间)：车开得快时雨丝会迎面斜过来。
  速度用观察目标位置的差分(平滑过，换目标和瞬移那一帧不算)。不用相机位置：第三人称相机在4米长的摇臂上绕人转，转视角时相机自己的切向速度(每秒十来米)
  比雨的下落速度还大，雨丝方向会跟着视角乱变(2026-12-23修)。
- 风向借用树的风向(`GetWindDirection`)，水平风速=`precipitationWindSpeed`(150 cm/s)×风力倍数；下落速度`rainFallSpeed`/`snowFallSpeed`。
- 强度≈0的那几层隐藏；相机整个在水下时全部隐藏。数量、大小、不透明度都是属性(改数量/盒子要重开一局)。

## 闪电和雷声(2026-12-23)

纯表现，不进Core、没有脚本事件。雨的强度超过`lightningStartRain`(0.5)才有：刚过门槛平均`lightningSlowInterval`(45秒)一道，雨最大时`lightningFastInterval`(7秒)一道，
间隔按指数分布随机(夹在0.3~2.5倍均值之间)。每道随机一个方位，距离在`lightningNearDistance`(600米)~`lightningFarDistance`(7公里)之间按面积均匀取(远的多)。

- **闪光**：一盏方向光(`lightningLight`)，设成1号大气光(0号是太阳/月亮)，所以云层和场景都被它照亮。**不投影**(用户定：屋里也跟着亮一下，觉得效果差再改)。
  平时不显示(1号大气光一存在，云的着色就多算一盏灯)，雨大到会打闪时才显示、强度0，闪的那零点几秒给亮度：2~4下脉冲，每下瞬间亮起、约45毫秒衰减。
  光从落点那边斜上方照过来(近的仰角大)。
- **亮度按当前曝光定**，不是固定的照度：一公里外的一道把一块中灰的表面照到"当前曝光下的白"的`lightningFlash`(1.5)倍，再按距离的1.5次方衰减(夹在0.03~3倍)。
  曝光系数用一个视图扩展(`FForeverWeatherExposureProbe`)读引擎自动曝光上一帧的结果，只在不打闪时记。固定照度的话白天的暴雨里要几万lux才看得出来，
  同样的数夜里和屋里会整屏刷白。实测：白天暴雨3公里外的一道约3500 lux(+0.4档)，0.8公里约2.8万lux(+1.4档)；夜里1公里的一道只有75 lux，但夜景被照得像阴天的傍晚(+4档)。
- **闪电本体**：一块立着的面片(引擎的平面网格+`M_WeatherLightning`，不透光叠加)，从落点的地面(`Map::SampleHeight`)到`lightningBoltHeight`(4.5公里)高，
  宽是高的四分之一，垂直于"相机到落点"的方向；贴图里4条带分叉的闪电随机挑一条、随机左右翻转，顶端渐隐进云里。亮度`lightningBoltBrightness`(25)同样是
  "当前曝光下的白"的倍数(材质里除以曝光系数)，和闪光同步闪，远的暗一些。
- **雷声**：四条合成的单声道音效(`/Game/Asset/Sound/thunder_near_1/2`带炸裂声，`thunder_far_1/2`只有滚雷；`Tools/Internal/SoundGen/soundgen.py`)。
  按距离÷340米/秒延迟播放，1.5公里内用近的两条；越远越小(0.6公里约1.1，3公里0.4，再远0.2)，音调随机±8%，再乘`thunderVolume`；头顶有遮挡时和雨声一样变闷变小。
- `Forever.Lightning [公里] [偏右多少度]`手动打一道；`lightningDebugHold`>0时手动打的那道亮着不灭这么多秒(截图用)。

## 脚印和车辙(读痕迹图)

`UForeverTrailFrameworkComponent`(见它的.md)把相机周围谁在哪压过地面记进一张按世界坐标回绕的贴图。这里每帧：
- 把它的四级贴图设到地面贴花上(`TrailMap0`~`TrailMap3`)，最细一级的边长、分辨率、级数、窗口留边写进`MPC_Weather`的`TrailInfo`，各级的窗口中心写进`TrailCenter0`~`TrailCenter3`；
- 定它的保留时间(`SetLifetime`)：下着雪时雪越大压痕填平得越快(雪强0→1对应600→90秒)，不下了900秒。

贴花里有积雪、高度对得上(±45厘米，桥上桥下、楼上屋顶靠这个区分)的像素：压实的雪发暗发蓝、透出一点底下的地面(路面上的车辙发黑)、法线往坑里歪、
细颗粒被压平、坑沿外面一圈略亮；雪薄的地方直接露出地面。

## 环境音

四个不带方位的循环音(`UAudioComponent`，双声道原样放)，资产在`/Game/Asset/Core/Sound/weather_*`，由`Tools/Internal/SoundGen/soundgen.py`合成、
`Tools/Internal/import_sounds.py`导入，走项目默认的"世界声音"分类，受设置里的音量控制：

| 声音 | 多响 |
|---|---|
| 小雨 `weather_rain_light` | 雨强0→0.35渐入，雨再大就让位给大雨(留四分之一) |
| 大雨 `weather_rain_heavy` | 雨强0.35→1渐入 |
| 风 `weather_wind` | (风力-0.15)/0.6：微风(0.15)以下没有声音，中等风(0.5)约六成，0.75以上最响；风越大声调越高 |
| 雪 `weather_snow` | 雪强0→0.6渐入(下雪本来就很安静，只有一层发闷的底噪和雪粒落下的沙沙声) |

再各乘`rainVolume`/`windVolume`/`snowVolume`。**头顶有遮挡时变闷变小**：每0.2秒从相机朝上打一条Visibility射线(楼板、屋顶、车顶、桥)，
挡住了就在0.6秒内把音量乘到`shelteredVolume`(0.4)、低通滤到`shelteredLowPass`(1100Hz)。音量到0的循环音停掉，不占声道。

## 控制台命令

- `Forever.SetWeather <cloudy|rain|snow> [强度]`：对第一个有`Player`的`AForeverFrameworkActor`走和脚本`change_weather`同一条路`Player::SetWeather`
  (重置自动换天气的倒计时，风也按新天气重抽)；强度不写按0.5，名字非法时提示。
- `Forever.SetWind <风力>`：同脚本的`change_wind`(`Wind::Set`)。
- `Forever.WeatherInfo`：当前云量/雨/雪/风力、是不是"天很暗"、观察目标的速度、地面状态、遮挡图中心，以及相机正下方那个像素读出来的顶面高度，写进日志。
- `Forever.WeatherTune <属性名> <数值>`：运行中改本组件的一个float/int属性，调效果用，不存盘。
- `Forever.Lightning [公里] [偏右多少度]`：打一道闪电。不写距离就随机；第二个数是落点在镜头正前方偏右多少度(0=正前方)，不写就随机方位。
- `Forever.WeatherDump <目录>`：把唯一那张正上方遮挡深度图存成灰度PNG，查"这里为什么有/没有雪"用。
- `debugView`属性设1(`Forever.WeatherTune debugView 1`)：地面贴花直接输出(露天程度, 坡度够不够平, 是不是地形)三个量，查同样的问题。

## 依赖关系

- 依赖：`map/map.h`(地形图、闪电落点的地面高度)、`player/player.h`+`player/weather.h`+`player/wind.h`(Core)、`ForeverSkyFrameworkComponent`、`ForeverVegetationFrameworkComponent`、`ForeverWaterFrameworkComponent`、
  `ForeverTrailFrameworkComponent`(痕迹图)、`Water/WaterQuery.h`(水位)、
  `Element/VehicleElement.h`+`ParkedVehicleProxy.h`(遮挡图不拍车、玩家载具的包围盒)、`AVolumetricCloud`、引擎模块`MeshDescription`/`StaticMeshDescription`。
- 被谁依赖：`AForeverFrameworkActor`(`weatherFramework`成员，`Tick`里调用)。
