# SectionSpeakingWidget.h / SectionSpeakingWidget.cpp

## 职责

`USectionSpeakingWidget`：剧情对话里一条普通台词（发言者 + 内容）的展示框，点击或按空格推进到下一条。

## 关键设计

- `ShowLine(framework, speaker, content)` 写入发言者和内容并把控件设为可见；`speaker` 为空时隐藏发言者文本行，只显示内容。`HideLine()` 隐藏控件。显示期间由 `UForeverStoryFrameworkComponent::ShowCurrentItem` 把本控件以 UIOnly 压入 `UForeverUISubsystem` 的界面栈（层级 10），由界面栈给焦点和键盘输入。
- 点击铺满整个控件的 `ClickCatcher`，或在拿到键盘焦点时按空格，都经 `HandleClicked()` 调 `UForeverStoryFrameworkComponent::AdvanceDialog()`。
- **空格键走 `NativeOnKeyDown` 而不是 Enhanced Input**：前台对话在界面栈中是 UIOnly，Pawn 的 Enhanced Input 收不到输入；键盘事件只会送到拿到焦点的本 Widget。这里只处理 `SpaceBar`，其他键交给基类。
- 点击和空格都会立即推进，没有最短展示时长或防误触延迟。

## 依赖关系

- 依赖：`AForeverFrameworkActor`（取 Story 组件）、`UForeverStoryFrameworkComponent`（`AdvanceDialog`）。
- 被谁依赖：`UForeverStoryFrameworkComponent`（`ShowCurrentItem` 显示/隐藏台词，并登记到界面栈）、`AForeverPlayerController`（常驻创建并隐藏初值）。
