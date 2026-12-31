# InventoryWidget / AssetButtonWidget

背包面板，全部靠拖拽操作；规则和搬运见 `InventoryTransfer.md`。

- 区域：5 个槽位按钮（`LeftShoulderButton`/`RightShoulderButton`/`LeftHandButton`/`RightHandButton`/`BackPackButton`）、容器列表（`BodyList`/`BodyLabel`，显示选中槽位里容器的内容）、房间列表（`RoomList`/`RoomLabel`，不在房间时隐藏）、附近列表（`NearbyList`/`NearbyLabel`，BindWidgetOptional）。可选 `MessageText` 显示失败原因，没放则回退成屏幕调试信息。只保留 `UseButton` 和 `CloseButton`。
- 槽位按钮和行内的 `Button` 构造时设为 `HitTestInvisible`（`SButton` 会吞掉按下事件，拖拽和双击到不了上层），鼠标事件由面板按几何命中判断槽位、由行自己处理。槽位点击（不拖动）= 让容器列表显示该槽位容器的内容；槽位按钮文字显示 `原标签: 物品`（取按钮第一个 TextBlock 子控件）。
- 拖拽：按下并拖动开始；不按 Ctrl 拖 1 个，按住 Ctrl（拖拽开始时取）拖整个堆叠；拖拽框只显示物品名和数量。松手后 `PerformDrop` 按鼠标位置确定目标区域，调用 `InventoryTransfer::Transfer`。
- 附近：`UForeverAssetFrameworkComponent::CollectNearby` 用球形物理重叠查询（半径 `kNearbyRadiusCm`=10m，对象类型 PhysicsBody）收集玩家周围、归 `Player::worldAssets` 持有的物品，按距离排序；只在打开面板和每次操作之后收集，不每帧收集。列表行对象池复用（`FillList`）。
- 进入的子容器栈、选中行和拖拽源都只记资产名/位置，不长期保存 `Asset*`。每次刷新前 `TrimStack` 按名字重新解析并逐层验证父子关系；使用、进入/退出、拖拽和松开时都重新解析并检查“仍是同一个活资产、仍在原槽位/容器”。
- `HandleUse` 触发 `NotifyUseAsset` 后按原名和原位置重新解析；脚本扣掉了当前物品(数量变0)时不会再对旧指针调用 `Use()`。
- 编辑器手工步骤：`WBP_Inventory` 里加 `NearbyList`（ScrollBox）、`NearbyLabel`（TextBlock），可选 `MessageText`；删掉 `DropButton`/`PickButton`/`ResetButton`（代码不再绑定）。

## 打开、关闭和输入

`TogglePanel()` 由绑定 `ToggleInventory`（默认 B）的热键调用：可见就 `ClosePanel()`，不可见就 `InitPanel()`。`InitPanel()` 先向 `UForeverUISubsystem::CanOpen(this)` 申请打开许可（玩家死亡、跳时间或已有别的面板时拒绝），然后重置槽位/子容器状态、刷新列表，把自己以 UIOnly 登记到界面栈，并用 `BindPanelKeys` 绑定 `ToggleInventory` 与统一的关闭键；`ClosePanel()` 隐藏自己并 `RemovePanel`。输入模式、鼠标光标和焦点由界面栈决定，面板不再自己设置；是否可关闭也只在它是栈顶时由界面栈判断。

## 补充（拖拽框、悬停样式、槽位文字）
- **槽位拖拽不走 UMG 的 DragDropOperation**：`FUMGDragDropOp` 的拖拽框会在 150ms 内从"发起拖拽的控件左上角"插值滑向鼠标，槽位拖拽是整个面板发起的，框就会从屏幕左上角飞过来。所以槽位由面板自己捕获鼠标（`CaptureMouse`），超过拖动阈值后用 `AssetButtonClass` 的一行做一个贴着鼠标的框（`CreateGhost/UpdateGhost`），松手在 `NativeOnMouseButtonUp` 里 `PerformDrop`。列表行同理：行按下时只通知面板（`BeginRowPress`），之后单击（`UAssetButtonWidget::Click`）和拖拽都由面板处理，槽位与列表行用同一套逻辑，不再使用 UMG 的 DragDropOperation。
- **捕获丢失/失焦取消拖拽**(2026-12-27)：`NativeOnMouseCaptureLost`/`NativeOnFocusLost`、`ClosePanel`、`InitPanel`、`NativeDestruct` 都调 `CancelPress()`：把`bPressActive/bSlotDragging`等清掉、还原按下行样式和槽位颜色、销毁拖拽框，不结算掉落。切窗口或被别的界面抢捕获后不会留下拖拽框；玩家死亡关闭背包时也不会盖住死亡界面。
- **悬停/按下样式**：槽位按钮和行内 Button 都是 HitTestInvisible，原生样式失效；`InventoryButtonStyle.h` 的 `FInvButtonStyleState` 记下 WBP 里配置的按钮样式，按状态把 Normal 换成 Hovered/Pressed 复现默认响应。
- **槽位文字**：有物品只显示物品内容（`GetDisplayName xN [容器]`，例如“床 x1”“汉堡 x3 [容器]”），空槽位才显示 WBP 里原来的部位标签；容器面包屑和拖拽框也同样用`GetDisplayName`，不再显示`asset_xxx`技术id。
- **手只收数量为 1 的物品**：`InventoryTransfer::Transfer` 与 `Player::AddByPath` 都检查。

## 使用物品
`HandleUse`在`asset->Use()`前，若物品可用，调`UForeverStoryFrameworkComponent::NotifyUseAsset(asset, 被操控市民姓名)`发`use_asset`事件给这件资产自己的脚本(同步处理完)，效果由脚本的Change完成(汉堡：`satisfy_service` 1份food)；之后才`Use()`扣次数：`usable`为-1的无限次物品什么都不扣，正数则剩余次数-1、用完一件才`count`-1，`count`到0销毁。没有脚本就只消耗不产生效果。

## 放置按钮
`PlaceButton`（可选蓝图绑定；不会自动创建，WBP里不放就没有这个按钮）只在当前`GetUseTarget()`正是
`Player::leftHand/rightHand`那把手上物品、类别为Object/Fixture且count==1时显示。点击调用
`UForeverPlacementComponent::BeginPlacement`并先关掉背包；肩膀/背包/手拿容器里的子物品不显示。

## 使用按钮和使用后关闭
`UpdateUseButton`：目标(`GetUseTarget`：选中了身上容器里的某行就是那一件，否则是当前槽位的资产，和`HandleUse`一致)不存在或不可使用(`IsUsable()`为假)时把`UseButton`设成Collapsed隐藏；`ClearSelect`/`SelectRow`/`RefreshAll`之后都会刷新。
`HandleUse`真的使用了(目标可用)之后自动`ClosePanel()`；点在不可用物品上不会执行也不会关。

## 可聚焦
`NativeConstruct` 里 `SetIsFocusable(true)`。界面栈把本面板压到栈顶后会给它键盘焦点；不可聚焦时焦点设置会失败，所以这一点在 C++ 里设，不依赖 WBP 勾选。
