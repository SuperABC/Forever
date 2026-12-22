# implement.h / implement.cpp（+ 各域主文件里的处理函数）

## 职责

`RequestHandle`(`Dependence/common/handle.h`，接口和状态码见`handle.md`)的Core实现`RequestImplement`：
持有一个`RequestContext`(7个域指针 + UE注入的截屏回调)，按**方法 + 请求类型**查路由表找到处理函数。
**本文的请求类型表是全部请求的唯一权威清单。**

## 路由表

- 两张`std::unordered_map<std::string_view, RequestHandler>`，Get一张、Post一张，进程内第一次用时建一次(函数内static)，
  所有`RequestImplement`共用。键是处理函数登记时写的字符串常量(静态存储)，查找用`std::string_view(type)`，不分配内存，一次哈希。
- 处理函数签名：`RequestStatus Handler(const RequestContext& context, const JsonValue& params, JsonValue& response)`。
  成功时往`response`里写数据返回`Ok`；失败时`return Fail(response, 状态码, "原因")`(响应体变成`{"error":...}`)。
- 分发(`Get`/`Post`)：清空响应体 → 在本方法的表里找，找到就调 → 另一张表里有返回405 → 都没有返回404(`unknown request type: xxx`)。
  `CORE_RANDOM_SCOPE("core.story")`在分发处统一设好(random citizen/random room用到随机)。
- 缺域：`REQUIRE_DOMAIN(context.player, "player", response)`，为空返回503，不用每个函数写一遍if。
- 同一个(方法, type)登记两次直接抛异常(开发期错误)。

## 处理函数按域分文件

| 文件 | 登记函数 | 请求 |
|---|---|---|
| `common/config.cpp` | `RegisterConfigRequests` | resource path、resource files |
| `map/map.cpp` | `RegisterMapRequests` | zone types、building types、room types、zone list、building list、room list、random room |
| `populace/populace.cpp` | `RegisterPopulaceRequests` | random citizen、citizen home、citizen workplace |
| `society/society.cpp` | `RegisterSocietyRequests` | account balance |
| `industry/industry.cpp` | `RegisterIndustryRequests` | product info |
| `player/player.cpp` | `RegisterPlayerRequests` | game time、music track、global setting、sms *、screen capture、navigation target/start/stop |

**新增一种请求**：在对应域的主文件(表里那一列)里写一个处理函数，在它的`Register*`里加一行`routes.Get/Post("两个词", &Handler)`，
再把它加进下面的表。新的域就在它的主文件里加一个`Register*`，在`implement.h`声明、在`GetRoutes()`里调用。
type必须是两个小写英文词、同一个资源查和改同名，CoreTest(save套件`CheckRequestRoutes`)会检查。

**参数/响应的字段命名**(现有请求全部遵守，新请求照着写，没有测试兜底)：
- 全小写、单词之间用下划线(`retail_price`、`reply_to`)，不用驼峰。
- 数组字段用复数名(`addresses`、`files`、`threads`、`messages`、`options`)，单个值用单数(`address`)。
- 同一种东西各处同名：`name`=市民名(或文件名，看请求)，`type`=mod id，`address`=地址字符串，`date`/`time`=`YYYY-MM-DD`/`HH:mm`，`id`=对象自己的编号。
- 失败时响应体只有`error`(由`Fail`写)，成功的响应里不要再用`error`这个名字。
- 脚本侧响应会被展平成`变量.字段`/`变量.数组[i]`(见上"脚本也能发")，所以字段名里不要带`.`和`[`。

## 全部请求类型

