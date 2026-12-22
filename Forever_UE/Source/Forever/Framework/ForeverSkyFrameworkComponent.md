# ForeverSkyFrameworkComponent.h / .cpp

## 职责

昼夜循环：根据`Player::GetTime()`驱动场景里的太阳/月光(同一盏`DirectionalLight`)、环境光(第二盏`DirectionalLight`)、`SkyAtmosphere`、
`SkyLight`、`ExponentialHeightFog`、`PostProcessVolume`，以及画星空和月亮的天穹。不对应`ForeverFrameworkComponent.md`域对照表里的任何一个Framework Actor。

## 关键设计

1. **全部C++驱动，不开自己的Tick**：`AForeverFrameworkActor::Tick()`每帧调`UpdateSky(const Time&)`(见`ForeverFrameworkActor.md`"Tick"一节的规矩)。
2. **程序化生成，不依赖手动摆放**：`EnsureSkyGenerated()`幂等，各个Actor先找关卡里现成的，找不到再`SpawnActor`(环境光、天穹总是新Spawn)。
3. **每帧瞬时重算直接赋值，没有插值**——视觉平滑纯粹来自游戏时钟连续变化(天气缩放的平滑在Weather组件里做)。
4. **没有`UCurveFloat`**，全部是硬编码的三角函数和关键帧。日月星的位置只由游戏日期+时刻算出，**不进存档**。

## 太阳轨迹和昼夜(2026-12-17改成真实轨迹)

- **输入**：游戏时钟(钟点当太阳时，不做时差修正)、日期(一年中的第几天)、纬度(全局设置`latitude`，北正南负，默认30，
  `AForeverFrameworkActor::Tick`每帧从`Player::GetSettings()`读了传给`UpdateSky`，见`Core/player/settings.md`)。
- **世界方向**：东+X、北-Y、上+Z(本项目+Y=南，见`Core/map/map.md`)。`CelestialToWorld(纬度, 赤纬, 时角)`把天球上的点换成世界方向，时角0=正中(北半球在正南)。
- **太阳**：黄经从春分(约第81天)起均匀走一年，赤纬=asin(sin23.44°·sin黄经)(四季)，时角=(钟点-12)×15°。所以太阳东升西落，北半球正午在南边，
  黄经、赤纬、日出日落在`Core/common/daylight`里算，路灯、车灯、室内灯用同一份。日出日落随纬度和季节变：cos(半昼弧)=-tan纬度·tan赤纬，超出[-1,1]是极昼/极夜(`sunriseHour`/`sunsetHour`)。
- **太阳光**：照度`kSunMaxIntensity(100000)×天气光照系数`(阴天地面上的直射光另外被云影挡掉，见"天气缩放")，不按高度打折：贴地平线时的变暗、变红交给大气透射率(大气光源按穿过大气的透射率衰减，
  太阳在地平线下时地面照不到直射光)。太阳落到地平线下约6度(`kTwilightSinAlt`=高度正弦0.1，民用晨昏蒙影)以内灯还当太阳，强度渐到0，
  高空大气还亮着，有晚霞和曙光；再往下才改扮月光(见"夜空")。颜色按太阳高度插值：贴地平线橙红，高度正弦0.35以上接近白色。
- **白天系数**(`currentDayFactor`，0=深夜、1=白天)：日出前`twilightHours`(默认1小时)开始亮、日出后同样时长到满，日落对称；极昼1、极夜0。
  环境光的颜色(强度另有自己的过渡时间，见"环境光")、自动曝光、雾、星星、月光渐入都跟它走，所以太阳一落场景不会瞬间暗下来。
- **大气**：`MultiScatteringFactor=Clamp(这一帧灯的照度/50000, 0.1, 1)`。
- **雾**：密度=`Lerp(0.08, 0.05, 白天系数) × kFogDensityScale(0.5) × weatherFogScale`，夜里浓。`bEnableVolumetricFog`在生成时一次性打开。普通雾和体积雾的起始距离都设为10000cm（100米）；想调整就改`kFogStartDistance`/`kFogDensityScale`。
- **太阳圆盘**：天穹材质画0号大气光的圆盘。2026-12-17之前白天看不到圆盘，是体积云参数尺度错了、晴天也铺满厚云挡住了太阳(见`ForeverWeatherFrameworkComponent.md`)，不是天穹的问题。

