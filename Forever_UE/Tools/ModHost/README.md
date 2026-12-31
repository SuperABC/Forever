# ModHost

不依赖 UE、不链接 Core 的 puzzle / app 本地验证程序。加载 mod DLL(默认同目录的 `Basic.dll`),用和游戏里 `UPuzzleWidget` / `UPhoneWidget` 同样的方式驱动:

- puzzle:`Puzzle`(Core 的薄包装)+ 一个 `Canvas`;
- app:完整的 `Phone`(桌面、任务列表、底部 返回/Home/任务 三按钮),源码直接取自 `Source/Core/player/phone.cpp`,`common/registry.h`、`common/implement.h` 由 `shim/` 提供最小垫片(后者只有请求来源：`Phone::Loop` 收 `RequestImplement*`，调app期间标成手机来源，`StubRequest` 继承它)。

## 构建

全量构建 `Forever_UE\build.bat` 会在 `Framework.sln` 之后编它(Release,产物 `Forever_UE\x64\Release\ModHost.exe`)。只编它时用 `Forever_UE\Tools\ModHost\build.bat`(需先有 `Dependence.lib` 和 `Basic.dll`)。

## 用法

```
ModHost.exe --list
ModHost.exe                                            # 不带参数：等同 --phone --window，直接开手机界面
ModHost.exe --puzzle puzzle_tetris --window            # 自己玩 puzzle
ModHost.exe --phone --window                           # 自己用手机(app)
ModHost.exe --phone --script steps.txt --out shots     # 脚本 + 截图(无界面)
ModHost.exe --dll X.dll --puzzle <id> [--param text] [--size 480x640] [--resource <dir>]
```

## 脚本命令

`wait ms` · `frame n` · `key <名>` / `keydown` / `keyup`(left right up down esc enter tab backspace space 单字符) · `click x y` · `down x y` · `up` · `move x y` · `drag x1 y1 x2 y2` · `bar back|home|tasks` · `open_app N` · `tap_task N` · `close_task N` · `resize W H` · `image <文件名> x y [w h]`(经"resource path"加载并画图,测图片用) · `type <文本>`(每个字符发一次按键,测打字类) · `at <绝对毫秒> press|release <键>` / `at <绝对毫秒> mdown x y|mmove x y|mup|shot <名>`(推进到脚本绝对时钟再执行,时间线测试用,每步 16ms) · `shot 名字`(写 PNG) · `expect_finished` / `expect_running`。`#` 开头为注释。

## 约定

新增的 puzzle / app 必须能只靠鼠标(点击/拖动)完成键盘能做的全部操作,以便在没有键盘的手机网页(`Tools/ModWeb`)里使用。

`--resource`指定"resource path"查询的根目录(递归按文件名找),默认`Forever_UE/Resource`。

`StubRequest`(实现`RequestHandle`,和Core一样是Get/Post两张路由表)支持:Get "resource path"、Get "resource files"(根目录下所有叫folder的文件夹,不递归,UTF-8文件名,排序)、
Get/Post "music track"(只记状态的假实现:不出声、进度不走、时长固定180秒,够看 Music app 的播放界面,`tests/music.txt`)、
Get "sms changes/unread/threads/messages"、Post "sms read/reply"(用Core的`SmsStore`预置几条短信,"我"固定是李明,看Core内置短信app的列表/会话/回复,`tests/sms.txt`;"鑫源地产"那条带5个长选项,看选项栏堆叠/折行/栏内滚动,`tests/sms_options.txt`)、Get "game time"(固定2026-01-02 15:30)、Get "zone/building/room types"和"zone/building/room list"、Get "navigation target"、Post "navigation start/stop"(每个种类两个假类型、每个类型12个假实例,导航目标存在进程里,看Core内置导航app,`tests/navigation.txt`)、Get "citizen home/workplace"(固定一个假的家和工位地址,导航app收藏标签用)。桌面上第0、1个图标是内置的短信和导航app,mod app从2开始。方法不对返回405,其余类型一律404。

Core内置App(短信`app_sms`,见`Source/Core/player/app.md`)不在mod DLL里,ModHost直接编`app.cpp`/`sms.cpp`,桌面第一个图标就是它。
