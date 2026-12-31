# MapWidget.h / MapWidget.cpp

## 职责

`UMapWidget`：游戏内**地图**。M键打开、Esc/M关闭，支持滚轮缩放、拖拽平移，显示玩家位置朝向标记；鼠标悬停高亮建筑，点击建筑导航过去并画出路线，清除按钮取消导航(2026-12-13)。

## 关键设计

- **按屏幕分辨率重画**(2026-12-13，以前是一次画进一张2048贴图再拉伸，道路全是洞)：用`Dependence/player/canvas.h`的`Canvas`，画布尺寸=控件像素尺寸(本地尺寸×DPI)，按当前缩放/平移把整个画面画一遍，上传成transient贴图贴到`DisplayImage`(C++每帧把它铺满整个控件；贴图经`baseMapMaterial`原样显示，UVScale=1、UVOffset=0，没配材质就直接`SetBrushFromTexture`；贴图用最近邻采样)。
  - **贴图上传**(2026-12-14)：每次重画后用`UpdateTextureRegions`按行距(宽×4字节)把画布整块传给transient贴图(数据拷一份交给渲染线程，回调里释放)；贴图只在尺寸变了时重建(`CreateTransient`+`UpdateResource`)。不能改`PlatformData`的`BulkData`再`UpdateResource`：实测那条路径上传后GPU里的像素按小块打乱(每8列里第2-3列和第4-5列、每4行里第1、2行对调)，大片同色看不出，沙滩/海的台阶边上露出1~2像素的细条，只在边正好落在那些列/行上的缩放下出现(读回GPU贴图和画布逐像素比对确认的)。
  - **加载阶段预热**(`WarmUp`，2026-12-14)：原来第一次按M时要先缓存全图地形颜色、建材质，打开那一帧控件还没排过版(没有几何尺寸)画不了，`DisplayImage`没有贴图，黑屏到下一帧重画完。现在生成阶段"预热地图"(`AForeverFrameworkActor`，在"预热市民"之后)调`WarmUp`：`EnsureResources`(缓存地形+建材质)，再按游戏视口像素尺寸/DPI缩放(假定地图控件铺满屏幕)把当前缩放下的整张图画一遍、建好贴图，日志打一行耗时。打开时贴图里已经是地图，照常按实际尺寸重画。没有游戏视口(`-nullrhi`)时只缓存地形。`RedrawMap`因此改成接收控件本地尺寸(`WorldToLocalIn`)，不再读`GetCachedGeometry`。
  - **只在变了的时候重画**(`FRedrawKey`)：画布尺寸、缩放、平移、悬停的建筑、导航目标地址、导航线版本(`UForeverTrafficFrameworkComponent::GetGuideRevision`)任何一项变了，`NativeTick`才重画。拖拽时最多每帧重画一次。
  - **坐标**：沿用原来的模型——地图按宽高比"cover"放大成一块居中的虚拟矩形(`ComputeCoverSize`)，`screenUV=(textureUV-0.5-uvOffset)*zoom+0.5`。`WorldToLocal`/`LocalToWorld`是地图单位和控件本地坐标的互换(线性)，画图、玩家标记、点选都用它；画的时候折算成`px=ox+x*scale`(两轴同一个scale)。
  - **画什么**(按顺序)：
    1. 地形：每个像素取所在格子的颜色(`CacheTerrain`缓存每格颜色，加载阶段预热时就缓存好)，整屏一次`PutRawImage`。和地图编辑器一样是块状的。地图外是深灰底。
    2. 大路(`Map::GetRoads()`)：每条一次`PutPolyline`(宽=`Road::GetTotalWidth()`×缩放，至少1.5像素)，直线2个点、曲线约每3像素一个点(`GetPoint`按弧长参数)，两端补`FillCircleAA`圆头，贴边路被切成的很多小段首尾相接时没有缝。颜色固定灰色(同编辑器ground色)。然后用`RoadJunction`各方向的路缘角点(已按方向角排序)拼成多边形填满路口。
    3. 园区(填充+1像素深色描边)，园区内部道路(`Zone::GetInternalRoads()`)和地块小路(`Map::GetPathRoads()`)，再画建筑。
    4. 铺轨线路(火车，`ShouldInstantiate()`)的轨道段全画(两个方向的铁轨都画；2026-12-21前只画`mesh`非空的段，双线段的网格只铺在右轨上，左轨漏画、地图上到处断开)，宽0.25单位(至少1.5像素)；公共交通叠加层(`DrawTransitOverlay`)：不铺轨的线路按运行线路画细线(每条线路一个哈希色)，站点画白边圆(挂建筑的站大圈、贴路站小圈，颜色按站点类别哈希)。
    5. 导航目标高亮：目标是房间时高亮它所在的建筑，建筑就是它自己，园区高亮园区(黄色半透明+粗描边)；绿化区没有矩形，只画路线。
    6. 导航路线：交通组件的导航线(`GetGuidePath`，UE单位/1000)，深色描边+黄色粗线，终点一个圆点。
    7. 鼠标悬停的建筑：白色半透明高亮。
  - 画的时候按屏幕范围剔除看不见的路、建筑和站点。
