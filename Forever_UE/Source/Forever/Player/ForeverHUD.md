# ForeverHUD

## 职责
瞄准时在屏幕中心画一个准心。用`AHUD`原生`DrawLine`画四条短线拼成"+",不依赖`UUserWidget`/Widget Blueprint资产,是临时效果。

## 关键设计
- **不再画准星**(2026-12-11)：原来瞄准时在屏幕中心画固定白十字，现在每把武器的HUD界面蓝图自己画准星、弹药和换弹进度(`WeaponMod::hudWidgetPath`，见`UI/WeaponHudWidget.md`)。投掷预览曲线也不在这里画，由`UForeverThrowableComponent`画成带深度测试的世界线段，见`ForeverThrowableComponent.md`。

## 依赖关系
- `AForeverPlayerGameMode`的`HUDClass = AForeverHUD::StaticClass()`。
- 依赖`AForeverCharacter::IsAiming()`/`IsAimingThrow()`。

## 生命值显示（2026-11-17，测试用）

`DrawHUD`在左上角常驻画玩家操控的市民的`生命值: 当前/最大`(`Citizen::GetHealth/GetMaxHealth`)。Pawn被销毁(`HandleCitizenDeath`直接`Destroy`)后变红并标注"已死亡"；坐载具时Pawn是载具，保持最后一次的血量。玩家死亡后的处理(重生/结束)还没做。