## 夜晚变暗(全部按t插值，`Category="Sky|Night"`，PIE里调)

- **环境光**`ambientLight`(颜色：`nightAmbientColor`偏蓝→`dayAmbientColor`中性，日出日落前后混进`twilightAmbientColor`暖色，按RGB线性插值，不走色相免得经过紫红)：不投影的`DirectionalLight`，光会穿透所有几何体，解决没有窗户的封闭室内(地下室)一片漆黑——`sunLight`/`skyLight`的贡献都按"能看到多少天空"算，封闭空间天然是0，
  所以不能用SkyLight代替。强度=`Lerp(nightAmbientLux=2, dayAmbientLux=300, a)×weatherLightScale`(和天空一起随天气变：云刚铺满时略亮，云厚了变暗)。
  强度的系数`a`(`currentAmbientFactor`)不是白天系数(用户定，2026-12-19)：同样的S曲线，从日出前`ambientNightSideMinutes`(10分钟)到日出后`ambientDaySideMinutes`(30分钟)，日落对称；日出日落那一刻约0.16。极昼1、极夜0。
  `SetAtmosphereSunLight(false)`，不参与"谁是大气/云层的太阳"。
- **曝光**(`UpdatePostProcess`，单位EV100，越大越暗)：`AutoExposureMinBrightness=Lerp(nightExposureEV=3, dayExposureMinEV=-10, t)`，`Max=dayExposureMaxEV=20`不分昼夜
  (夜里不设上限，室内开灯等亮处才能自动压暗，否则被高灵敏度曝光爆掉)；`LocalExposureShadowContrastScale`夜1.0、昼0.8。
  `nightAmbientLux`和`nightExposureEV`要配合调：环境光越亮，EV要越大才压得住；夜里太亮先加大`nightExposureEV`(每+1暗一档)。
- **SkyLight**：Movable+`SetRealTimeCaptureEnabled(true)`，跟着SkyAtmosphere变暗，不手动改强度。
- `GetCurrentExposureEV()`/`GetReferenceDayEV()`(15)：识别名牌这类固定亮度的世界UI、红绿灯灯罩发光按它换算亮度(`ForeverIdentifyComponent`、`UForeverTrafficLightFrameworkComponent`)。室内夜里实际曝光在Min~Max之间浮动，名牌会偏暗一些。
- `PostProcessVolume`：对找到/生成的体积总是设`bUnbound`、`Priority=100`、三个曝光`bOverride_*`；Lumen刷新速度不覆盖(两个`bOverride_`显式关掉)，跟画质档位走。2026-12-19以前写死成3(引擎默认1)，画质设置见`Settings/ForeverGameUserSettings.md`"画质"。
  override不开则赋值无效。夜里仍太亮时先查关卡里是否手放了别的后处理体积或相机后处理覆盖。

## 夜空(月亮、月相、星空，2026-12-17)

- **位置**(`UpdateSky`开头算好，几个`Update*`共用)：
  - 月相`moonPhase`(0新月、0.5满月)：从2000-01-06 18:14的新月起按朔望月29.53天循环，日期用`FDateTime`换成天数。
  - 月亮：黄经比太阳超前`月相×一圈`，加上轨道倾角5.14°带来的黄纬，换算出赤纬；时角比太阳落后`月相×一圈`。所以满月半夜在正中，
    冬天的满月挂得高、夏天的低；新月时一般不正好挡住太阳。月亮约在`6点+月相×24小时`升起、`18点+月相×24小时`落下(纬度和季节会让它偏一些)。
  - 星空：天球坐标系的三个轴(`starAxisX/Y/Z`，Z=北天极：正北方、仰角=纬度；X=赤经0点，时角=地方恒星时=太阳时角+太阳赤经)传给材质，
    星图绕北天极转，每天一圈、每年多一圈。
