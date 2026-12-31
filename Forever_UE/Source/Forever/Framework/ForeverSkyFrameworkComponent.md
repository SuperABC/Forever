# ForeverSkyFrameworkComponent.h / .cpp

## 职责

昼夜循环：按`Player::GetTime()`驱动场景里的太阳/月光(同一盏`DirectionalLight`)、不投影的环境补光(第二盏`DirectionalLight`)、`SkyAtmosphere`、`SkyLight`、`ExponentialHeightFog`、`PostProcessVolume`，以及画星空和月亮的天穹。组件在`ForeverFrameworkComponent.md`的域组件表里，但没有自己的Tick：`AForeverFrameworkActor::Tick()`每帧调`UpdateSky(const Time&, float latitude)`。

## 关键设计

- **程序化生成、幂等**：`EnsureSkyGenerated()`每次`UpdateSky`开头调用；太阳、大气、SkyLight、雾、后处理体积先在关卡里找现成的，找不到才`SpawnActor`。环境补光总是另外Spawn；天穹只尝试生成一次。代码Spawn的灯默认`Static`，所以太阳/环境光/SkyLight都在生成时显式设`Movable`(否则运行时改旋转/捕获不刷新)；`UpdateSky`每帧重算全部参数，不做插值，视觉平滑来自连续变化的游戏时钟。
- **没有UCurveFloat**：日月星的位置只由游戏Date/Time和纬度算，全部是三角函数/关键帧；不存档。游戏时间就是太阳时，不做时差修正；时角=(钟点−12)×15°，黄经/赤纬/日出日落由`Core/common/daylight`统一给出(路灯、室内灯用同一份)。世界方向东+X、北−Y、上+Z，`CelestialToWorld`把赤纬/时角换到这个坐标系。
- **太阳**：太阳方向`sunDirection`按`Daylight::Compute`的赤纬和时角算；灯是日/月共用的一盏。白天强度=SmoothStep(太阳高度正弦在−0.1→0范围)×`kSunMaxIntensity`(100000lux)×`weatherLightScale`；高度接近地平线以下6°内渐到0。颜色按高度正弦插值(贴地橙红→0.35以上接近白)。`SkyAtmosphere`的MultiScatteringFactor=`Clamp(currentSunLux/50000, 0.1, 1)`。体积雾散射强度乘`weatherSunVisibility`。
- **白天系数和环境光系数**：`currentDayFactor`/`currentAmbientFactor`直接由太阳高度角的S曲线算(太阳时角每小时15°，`twilightHours`转成角度窗)，环境光强度仍是日出前`ambientNightSideMinutes`(10分钟)/日出后`ambientDaySideMinutes`(30分钟)的非对称窗口；不再对极昼/极夜做1/0特判，高纬进出极昼极夜时连续变化(2026-12-29修)。环境补光是不投影的`DirectionalLight`，光会穿过封闭房间；SkyLight/大气按可见天空贡献，在封闭地下室为0，所以需要这盏补光。其强度=`Lerp(nightAmbientLux=2, dayAmbientLux=300, currentAmbientFactor)×weatherLightScale`；颜色按`currentDayFactor`在夜/日色间插值，并在地平线附近混进`twilightAmbientColor`。它`SetAtmosphereSunLight(false)`，不参与“谁是大气/云的太阳”；`sunLight`的`ForwardShadingPriority`设1而它保持0，避免两个方向光抢前向着色。
- **曝光和后处理**(EV100，越大越暗)：`AutoExposureMinBrightness=Lerp(nightExposureEV=3, dayExposureMinEV=-10, currentDayFactor)`；`AutoExposureMaxBrightness`恒为`dayExposureMaxEV=20`(夜里不压低上限，室内开灯仍能自动压暗)；`LocalExposureShadowContrastScale=Lerp(1.0,0.8,currentDayFactor)`。`currentExposureEV=Lerp(3,15,currentDayFactor)`、`GetReferenceDayEV()`返回`referenceDayEV=15`，供名牌、红绿灯等固定亮度世界UI按曝光换算。后处理体积总设`bUnbound`、`Priority=100`，对上述三项显式打开override；`bOverride_LumenSceneLightingUpdateSpeed`/`bOverride_LumenFinalGatherLightingUpdateSpeed`显式关掉，Lumen刷新速度跟画质档位走。
- **SkyLight**：`Movable`+`SetRealTimeCaptureEnabled(true)`，强度不手改，随SkyAtmosphere；天气的阴天程度高时把它的光色从白色往`overcastSkyTint`(1,0.94,0.86)偏，校正实时捕获的天空在直射被云挡后仍偏蓝的问题。
- **雾**：密度=`Lerp(0.08,0.05,currentDayFactor)×0.5×weatherFogScale`(夜更浓)；普通雾和体积雾起始距离都设`kFogStartDistance=10000`cm(100m)。生成时把`bEnableVolumetricFog=true`(默认只有便宜的非体积雾)。

