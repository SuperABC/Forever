# DialogHistoryGroupWidget

## 职责
对话历史前景栏的一组（2026-12-13）。一组是一个 milestone 触发一次产生的对话，分组规则见 `Core/story/dialog_history.md`。
- 标题行：时间 + 标题，右侧一个小三角。
- 默认收起，点小三角展开，展开后是组里的多行（每行一个 `UDialogHistoryLineWidget`）。

由 `WBP_DialogHistory` 的 `ForegroundList`（ListView）按 Entry Widget Class 生成，实现 `IUserObjectListEntry`。

## Blueprint 需要的控件
**`WBP_DialogHistoryGroup`**（父类 `UDialogHistoryGroupWidget`）：
- `TimeText`（`TextBlock`，必须）：游戏时间"YYYY-MM-DD HH:mm"。
- `TitleText`（`TextBlock`，必须）：
  - option_dialog 触发的："对象类型 名字：选项"，例如"市民 林夏：聊天"；
  - 其他：第一句"说话人：内容"；没有台词只有选项时，显示选项（用" / "隔开）。
- `ExpandButton`（`Button`，必须）：小三角按钮，点一下展开或收起。三角放在按钮里面。
- `LinesBox`（`VerticalBox`，必须）：展开后放组里各行的容器，收起时折叠。
- `ArrowText`（`TextBlock`，可选）：C++ 设成 ▶（收起）或 ▼（展开）。不想用文字三角就不摆，在蓝图里自己画，读 `bExpanded`。
- 类默认值里把 `lineClass` 设成 `WBP_DialogHistoryLine`。

## 关键设计
- **条目复用**：ListView 会把同一个条目控件反复派给不同的组。`NativeOnListItemObjectSet` 每次都按这一组的数据和 Item 上记的展开状态重刷。展开状态存在 `UDialogHistoryItem` 上，不在控件上，所以换了搜索结果、滚动以后都还在。
- **展开**：只在展开时按 `lineClass` 建行。行控件留在 `LinesBox` 里复用，多的收起，少的补建。每次展开都按当前数据重设（选项可能刚被选中）。点小三角后调 `GetOwningListView()->RequestRefresh()`，让 ListView 按新高度重新排版。

## 依赖关系
- 依赖：`UDialogHistoryWidget`（`UDialogHistoryItem`、`GetHistory`、`FormatTime`、`SourceKindLabel`）、`UDialogHistoryLineWidget`、Core `DialogHistoryGroup`。
- 被谁依赖：`WBP_DialogHistory` 的 `ForegroundList`（Entry Widget Class）。
