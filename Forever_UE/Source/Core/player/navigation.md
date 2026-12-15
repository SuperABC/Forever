# navigation.h / navigation.cpp

## 职责

`NavigationApp`(2026-12-13)：手机内置的导航app，id `app_navigation`，显示名"导航"。只用来选导航目标，不画地图(地图在 M 键的 `UMapWidget`)。和短信一样是 Core 自带的 app，不属于任何 mod，在 `BuiltinApps`(`app.md`"Core内置App")里登记，桌面上排第二个(短信之后)。

## 界面

- **标题栏**：左边是当前导航目标("导航中：<地址>"，没有导航时显示"导航"；导航失败时显示红色提示)，右边是"取消导航"按钮(有导航时才有)。
- **左侧标签栏**：收藏、园区、建筑、房间四个竖排标签，选中的有黄色竖条。打开app默认在收藏。
- **收藏标签**(2026-12-15)：没有类型行，两行"家""公司"，每行下面一行小字是地址(操控市民的家、工位所在房间)；点一下导航过去。没有家/工作时写"没有家"/"没有工作"，灰色、点不动。当前导航目标那一行高亮。
- **类型行**(园区/建筑/房间标签)：右侧上方，显示当前类型(mod id)和下拉三角。点一下展开下拉列表(地图上现有的这类对象的全部类型)，点一行换类型，点别处收起(不穿透到下面)。
- **实例列表**：这个类型的全部实例(显示地址，排序)，可以拖拽、滚轮滚动，有滚动条；当前导航目标那一行高亮。点一行就开始导航到那里。

只用鼠标就能完成全部操作(网页版的要求)，键盘不处理。系统返回键在下拉框开着时收起下拉框。

## 和游戏的交互(全部经请求，见`common/implement.md`)

- `Get citizen home` / `Get citizen workplace`(不给name，取操控的市民)：打开app、回到前台、切到收藏标签时取，失败(没有家/工位/没有操控的市民)这一行就空着。
- `Get <zone|building|room> types`：切换标签、回到前台(`Refresh`)时取，保留之前选的类型(还在的话)，否则选第一个。
- `Get <zone|building|room> list {type}`：换类型时取，结果按地址排序(请求不保证顺序)。
- `Get navigation target`：前台每帧取一次，显示当前目标(别处改了目标，比如M地图点了建筑、到达了目的地，这里跟着变)。
- `Post navigation start {address}` / `Post navigation stop`：点实例/点取消导航。导航目标的规则见`player.md`"导航目标"。

后台运行(不画)时什么都不做，回前台时`Refresh`重新取类型和实例(地图可能变了)。界面状态不存档(手机和app的画面状态都不存，见`common/save.md`)；导航目标本身在Core里随存档。

## 写法

照搬短信app(`sms.cpp`)：布局按画布比例每帧算(画布尺寸随屏幕变)，底部系统栏不画也不接收点击；列表的拖拽/滚轮/滚动条/点击判断(抬起时、没拖动过才算点击)；先画列表再画类型行和标题栏，把滚出去的行盖住；下拉列表最后画。文字截断用`SmsApp::Ellipsize`。

## 测试

- `UnitTest`：`KindWord`(种类下标=标签下标-1)的映射，CoreTest save套件`CheckNavigation`调。
- ModHost：`Tools/ModHost/tests/navigation.txt`(收藏标签点公司导航、切标签、展开下拉选类型、点实例开始导航、拖动、取消导航、回到收藏)，ModHost的`StubRequest`有这些请求的假实现(每个种类两个类型、每个类型12个实例，固定的假家和工位)。

## 依赖关系

- 依赖：`Dependence/player/app_mod.h`、`canvas.h`、`common/json.h`、`player/sms.h`(`Ellipsize`)。只依赖Dependence和sms(ModHost/ModWeb也编这个文件)。
- 被谁依赖：`BuiltinApps`(`app.cpp`)。
