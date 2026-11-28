# app_sms.h / app_sms.cpp

## 职责
短信app(`SmsApp`，id `app_sms`，桌面名"信息")：**Core内置**，不经过AppFactory、不受`config.json`的`app_mods`控制，任何配置下手机桌面第一个就是它(见`builtin_apps.h`、`app.md`)。只负责显示：短信存在Core的`SmsStore`(`sms.md`)，app经post读写，自己只留界面状态(哪一页、和谁的会话、滚动位置)。

## 用到的post(`Core/common/implement.cpp`，owner都是`Player::GetControlledName()`)
- `sms changes`：变更计数 + 当前owner。每帧调一次，变了(或owner变了)才重新取下面的数据。
- `sms threads`：会话列表(对方、最后一条、未读数、是否待回复)。
- `sms thread {with}`：和某人的全部短信。
- `sms read {with}`：标已读——只在会话页**前台真的在画**时调，后台跑逻辑不算看过。
- `sms reply {id, option}`：回复。
- `sms unread`：桌面角标用(Phone调，不是app)。

## 界面
- **会话列表页**：标题"信息"、右上角是"我"(当前操控的市民)。每行：圆形头像(姓名首字+按名字算的底色)、姓名、时间(今天显示时:分，否则月-日)、第二行`[待回复]`标记+最后一条预览(我发的前面加"我：")、右侧蓝色未读数。点一行/回车打开会话，上下键移动。没有操控的市民/没有短信/读不到都有提示。
- **会话页**：顶部返回箭头+对方姓名(点左上角或Backspace回列表)。气泡：对方的在左、灰色，我的在右、绿色；按宽度折行(UTF-8字符边界)；相邻两条间隔超过1小时插一行时间。打开时贴底，停在底部时新消息进来继续贴底。
- **底栏**：对方最后一条带选项且还没回时是一排选项按钮(点击，或左右键选+回车)，回复后按钮消失、我的气泡出现；其余时候是灰色提示"暂不支持发送消息"(玩家暂时不能主动发短信)。
- 切换操控的市民：回到列表、看到的是新市民的短信。
- 布局参数和列表拖动/滚轮/滚动条照抄`Basic/player/app_music.cpp`；后台(Phone的hiddenCanvas)只同步数据不画。

## 纯逻辑(UnitTest，CoreTest save套件调)
`Wrap`(按像素宽折行、'\n'强制换行、每行至少一个字符)、`FirstChar`、`ListTime`、`Ellipsize`。

## 依赖关系
- 依赖：`player/app_mod.h`、`player/canvas.h`、`common/json.h`。不依赖Core的任何域类，所以ModHost/ModWeb也能编(没有sms post时显示空列表)。
- 被谁依赖：`builtin_apps.cpp`、`phone.cpp`(角标认它的id)。
