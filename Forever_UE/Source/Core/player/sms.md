# sms.h / sms.cpp

## 职责
全城短信库`SmsStore`：脚本用`send_sms`以某个人的名义发短信，玩家在手机短信app(`sms.md`)里看和回复，回复以`receive_sms`事件送回发短信的脚本。由`Player`持有(`Player::GetSms()`)，随`world.player`段存档。

## 数据
`SmsMessage`：

| 字段 | 含义 |
|---|---|
| `id` | 全局唯一编号，从1递增，删掉的不复用 |
| `from`/`to` | 发件人/收件人姓名。发件人也可以不是市民(比如`"10086"`) |
| `content` | 正文 |
| `label` | 脚本自己的分类标签，Core不解读，原样出现在`receive_sms`里 |
| `options` | 可回复的选项文字(已求值)，空=不能回复 |
| `reply` | 收件人选了第几个选项，-1=还没回 |
| `replyTo` | 这条是对哪条的回复，-1=不是回复 |
| `read` | 收件人是否已读 |
| `time` | 发送时的游戏时钟 |
| `senderScript` | 执行`send_sms`的脚本的稳定键(`story.main`/`org:57`/`scheduler:1532`…，见`ForeverStoryFrameworkComponent`的`FindScriptKey`)；手机里回复产生的短信为空 |

- **只有一份列表**，不是每个市民一份。"某个市民的收件箱"是查询时按`from`/`to`筛出来、按对方分组得到的，所以切换操控市民后手机看到的就是那个人的短信。NPC之间的短信也记，以后切到那个NPC能看到。
- 姓名全局唯一，所以按名字存不按指针存，跨存档稳定。
- 脚本键能跨存档用，是因为组织/岗位/市民列表在Core里只追加不删除(倒闭只打标记原地重启、死亡/离城只打标记)。
- 总数上限`kMaxMessages`=2000，超出删最旧的**可删**消息；带选项且还没回复的短信是玩家可操作状态，不淘汰(如果全是待回复短信会暂时超过2000，等回复后再按普通消息回收，2026-12-29修)。回复动作会让原短信变成可淘汰，并追加一条回复。

## 操作
- `Send(...)`：追加一条，入一条待投递，变更计数+1。
- `Reply(id, option, replier, now)`：原短信的收件人必须是`replier`、带选项、没回复过、下标有效，否则返回失败原因且不改状态。成功时把原短信的`reply`记下(并标已读)，追加一条回复(`replier`→原发件人，内容=选项文字，`replyTo`/`label`沿用原短信)，投递时额外带上原短信的`senderScript`。
- 查询：`Threads(owner)`(按对方分组，最新在前，带最后一条/未读数/是否待回复)、`Conversation(owner, other)`、`MarkRead(owner, other)`、`Unread(owner)`、`Find(id)`。
- `ChangeCount()`：**变更计数**，内存里的整数，新短信/回复/标已读都加1。短信app每帧只比较它，变了才重新取数据。和存档版本无关，不存档。
- `ConsumeDeliveries()`：取走待投递队列(`SmsDelivery{id, extraScript}`)，UE层每帧消费。不存档：每帧都清空，存档不会发生在一帧中间。

## 投递(UE层，`UForeverStoryFrameworkComponent::DeliverSms`)
`AForeverFrameworkActor::Tick`和跳时间每一步都排空队列，一帧最多8轮(收到短信的脚本又发短信，剩下的留到下一帧)：
- 收件人是玩家当前操控的市民：不发事件，屏幕左上角提示"收到 X 的短信"，手机桌面短信图标有角标。
- 否则发`receive_sms`给收件人自己的Scheduler和Job脚本；投递带`extraScript`(玩家的回复)时也发给那个脚本，重复的去掉。
- 收件人不是市民：只发给`extraScript`。收件人已死亡/离城：他本人的Scheduler/Job脚本一律不发(短信照样存)，其余`extraScript`照常。
- 脚本键找不到(资产已销毁等)就丢弃这次投递。

## 为什么不额外实时保存
游戏只有手动存档，钱、物品、剧情变量都只在存档时写盘。短信单独实时落盘的话，读旧档会出现"短信还在、世界回到过去"的矛盾，所以和世界状态一起存一起读。app只是显示，app被关掉、读档后手机重建都不影响短信。

## 存档
`world.player`段末尾：`I64 nextId`、`U32 条数`、每条`I64 id, Str from/to/content/label, U32+Str options, I32 reply, I64 replyTo, U8 read, Time, Str senderScript`。更早的存档没有这段(读到段尾就是空库)。不升版本。