## 夜空(月亮和星空)

- **位置**：`UpdateSky`开头先算`moonPhase`(0新月、0.5满月)：从`2000-01-06 18:14`的新月起按朔望月29.530589天循环，用`FDateTime`天数算。月亮黄经=太阳黄经+月相×2π，黄纬=5.14°×sin(月黄经)，再换算赤纬；时角=太阳时角−月相×2π。所以满月半夜在正中，新月基本不挡太阳。`starAxisX/Y/Z`是传给天穹材质的星空坐标轴，Z=北天极、随纬度和地方恒星时变化。
- **月光用同一盏`sunLight`**：太阳高度正弦≤−`kTwilightSinAlt`(.1，约−6°)后`bMoonLight=true`，方向转到月亮；强度=`moonLux(默认9)×sqrt(月相亮面比例)×max(0,月亮高度正弦)×nightWeight×weatherLightScale`，颜色`moonLightColor`。`nightWeight`在太阳高度正弦−0.1→−0.2之间S曲线渐入，切换那一刻日/月两边强度都为0，不跳阴影方向。`currentSunLux`此时是月光照度(大气散射也按它)；不另加投影方向光。
- **天穹**：`/Game/Asset/Core/Sky/Mesh/SM_SkyDome`(引擎`SM_SkySphere`的复制品，放在`/Game`下才保证打包)放大到半径`kSkyDomeRadius=5000000`cm(50km)，放在原点，动态材质`/Game/Asset/Core/Sky/Material/M_NightSky`。它不投影、不碰撞、不进距离场/Lumen场景/光线追踪、不接收贴花、不影响导航。资产缺失只警告一次，天空由SkyAtmosphere直接画(没有星星月亮)。该材质“作为天空”、不受光，自己画大气(`SkyAtmosphereViewLuminance`)、太阳圆盘、星星和月亮；月亮圆盘视直径`moonAngularDiameter`(默认1.5°)，亮度`Lerp(nightMoonBrightness=12, dayMoonBrightness=3000, dayFactor)`，月相由月面法线与太阳方向算；`SunDiskScale`在`bMoonLight`时置0，避免把月光当太阳圆盘。星星亮度`starBrightness`(默认4)乘夜晚系数。生成工具见`Tools/Internal/NightSky`。
- 月亮/星星的数值都在`Sky|Night`分类的`EditAnywhere`属性里，可PIE调整；`moonLux`故意比真实月光亮(夜里有2lux环境光和曝光的限制，0.3lux叠上去看不出来)。

## 阴影方向分步

虚拟阴影贴图的缓存会因方向光转方向而整张作废，所以`UpdateSunLight`不直接改朝向，而是经`ApplyLightDirection(direction, moon)`：