- **月光=sunLight那盏灯**：太阳落到地平线下约6度以后转向月亮，强度`moonLux×sqrt(月相亮面比例)×月亮高度正弦×nightWeight×天气光照系数`，颜色`moonLightColor`。
  `moonLux`默认9 lux(2026-12-18 用户说偏亮，从12降下来)，比真实月光亮得多：夜里有2 lux环境光和曝光下限`nightExposureEV`，真实的0.3 lux叠上去完全看不出来(2026-12-17用户反馈"完全没感受到月光")；
  亮面比例开平方是为了娥眉月、上下弦月也有明显月光。新游戏开局2308-01-01是亮面约38%的娥眉月，傍晚在西边、半夜前落下。
  `nightWeight`在太阳高度正弦-0.1~-0.2(约地平线下6~11度)里从0渐到1；太阳在地平线下0~6度里强度渐到0，切换那一刻两边强度都是0，阴影方向不跳；日出前反过来。
  不另加投影方向光，阴影开销不翻倍；大气、体积云、SkyLight都跟着这盏灯，月夜的天空和云是暗蓝色。新月那几天没有月光，只剩环境光。
  `currentSunLux`夜里是月光照度(大气多次散射按它)。水下后处理不走这个数：太阳/月光和天光它在材质里直接读引擎的值，只有环境光那盏灯读不到，由`GetAmbientIlluminance()`(颜色×照度)经`MPC_Water.WaterLight`给，见`ForeverWaterFrameworkComponent.md`。
- **天穹**：`/Game/Asset/Sky/Mesh/SM_SkyDome`(引擎`/Engine/EngineSky/SM_SkySphere`的复制品：引擎内容运行时按路径加载不会被打包，2026-12-17打包版因此没有星空)放大到半径50km放在原点(包住整张地图和云层)，材质`/Game/Asset/Sky/Material/M_NightSky`的动态实例，
  不投影、不碰撞、不进Lumen场景/光线追踪。资产缺失只警告一次，天空照旧由SkyAtmosphere直接画(没有星星月亮)。
  - 材质是"作为天空"(Is Sky)的不受光材质：天穹挡住了原来大气直接画天空的地方，所以材质里自己画大气(`SkyAtmosphereViewLuminance`)
    和0号大气光的圆盘(`SunDiskScale`，夜里0号光是月光，圆盘关掉)，再加星星和月亮(自定义节点)。生成工具见`Tools/Internal/NightSky`。
  - 星星：立方体星图(含银河)把视线投影到天球坐标(`StarAxisX/Y/Z`)取样，乘`starBrightness×夜晚系数`(日落时0、日落后一小时到满)，贴近地平线变暗。体积云画在天穹前面，阴雨天被云挡住。
  - 月亮：圆盘视直径`moonAngularDiameter`(默认1.5度，比真实大)，月面贴图给反照率，球面法线对太阳方向算明暗=月相；亮度`nightMoonBrightness`/
    `dayMoonBrightness`按白天系数插值(白天天空亮，要大得多才看得见)。
  - 高度雾本来就作用在天空像素上，换成天穹后效果一样。
- **2026-12-18 用户调过一次**：月亮圆盘`nightMoonBrightness` 20→12、`starBrightness` 8→4、`moonLux` 12→9(都说偏亮)。
- **要在PIE里调的**：`starBrightness`(和`nightExposureEV`配合)、`moonLux`、`moonAngularDiameter`、`nightMoonBrightness`/`dayMoonBrightness`，都在`Sky|Night`分类。

## 光的方向分步(阴影缓存，2026-12-19)

方向光一转，虚拟阴影贴图的缓存整张作废、这一帧全部重画。所以`UpdateSunLight`不每帧改朝向，而是经`ApplyLightDirection`
(**只在阴影画质"高"及以下**：读画质组`sg.ShadowQuality`，≤`kMaxSteppedShadowQuality`(2)才分步；史诗、电影每帧跟着转，用户定 2026-12-19。
默认画质是史诗，所以默认设置下不分步；切画质后下一帧就按新规则)：
和上次真正设到灯上的方向比，夹角超过步长才改。强度、颜色照常每帧改(不影响缓存)。

