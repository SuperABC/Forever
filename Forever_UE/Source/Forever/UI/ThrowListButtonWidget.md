# ThrowListButtonWidget

## 职责

投掷物选择列表（`UThrowListWidget`）的一行：一组可投掷物对应一个按钮和一行文字。点击时通过 C++ 委托 `onSelected(type)` 通知列表控件。

## 关键设计

- 逻辑在 C++，外观在 Blueprint 子类 `WBP_ThrowListButton`：需要名字对得上的 `Button`（`UButton`）和 `Label`（`UTextBlock`），两者都是 `BindWidget`、`BlueprintReadOnly`。
- `Setup(type, display, count, active)` 保存 `type`，把 `Label` 设为 `"显示名  x数量"`（`display` 为空时退回 `type`，显示名来自 `Asset::GetDisplayName()`），并按 `active` 用 `activeColor`/`inactiveColor` 设按钮底色；这两个颜色是 `EditDefaultsOnly`，在 `WBP_ThrowListButton` 类默认值里调，不需要蓝图写逻辑。
- 点击回调用原生 `DECLARE_DELEGATE_OneParam` 而不是动态委托：只有 C++ 的列表控件绑定它，不暴露给蓝图，并直接带 `type`。

## 依赖关系

- 被 `UThrowListWidget::Open` 创建并调用 `Setup`，`onSelected` 绑定到 `UThrowListWidget::Select`。
