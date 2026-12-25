# phone.h / phone.cpp

## 职责

`Phone`：手机UI/多任务外壳，**不是`<Concept>Factory`家族成员、不可被Mod替换**，是项目自己的固定逻辑。三态设计：`Home`(桌面图标网格)/`InApp`(当前App全屏)/`TaskList`(最近任务缩略图切换器)。

## 关键设计

- **布局按画布宽高比例算**：画布分辨率随宿主(`UPhoneWidget`)显示尺寸变化，所以网格列宽/图标大小/底部工具栏高度都由`RecomputeLayout`按比例重算，不硬编码像素。
- **生命周期**：跟`Puzzle`不同，`Phone`需要跨"开手机->关手机->再开手机"保持状态(多任务/最近任务要留着)，所以只在第一次打开手机时创建一次，此后由宿主Widget只切换可见性，不`delete`/重建。`Init`首次创建时算布局并枚举已启用的App类型；`Resize`只重算布局、**不重置**`state`/`entries`/当前打开的App。
- **`AppEntry`直接持有`App*`实例**；任务列表缩略图用"离开InApp状态前存的原始BGRA快照"，**快照的宽高单独记录**，不复用`Phone`当前宽高——拍完快照后用户可能拖动窗口改变画布尺寸，`PutRawImage`必须按快照自己实际尺寸解读像素，否则读越界。
- **桌面图标**：先列`BuiltinApps`里的内置App，再列`AppFactory::GetRegisteredIds()`里`showOnDesktop`为true的mod App(mod自己声明要不要上桌面，桌面逻辑不认具体的mod App名字)。
- **输入分层**：`InApp`状态下只拦截`Phone`自己关心的几个键(ESC/Tab/Space/Backspace)，其余按键/鼠标事件原样重新入队，留给当前App的`Loop`消费。ESC语义是"退一级"：只有`Home`态的ESC会置`pendingClose`，`Loop`返回非0请求关闭整个手机UI。
- **打开过的App一直在跑**(2026-11-27)：`Loop`里前台App用真画布，任务列表里其它打开过的App用一块不绘制的`hiddenCanvas`(`Canvas::SetDrawEnabled(false)`，尺寸跟着`Resize`)照样调`Loop`(`TickBackgroundApps`)，没有输入；手机关着时宿主调`LoopHidden(ms, request)`，所有打开过的App都这样跑。开局没有打开过的App(手机还没创建)，在任务列表里关掉的App先调`App::Exit`收尾(只对Init过的)，再被删除、不再运行。Music app靠这个在后台/关着手机时自动切歌。
- 主屏日期/时间通过`request`查"game time"，见`Core/common/implement.cpp`。
- **请求来源**(2026-12-17)：`Loop`/`LoopHidden`收Core的`RequestImplement*`(UE传的就是它；ModHost/ModWeb的`StubRequest`继承`shim/common/implement.h`里
  只有请求来源的最小`RequestImplement`)，进入时用`RequestSourceScope`标成`kRequestSourcePhone`，
  app在这期间发的请求Core都知道是手机发的，比如放歌=手机声音(`music.md`"声音类别")。app不用做任何事。

## 依赖关系

- 依赖：`player/app.h`、`player/canvas.h`、`common/handle.h`。
- 被谁依赖：`Source/Forever/UI/PhoneWidget`持有并每帧调用。

## 内置App与短信角标(2026-11-28)
- 桌面图标先列Core内置App(`BuiltinApps`，目前是短信和导航)，再列工厂里启用的mod App；内置App的实例用`App(AppMod*)`构造，见`app.md`。
- `RenderHome`对短信图标调Get `sms unread`，有未读就在图标右上角画红色角标和数字(超过99显示99+)。这是Phone对自家内置App的特殊处理，mod App没有角标。
