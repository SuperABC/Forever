# ForeverTimeDilationSubsystem

## 职责

全局时间缩放的唯一出口(`UWorldSubsystem`，每个世界一份)。暂停界面、地图、小游戏、商店、对话历史、投掷物列表、近处细节冻结、玩家死亡这些要让世界停住或变慢的系统，都向它登记，由它算出最终的时间缩放写进世界。项目里别的地方不要再直接调 `UGameplayStatics::SetGlobalTimeDilation`。

## 关键设计

- **暂停按"谁要求的"登记**(`SetPaused(ctx, reason, true/false)`，名字见 `FForeverTimeReason`)：只要还有一个请求在，世界就是停的；全部撤销才恢复。同一个名字重复登记只算一次。
- **慢放各给一个倍率**(`SetSlowMotion(ctx, reason, dilation)`，倍率 >= 1 等于撤销)：没有暂停请求时取最小的那个。
- **最终值**：有暂停请求 = 0(引擎会夹到 `WorldSettings` 的最小值，默认 0.0001)；否则 = 最慢的慢放；都没有 = 1。
- **为什么要集中**：以前每个界面各自"打开时记下当前时间缩放、置 0、关闭时还原"，近处细节冻结结束时又无条件写回 1。两个系统的暂停一重叠就互相踩：冻结期间打开地图，记下的"旧值"是 0，冻结结束把时间改成 1(地图开着世界却在走)，关地图再把 0 写回去，之后没有人再恢复，世界永久停住，暂停界面也打不开。现在各自只管登记和撤销自己的请求，谁先谁后都不会留下一个没人管的 0。
- **`IsPaused(ctx)`**：世界现在是不是被停住了(有任何暂停请求)。暂停界面和投掷物列表用它判断"世界已经被别的系统停住时不打开"，这是原有的行为，保留。
- **`Reset(ctx)`**：清掉全部请求，回到 1。退回主菜单时调一次，免得切关卡那一帧里还有东西按 0 缩放跑(时间缩放本身挂在关卡的 `WorldSettings` 上，切关卡会丢；子系统也跟着世界一起销毁)。
- 用了时间缩放 0 的界面，自己的刷新走真实时间(UMG 的 `NativeTick`、`FApp::GetDeltaTime`)，不受影响。

## 现在登记的请求

| 名字 | 谁登记 | 种类 |
|---|---|---|
| `Pause` | 暂停界面 `UPausePanelWidget` | 暂停 |
| `Map` | 地图 `UMapWidget` | 暂停 |
| `Puzzle` | 小游戏 `UPuzzleWidget`(一局顶替另一局时不重复登记) | 暂停 |
| `Shop` | 商店 `UShopWidget` | 暂停 |
| `DialogHistory` | 对话历史 `UDialogHistoryWidget` | 暂停 |
| `LodFreeze` | `UForeverBuildingFrameworkComponent::RequestFreezeUntilLodSettled`，近处细节排空后撤销 | 暂停 |
| `Death` | `UForeverDeathFrameworkComponent`：死亡先慢镜头，进结算界面后停住，点继续时两样都撤销 | 慢放 + 暂停 |
| `ThrowList` | 投掷物列表 `UThrowListWidget`(0.1 倍) | 慢放 |

新加一个要暂停或慢放世界的系统时，在 `FForeverTimeReason` 里加一个名字，打开时登记、关闭时撤销。

## 依赖关系

- 依赖：引擎的 `UWorldSubsystem`、`UGameplayStatics::SetGlobalTimeDilation`。
- 被谁依赖：上表里的八处。
