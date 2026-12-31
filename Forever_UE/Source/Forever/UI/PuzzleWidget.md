# PuzzleWidget.h / PuzzleWidget.cpp

## 职责

`UPuzzleWidget`：小游戏宿主。创建 Core `Puzzle` 实例、每帧 `Loop`、把画布贴到 `DisplayImage` 上并转发键鼠事件，结束时收尾。它由 `UForeverStoryFrameworkComponent::ApplyStartPuzzle` 的 `start_puzzle` 启动，每个 Controller 常驻一份实例。

## 启动和失败

- `StartPuzzle(puzzleId, param)`：返回是否真的启动了新局。先向 `UForeverUISubsystem::CanOpen(this)` 申请许可，这里的策略是 `bExclusive=false`，因此小游戏可以叠在其他面板上，但不能在玩家死亡或跳时间时打开；被拒绝返回false。`param` 是脚本动态传的启动参数，在 `Init` 前通过 `PuzzleMod::SetParam` 交给小游戏；它和 `config.json` 中 `puzzle_mods` 的静态 args 不是一回事。
- 先构造新的 `Puzzle`，构造过程用 `GuardData` 只接 `DataException`：id 没注册或没在 `puzzle_mods` 里启用时，打警告并直接返回；不暂停世界、不显示界面，原来正在跑的小游戏保持不变。
- 创建成功后若已有小游戏，先清掉旧画布并删除旧 `Puzzle`，不向旧脚本发 `puzzle_result`（2026-12-27 用户确认：和玩家点关闭退出旧局相同）。随后按真实视口像素初始化画布（查不到时退回 1280x720），调用新 `Puzzle::Init`，显示自己并以 UIOnly 压入界面栈（层级 20，暂停原因为 `Puzzle`），成功时返回true。每帧 `NativeTick` 比对真实视口尺寸并 `Canvas::Resize`；`BlitCanvasToImage` 把画布像素上传到 `DisplayImage`。

## 输入

界面栈把本 Widget 设为 UIOnly 并将焦点给它，键盘、鼠标移动、按键、滚轮事件在 `NativeOnKeyDown/Up` 和 `NativeOnMouse*` 中经 `CanvasInputTranslation` 转给 Core `Canvas`。鼠标位置从 Slate 本地坐标按画布/控件尺寸换算成画布像素。没有界面栈时也仍会转发，但输入模式不会由本控件自己切换。

## 结束和清理

- `EndPuzzle(result)`（`Loop` 返回非空时）：先把结果 JSON 展平进 `PuzzleResultEvent`（根不是对象时警告并得到空字段），再清画布、删除 `Puzzle`、隐藏自己、`RemovePanel`（由界面栈恢复输入并撤销暂停），最后调 `UForeverStoryFrameworkComponent::NotifyPuzzleFinished(resultEvent)` 发 `puzzle_result`。
- `AbortPuzzle()`：清画布、从界面栈注销并隐藏自己；有 `Puzzle` 就删除。不广播 `puzzle_result`。`AForeverFrameworkActor::EndPlay` 在 mod DLL 卸载前调用它，`NativeDestruct` 里再兜底一次；`Puzzle` 持有 mod DLL 创建的实例，不能活过一局。
- `CancelPuzzle()`：玩家死亡时由 `AForeverPlayerController::CloseGameplayPanels` 调用；有小游戏在跑就等同 `AbortPuzzle()`，不发结果。
- `IsRunning()` 为 `puzzle != nullptr`。`AbortPuzzle()` 可重复调用；`CancelPuzzle()` 在没有小游戏时不做任何事。

## 依赖关系

- 依赖：Core `Puzzle`/`Canvas`、`Dependence/player/canvas.h`、`CanvasInputTranslation`、`ForeverUISubsystem`（打开许可、输入/暂停、关闭键）、`ForeverTimeDilationSubsystem`（`Puzzle` 暂停理由）、`ForeverStoryFrameworkComponent`（结果事件）。
- 被谁依赖：`AForeverPlayerController`（创建并常驻）、`UForeverStoryFrameworkComponent`（`ApplyStartPuzzle`）、`AForeverFrameworkActor::EndPlay`（卸载前 abort）。