- **点选和悬停**：
  - 左键按下后移动超过`kClickSlop`(5)像素才算拖拽平移，否则抬起时算点击。
  - 拖拽按下时显式 `CaptureMouse`，松开释放；`NativeOnMouseCaptureLost`/`NativeOnFocusLost`/`CloseMap` 会清掉按下和拖拽状态，`NativeOnMouseMove` 若发现左键已经不在按下状态也按取消处理(2026-12-27修：拖出窗口松手后回来不会继续平移)。
  - `FindBuildingAt`：点转到每栋建筑自己的坐标系(绕中心转回`-GetRotation()`)，落在半尺寸以内就是在它的矩形里(和画出来的矩形一致)，重叠取面积小的。
  - 悬停：不拖拽时`NativeOnMouseMove`更新`hoveredBuilding`，变了就重画高亮。
  - 点中建筑：`Player::SetNavigationTarget(建筑地址)`+`SyncNavigationTarget()`，原来的导航被替换(就是取消再重新规划)，规划是同步的，地图暂停着路线也能马上画出来。
  - `ClearTargetButton`(可选)：`ClearNavigationTarget()`+`SyncNavigationTarget()`，取消导航。导航目标的规则见`Framework/ForeverTrafficFrameworkComponent.md`"玩家导航线"。
  - `HomeButton`/`WorkplaceButton`(可选，2026-12-15)：导航到操控市民的家/工位所在房间，和点建筑一样替换当前导航。地址经请求`citizen home`/`citizen workplace`(不给name=操控的市民，和手机导航app"收藏"标签同一个请求)；打开地图时没有家/工位的那个按钮`SetIsEnabled(false)`。
- 打开时是UI Only输入模式，Enhanced Input收不到键，所以`NativeOnKeyDown`先转给 `UForeverUISubsystem::HandleKeyDown`；地图绑 `ToggleMap`(默认M，开/关都行)和统一的 `ClosePanel`(默认Esc，只关不开)，实际键位取玩家设置。
- `CloseButton`是给鼠标用户的备用关闭按钮。

## 蓝图(`WBP_Map`)

- `DisplayImage`(Image，必须)：C++每帧把它铺满整个Canvas Panel，蓝图里怎么摆都行。
- `PlayerMarker`(Image，必须)、`CloseButton`(Button，必须)：同以前。玩家标记的贴图是`/Game/Blueprint/UI/Map/T_PlayerArrow`(橙色箭头+白描边+阴影，朝+X，`Tools/Internal/MapArrow`生成)，代码里固定成48像素(`kPlayerMarkerSize`)。
- `ClearTargetButton`(Button，可选，2026-12-13新加)：清除导航目标。
- `HomeButton`、`WorkplaceButton`(Button，可选，2026-12-15新加)：回家、去公司。
- Class Defaults的`baseMapMaterial`照旧(只用来原样显示画面)。

## 依赖关系

- 依赖：`Dependence/player/canvas.h`(抗锯齿图元)、Core `Map`/`Zone`/`Building`/`RoadJunction`/`Traffic`/`Player`(导航目标)、`UForeverTrafficFrameworkComponent`(导航线、`SyncNavigationTarget`)、`UMaterialInstanceDynamic`、`UForeverTimeDilationSubsystem`。
- 被谁依赖：`Player/ForeverPlayerController`(`ToggleMap`)、`UForeverUISubsystem`(关闭键)。

## 时间
打开地图时向`UForeverTimeDilationSubsystem`登记暂停(`Map`)，关闭时撤销，见`Framework/ForeverTimeDilationSubsystem.md`。

## 站名(2026-12-21)

地图画面是逐像素画进贴图的，没有文字。起了名字的站点(`Station::GetCustomName()` 非空，来自编辑器)的名字在 `NativePaint` 里用 Slate 文字叠在圆圈右边(白字黑描边)。挂在建筑上的站(火车站/机场)放大到每格 >=2 个控件像素就画；贴路站(公交站)数量多，要每格 >=6 像素才画。位置取法和 `DrawTransitOverlay` 画圆圈一致。没起名的站不画。线路显示名(`Route::RouteLine::display`)目前还没有界面显示。
