# DialogHistoryLineWidget

## 职责
对话历史里的一行（2026-12-13），两个地方用：
- **背景栏的条目**：由 `WBP_DialogHistory` 的 `BackgroundList`（ListView）按 Entry Widget Class 生成，实现 `IUserObjectListEntry`。显示时间、说话人、内容。
- **前景组展开后的一行**：由 `UDialogHistoryGroupWidget` 用 `lineClass` 手动创建，调 `SetupGroupLine`。
  - 普通台词显示说话人和内容，时间收起（组的时间在标题上）。
  - 选项行的说话人是"选项"，内容是记下来的选项，每个一行，选中的前面加 ▶。

## Blueprint 需要的控件
**`WBP_DialogHistoryLine`**（父类 `UDialogHistoryLineWidget`）：
- `SpeakerText`、`ContentText`（`TextBlock`，必须）。内容可能很长，建议 `ContentText` 打开 Auto Wrap Text。
- `TimeText`（`TextBlock`，可选）：只在背景栏里显示，组里的行会把它收起。
- `bIsOptions`（BlueprintReadOnly）：这一行是不是一组选项，蓝图可以据此给选项行换个样式。

## 依赖关系
- 依赖：`UDialogHistoryWidget`（`UDialogHistoryItem`、`GetHistory`、`FormatTime`）、Core `DialogHistoryLine`/`DialogHistoryEntry`。
- 被谁依赖：`WBP_DialogHistory` 的 `BackgroundList`（Entry Widget Class）、`UDialogHistoryGroupWidget`（`lineClass`）。