| 方法 | type | 参数 | 响应(Ok时) | 失败 | 谁在用 |
|---|---|---|---|---|---|
| Get | resource path | name(含扩展名) | path | 400没给name、404找不到 | `LoadModImage`、`LoadModTextFile`、`puzzle_wxdj` |
| Get | resource files | folder、extensions(可选) | files(UTF-8，排序) | — | `app_music`曲库 |
| Get | zone types / building types / room types | — | types(地图上现有实例的mod id，去重排序) | 503没有map | 导航app(`player/navigation`) |
| Get | zone list / building list / room list | type(mod id) | addresses(可能为空，顺序不保证) | 503没有map | 导航app |
| Get | random room | type | address(先排序再随机，可复现) | 503、404没有这种房间 | 党派mod选会议室(`party_common`) |
| Get | random citizen | — | name(只挑在场、有家的) | 503、404没有有家的市民 | `script_empty`/`script_sample`开局挑操控的市民 |
| Get | citizen home / citizen workplace | name(可选，不给=玩家操控的市民) | address(家/工位所在房间) | 503、400没给name又没有操控的市民、404没有这个市民/没有家/没有工位 | `job_warehouse_keeper`、导航app收藏标签、M地图回家/去公司按钮 |
| Get | account balance | kind(`citizen`/`organization`/`government`/`outside`)、name(市民姓名，不给=玩家操控的市民；组织名或它占用的房间地址；政府和城外不用) | cash、deposit、bond、stock、total，单位都是分，见`society/economy.md`"脚本转账和余额" | 503、400种类不认识/没给name、404没有这个市民或组织 | 脚本 |
| Get | product info | type | retail_price、import_price、export_price、service_type、service_quality | 503、404没有这个产品 | 商店/餐厅组织`CollectServices` |
| Get | game time | — | date(YYYY-MM-DD)、time(HH:mm) | 503 | 手机桌面、短信app |
| Get | music track | track | asset、state(loading/playing/paused/ended/error)、position、duration、loop | 503、404没有这条音轨 | `app_music` |
| Post | music track | track、op(play/pause/resume/stop/seek)、asset、loop、position | — | 503、404(非play时没有这条音轨)、400 | `app_music` |
| Get | global setting | key | value(保留类型) | 503、404没有这个设置 | — |
| Post | global setting | key、value(JSON标量) | — | 503、400(值不是标量、Core认的键不合法) | — |
| Get | sms changes | — | changes(变更计数)、owner | 503 | 短信app |
| Get | sms unread | — | count | 503 | 手机桌面角标 |
| Get | sms threads | — | owner、threads[{with, unread, pending, last}] | 503(含没有操控的市民) | 短信app |
| Get | sms messages | with | owner、messages[{id, from, to, content, label, mine, read, reply, reply_to, date, time, stamp, options}] | 503 | 短信app |
| Post | sms read | with | count | 503 | 短信app |
| Post | sms reply | id、option | id(新回复的id) | 503、404没有这条、409已经回复过、400不是发给自己/没有选项/下标越界 | 短信app |
| Post | screen capture | name(文件名前缀) | path | 503没注入截屏回调或截屏失败 | 相机武器`weapon_camera` |
| Get | navigation target | — | address(当前导航目标，空串=没有导航) | 503 | 导航app |
| Post | navigation start | address(房间/绿化区/建筑/园区) | — | 503、404地址找不到对象 | 导航app |
| Post | navigation stop | — | — | 503 | 导航app |

- **脚本也能发**：`request_get`/`request_post`两种Change，结果展平写进脚本变量(状态码在接收变量本身，数据在它下面)，见`Dependence/story/change.md`"request_get / request_post"。上表"谁在用"只列C++调用方。
- `resource files`扫磁盘时会把扫到的文件名登记进Config的文件名索引，这是缓存预热，不改游戏状态，所以归为Get。
- 短信、音乐、设置的语义见`player/sms.md`、`player/music.md`、`player/settings.md`；导航目标见`player/player.md`"导航目标"。

## 构造与生命周期

- 不是单例，按需现场构造，构造函数直接收7个域指针(可以为空，缺的请求返回503)，只活一次调用。其中`story`/`traffic`目前没有请求用到，
  是预留的(以后查线路之类的请求要用)，所以不从构造函数里删，免得那时UE层各构造点再改一遍：UE层的事件广播、`WorldStep::Step`、
  手机/小游戏界面每帧各自构造一个，见`Forever/Framework/ForeverStoryFrameworkComponent.md`等。
- `SetScreenshotHandler`：Core看不到UE，截屏由`UForeverWeaponComponent`在相机开火时注入(`FScreenshotRequest`，存到玩家设置里的截屏文件夹，没设置是`<项目Saved>/Photos/`，见`Forever/Settings/ForeverGameUserSettings.md`)。
- `GetResponse()`返回成员的引用(跨DLL约定，见`handle.md`)，下一次请求之前有效。
- **请求来源**(2026-12-17)：`RequestContext::source`，空=世界。`RequestSourceScope(request, 来源)`在一段作用域里给这个请求对象标上来源，
  离开作用域(包括异常)恢复。现在只有`Phone::Loop`/`LoopHidden`用它把手机调app期间标成`kRequestSourcePhone`，放歌请求据此把音轨记成手机声音
  (`Core/player/music.md`"声音类别")。直接收`RequestImplement*`：对象在没开RTTI的UE模块里构造，不能从`RequestHandle*`做`dynamic_cast`。

## 依赖关系

- 依赖：`common/handle.h`、`common/json.h`、各域主文件里处理函数用到的域头文件。
- 被谁依赖：`WorldStep`、`Script::BuildChanges`(载入`request_get`/`request_post`时查`GetTypes`/`PostTypes`)、UE层所有构造它的地方(`ForeverStoryFrameworkComponent`、`ForeverFrameworkActor`(含执行`request_get`/`request_post`)、`ForeverWeaponComponent`、
  `PhoneWidget`、`PuzzleWidget`)、CoreTest。mod只认`RequestHandle`接口，不直接引用这个类。ModHost/ModWeb有自己的`StubRequest`(同样的两张表结构)。
