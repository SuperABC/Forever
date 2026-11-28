# sms.h / sms.cpp

## 职责
全城短信库`SmsStore`：脚本用`send_sms`以某个人的名义发短信，玩家在手机短信app(`app_sms.md`)里看和回复，回复以`receive_sms`事件送回发短信的脚本。由`Player`持有(`Player::GetSms()`)，随`world.player`段存档。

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
- 总数上限`kMaxMessages`=2000，超出删最旧的(不区分有没有待回复)。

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
- 依赖：`common/utility.h`(`Time`)。
- 被谁依赖：`Player`、`player_save.cpp`、`player/player_requests.cpp`(`sms *`请求)、UE的`UForeverStoryFrameworkComponent`(`ApplySendSms`/`DeliverSms`)。