- 步长 = `shadowStepDegrees`(默认0.5度) × sin²(高度角)。高h的物体影子长h/tan(高度角)，方向转δ时影子末端最多挪h·δ/sin²(高度角)，
  所以这个步长保证影子末端每步挪动不超过物体高度的ε(0.5度时30米的楼每步26厘米)。越接近日出日落步长越小，贴着地平线(高度角≤0)时每帧更新。
- 太阳每真实秒在天上转约0.25°×流速。流速1时正午前后约每秒重画1~2次，流速10时约10~20次；日出日落前后约一小时仍是每帧。
- 日月切换时立刻对齐；跳时间、读档等大跳变自然超过步长，也是立刻对齐。月光用月亮自己的高度角。
- 天穹材质的`MoonDirection`、星空轴照常每帧连续写，月亮圆盘不跳；天空大气的太阳圆盘跟着灯的方向走，正午每步最多挪约0.4度。

## 天气缩放

`SetWeatherScales(lightScale, fogScale, sunVisibility, overcast)`由`UForeverWeatherFrameworkComponent`每帧写入(已平滑)，晴天是1/1/1/0，各云量取什么值见`ForeverWeatherFrameworkComponent.md`：

- `lightScale`乘太阳(月光)强度和补光`ambientLight`。天空、云、天光都是太阳照出来的(天光实时捕获天空)，所以它其实是"环境光多亮"。
- **云影**(2026-12-23)：太阳开了`bCastCloudShadows`，引擎按体积云算一张云影图，云把太阳挡住的地方地面的直射光按云的透光率变暗(`cloudShadowStrength`=1)。
  这样阴天直射光自己暗下去、影子变淡，而云和天空仍按太阳的强度被照亮。不这么做、只把太阳整体调暗的话，天空和环境光会跟着一起暗，屋里地上还留着边缘清晰的光斑。
  云影图调小了：256×256、每条光线8个采样、只盖相机周围15公里(引擎默认512×512、16个采样、150公里)。默认设置在本项目的云材质下每帧约3毫秒，现在约0.2毫秒，
  像素反而更细(约120米一个，默认约590米)。改这三个数在`BeginPlay`里创建太阳的地方。
- `sunVisibility`(透过云还剩多少直射光的估计)乘太阳的体积雾散射强度：雾不吃云影，不乘的话云影下的雾比地面还亮，远处一片白。
  `GetAmbientIlluminance()`返回值的A通道也是它，水面和雨雪粒子的高光用。
- `overcast`(0~1)：天光颜色从白色往`overcastSkyTint`(1, 0.94, 0.86)过渡。阴天的天光只有天空散射的蓝光，不校一点的话地面明显偏蓝；校得轻，再重空旷处的雪会发黄。
- `fogScale`乘雾浓度。

## 引擎坑

- **代码`SpawnActor`出来的灯光`Mobility`默认Static**(编辑器拖进关卡的才是Movable)。Static灯光运行时改旋转不会重新渲染，现象是"数值/日志全对但太阳纹丝不动"；
  未烘焙的运行时几何体上Static灯光也可能不生效。所以两盏方向光、SkyLight都显式`SetMobility(Movable)`。
- **两个方向光抢forward shading**：`ForwardShadingPriority`默认都是0会报`MultipleDirLightsConflictForForwardShading`，体积雾/半透明/水面会按亮度二选一。
  `sunLight`显式设成1(数值高的赢)，`ambientLight`保持0。
- `ADirectionalLight::GetLightComponent()`返回基类，要`Cast<UDirectionalLightComponent>`；`ASkyAtmosphere`有`GetComponent()`，`AExponentialHeightFog`没有，要`GetComponentByClass<UExponentialHeightFogComponent>()`。

## 依赖关系

- 依赖：`common/utility.h`(`Time`，只读不持有)。
- 被谁依赖：`AForeverFrameworkActor`(`skyFramework`，`Tick()`里`UpdateSky(*player->GetTime())`)；`UForeverWeatherFrameworkComponent`(`SetWeatherScales`)；`ForeverIdentifyComponent`、`UForeverTrafficLightFrameworkComponent`(曝光EV)。