- 只有阴影画质`sg.ShadowQuality <= kMaxSteppedShadowQuality`(2=高)时才分步；史诗/电影每帧跟着转。画质组下一帧读取，不缓存。
- 分步时用`step = radians(max(0,shadowStepDegrees)) × sin²(高度角)`，和上次真正设到灯上的方向比，夹角(`atan2(|a×b|,a·b)`)超过step才改。`shadowStepDegrees`默认0.5°；太阳/月亮切换(`moon`变了)、还没有设过方向、或大跳变(跳时间/读档)自然超过step时立刻对齐。强度、颜色不受此限制，每帧照写。
- 天穹的`MoonDirection`、星空轴等每帧连续写，月亮圆盘不跳；大气太阳圆盘跟的是灯方向，会按步走。

## 天气缩放和云影

`SetWeatherScales(lightScale, fogScale, sunVisibility, overcast)`由`UForeverWeatherFrameworkComponent`每帧写入(它已平滑，晴天1/1/1/0；源数据及取法见其.md)：

- `lightScale`乘太阳/月光强度和环境补光强度；天空/云/SkyLight也因太阳被乘而变暗。
- 太阳开`bCastCloudShadows=true`，`CloudShadowStrength=cloudShadowStrength`(默认1)，`CloudShadowOnSurfaceStrength=1`。引擎按体积云算云影，遮住的地方地面直射光按云的透光率变暗，影子和云下面的天空不再靠整体调暗太阳来表现。`cloudShadowStrength`在`EnsureSkyGenerated`创建太阳时写入；要改云影图参数在`EnsureSkyGenerated`里创太阳的代码。当前把`CloudShadowMapResolutionScale=0.5`(引擎基础512→256)、`CloudShadowRaySampleCountScale=0.5`(基础16→8)、`CloudShadowExtent=15`(km，半径；引擎默认150) —— 比引擎默认更小、更细。引擎在`VolumetricCloudRendering.cpp`里按`min(512×scale, MaxResolution)`算分辨率；采样数也受画质cvar上限。
- `sunVisibility`(太阳没被云挡住的比例)乘太阳的体积雾散射强度，否则云影下地面暗了雾还亮；`GetAmbientIlluminance()`返回的环境光颜色×照度的A通道也是它。`overcast`只用于把SkyLight颜色往`overcastSkyTint`偏；`fogScale`乘雾密度。
- 水体散射用的环境光由`GetAmbientIlluminance()`取(太阳/月光和天光材质自己读引擎值，这盏补光读不到)，见`ForeverWaterFrameworkComponent.md`。

## 引擎坑

- 代码`SpawnActor`出的灯默认`Static`(编辑器拖进关卡的才是`Movable`)；运行时改旋转对Static不重新渲染，所以两盏方向光和SkyLight都显式设`Movable`。
- 两个方向光的`ForwardShadingPriority`默认都0会报`MultipleDirLightsConflictForForwardShading`，所以太阳设1、环境光0。
- `ADirectionalLight::GetLightComponent()`返回基类，转`UDirectionalLightComponent`；`ASkyAtmosphere::GetComponent()`可直接取，`AExponentialHeightFog`要用`GetComponentByClass<UExponentialHeightFogComponent>()`。

## 依赖关系

- 依赖：`common/daylight.h`(太阳黄经/赤纬/日出日落)、`common/utility.h`(`Time`，只读不持有)、UE的`DirectionalLight`/`SkyAtmosphere`/`SkyLight`/`ExponentialHeightFog`/`PostProcessVolume`/`StaticMeshActor`和`Kismet/GameplayStatics`、`HAL/IConsoleManager`(`sg.ShadowQuality`)。
- 被谁依赖：`AForeverFrameworkActor`(构造并每帧调`UpdateSky`，`GetSkyFramework`)、`UForeverWeatherFrameworkComponent`(`SetWeatherScales`)、`UForeverWaterFrameworkComponent`(`GetAmbientIlluminance`/`GetPostProcessVolume`)、`UForeverIdentifyComponent`与`UForeverTrafficLightFrameworkComponent`(`GetCurrentExposureEV`/`GetReferenceDayEV`)。
