# dialog_history.h / dialog_history.cpp

## 职责

一局游戏里的对话历史（2026-12-13）。`DialogHistory` 是 `Story` 的成员（`Story::GetDialogHistory()`），跟随存档。UE 的对话历史面板（H 键，`Forever/UI/DialogHistoryWidget.md`）读它、搜它。

- **前景对话按组记**（`DialogHistoryGroup`）：一个 milestone 触发一次产生的对话算一组，包括它 dialogs 里的几段，以及玩家选了选项后进入的分支对话。
  - 组里每行是 `DialogHistoryLine`：普通台词（说话人+内容），或一组选项（`options` 非空，`chosen` 是选中的下标，-1=还没选）。
  - `sourceKind`/`sourceName`/`option` 只在 option_dialog 触发、点的对象有显示名时非空。种类 id 是 `citizen`/`vehicle`/`door`/`elevator_cabin`/`elevator_front`/`asset`，UE 显示时换成中文。其余都空，界面上算"其他"，标题显示第一句。
- **背景对话按条记**（`DialogHistoryEntry`）：时间、说话人、内容，不分组。

## 谁来写

都由 UE 层 `UForeverStoryFrameworkComponent` 写，见 `ForeverStoryFrameworkComponent.md`"对话历史"：
- **入队（求值）的那一刻就记**：没播完、被跳时间清掉的也在历史里。
- 选项先记下全部要记的选项，玩家选了再 `ChooseOption` 标出选中项，分支里的对话接着记进同一组。
- 记不记由脚本的 `record` 字段逐层取"与"决定，见 `Dependence/story/dialog.md`"历史记录"。
- 组是第一条要记的前景内容出现时才建的（`BeginGroup`），纯背景、或者全都不记的对话不建组。

## 搜索

`SearchGroups(query, out)` / `SearchBackground(query, out)`：子串匹配，结果是记录下标，按时间先后（升序）。

- **匹配范围**：
  - 前景：来源对象名、option_dialog 的选项、组里每行的说话人、内容和记下来的选项；
  - 背景：说话人和内容。
- **规范化**：查询和文本都转成码点，ASCII 不分大小写，全角 ASCII 当半角，全角空格当半角空格。查询首尾空白去掉，空查询返回全部。整段查询按一个子串匹配，不拆关键词。
- **索引**（私有类 `TextIndex`，前景、背景各一个）：
  - 每条记录一份规范化后的码点文本，字段之间插分隔符（码点 0），所以匹配不会跨字段，比如前一行的结尾接后一行的开头不算命中。
  - 倒排表："相邻两码点（二元组）→ 记录号升序表"，另有"单个码点 → 记录号升序表"，单字查询直接用后者。
  - 查询时取查询里所有不同二元组的表，从最短的开始有序求交，再在原文里确认子串真的连续出现。结果天然按时间排序，命中少时不扫全部记录。
- **增量**：
  - 新记录追加到各表末尾。给旧组补内容（选项分支的对话）时，只把新文本的二元组有序插入。
  - 缓存上一次的查询和结果：新查询包含上一次的查询、并且数据没变（版本号）时，只在上次结果里复核。逐字输入越打越快。
- **实测**（CoreTest `dialog` 套件，quick）：5 万条背景 + 1 万组前景（每组 4 行），1/2/3/5 个字的查询两栏合计平均 0.002~0.011ms、p99 小于 0.02ms；建索引约 0.8 秒（读档时重建，或者一局里逐条累积）。

## 存档

`Save(ByteWriter&)` / `Load(ByteReader&)` 由 `ScriptSaveCodec` 在 `world.scripts` 段末尾、Story 计时器之后调用（`script.md`"存档"）。
- 只存数据，读档后按原顺序重放 `BeginGroup`/`AddLine`/`AddOptions`/`ChooseOption`/`AddBackground`，索引随之重建。
- 格式：组数 → 每组（时间 7 个 i32、来源种类、来源名、选项、行数 → 每行（说话人、内容、选项数+选项、选中下标））→ 背景条数 → 每条（时间、说话人、内容）。

## 已知限制

- 历史一直累积不裁剪，几万条背景台词占几 MB 内存，存档跟着变大。
- 搜索只做子串匹配：不拆关键词，也不做拼音或模糊匹配。

## 依赖关系

- 依赖：`common/utility.h`（`Time`）、`common/archive.h`（存档读写）。
- 被谁依赖：`Story`（持有），`Script.cpp` 的 `ScriptSaveCodec`（存档），UE 的 `UForeverStoryFrameworkComponent`（写入）、`UDialogHistoryWidget` 和条目控件（读取、搜索），CoreTest `suite_dialog.cpp`。