## 依赖关系

- `SmsStore`依赖：`common/utility.h`(`Time`)。
- `SmsStore`被谁依赖：`Player`(持有、存档)、`player.cpp`(`sms *`请求)、UE的`UForeverStoryFrameworkComponent`(`ApplySendSms`/`DeliverSms`)。
- `SmsApp`依赖：`player/app_mod.h`、`player/canvas.h`、`common/json.h`。不依赖Core的任何域类，所以ModHost/ModWeb也能编(没有sms post时显示空列表)。
- `SmsApp`被谁依赖：`app.cpp`、`phone.cpp`(角标认它的id)。

## 短信app(SmsApp)

短信app(`SmsApp`，id `app_sms`，桌面名"信息")：**Core内置**，不经过AppFactory、不受`config.json`的`app_mods`控制，任何配置下手机桌面第一个就是它(见`app.h`、`app.md`)。只负责显示：短信存在Core的`SmsStore`(`sms.md`)，app经post读写，自己只留界面状态(哪一页、和谁的会话、滚动位置)。

### 用到的请求(`Core/player/player.cpp`，owner都是`Player::GetControlledName()`)
- `sms changes`：变更计数 + 当前owner。每帧调一次，变了(或owner变了)才重新取下面的数据。另外每帧也查`game time`的日期：短信变更计数不变但跨天了，也会重取列表/会话，让"今天"的时间格式跟着换日(2026-12-29修)。
- `sms threads`：会话列表(对方、最后一条、未读数、是否待回复)。
- `sms messages {with}`：和某人的全部短信。
- `sms read {with}`：标已读——只在会话页**前台真的在画**时调，后台跑逻辑不算看过。
- `sms reply {id, option}`：回复。
- `sms unread`：桌面角标用(Phone调，不是app)。

### 界面
- **会话列表页**：标题"信息"、右上角是"我"(当前操控的市民)。每行：圆形头像(姓名首字+按名字算的底色)、姓名、时间(今天显示时:分，否则月-日)、第二行`[待回复]`标记+最后一条预览(我发的前面加"我：")、右侧蓝色未读数。点一行/回车打开会话，上下键移动。没有操控的市民/没有短信/读不到都有提示。
- **会话页**：顶部返回箭头+对方姓名(点左上角或Backspace回列表)。气泡：对方的在左、灰色，我的在右、绿色；按宽度折行(UTF-8字符边界)；相邻两条间隔超过1小时插一行时间。打开时贴底，停在底部时新消息进来继续贴底。
- **底栏**：对方最后一条带选项且还没回时是选项栏，回复后选项栏消失、我的气泡出现；其余时候是灰色提示"暂不支持发送消息"(玩家暂时不能主动发短信)。
- **选项栏**(2026-11-28 改成上下堆叠)：每个选项占一行、整宽按钮，文字左对齐、按宽度折行(和气泡同一个`Wrap`)，单行是胶囊形，多行按钮按行数变高(圆角封顶在单行按钮的一半)。`LayoutOptions`和消息一起按`layoutWidth`缓存每个选项的行/顶部/高度。选项栏高度=内容高度，**封顶在可用区的一半**，超出就在栏里滚：滚轮(鼠标在栏上)、在栏里拖动、右侧滚动条；键盘上下(左右同)移动选中并自动滚到可见，回车发送；点击直接发送(点在两个按钮的间隙里不算)。选中的那个是绿色、其余灰色，进会话/换了一条待回复都从第一个选项、栏顶开始(`optionsFor`记是哪条短信的)。有待回复时上下键给选项用，消息区只能滚轮/拖动滚。
- **裁剪**：`Canvas`没有裁剪，绘制顺序是先画选项栏(滚出栏顶的按钮会画进消息区)→`GetImage`存下栏这块→铺消息区底色盖掉溢出→画消息→`PutImage`把栏盖回去(盖掉消息溢出到栏里的部分)→标题栏。栏底下的导航栏Phone在app之后画。
- 切换操控的市民：回到列表、看到的是新市民的短信。
- 布局参数和列表拖动/滚轮/滚动条照抄`Basic/player/app_music.cpp`；后台(Phone的hiddenCanvas)只同步数据不画。

### 纯逻辑(UnitTest，CoreTest save套件调)
`Wrap`(按像素宽折行、'\n'强制换行、每行至少一个字符)、`FirstChar`、`ListTime`、`Ellipsize`。
