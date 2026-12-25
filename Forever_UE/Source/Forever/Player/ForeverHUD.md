# ForeverHUD

## 职责

`AForeverHUD::DrawHUD` 在屏幕左上角常驻显示玩家当前操控的市民的**生命值**(`生命值: 当前/最大`)，用于观察受伤/死亡。准星不在本类：每把武器的HUD界面蓝图自己画准星、弹药和换弹进度(`WeaponMod::hudWidgetPath`，见`UI/WeaponHudWidget.md`)；投掷预览曲线由`UForeverThrowableComponent`画成带深度测试的世界线段，见`ForeverThrowableComponent.md`。

## 关键设计

- 读取玩家当前 Pawn：是`ACitizenElement`且拿得到`Citizen`时，取`Citizen::GetHealth/GetMaxHealth`和`IsDead()`，并记下最后一次显示的值。
- 当前没有 Pawn 且之前显示过生命值(市民Actor被销毁/死亡流程撤掉)时标成红色并写"已死亡"，当前值显示0。坐在载具里时 Pawn 是载具，保持最后一次显示的血量。
- 之前没显示过(还没操控过市民)不画；`Canvas`或`GEngine`为空时不画。

## 依赖关系

- `AForeverPlayerGameMode`的`HUDClass = AForeverHUD::StaticClass()`。
- 依赖`Element/CitizenElement.h`(`GetCitizen`)、`Core/populace/citizen.h`(`GetHealth/GetMaxHealth/IsDead`)。
