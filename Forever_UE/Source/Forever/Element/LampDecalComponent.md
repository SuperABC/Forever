# LampDecalComponent.h / LampDecalComponent.cpp

## 职责

`ULampDecalComponent`(继承`UDecalComponent`)：灯的**光斑Decal**，远处代替真实光源。可选组件，哪个灯蓝图需要就添加。

## 关键设计

- **不写死朝向**：灯不全是路灯，方向/位置/大小用组件自己的Transform和`DecalSize`，路灯朝下，墙灯可以侧向，一盏灯可以加多个。淡出沿用`UDecalComponent`自带的`FadeScreenSize`。
- **由`ALampElement`驱动**：`SetLampActive(active, brightness)`——`SetVisibility(active)`；显示时用懒创建的动态材质实例(`CreateDynamicMaterialInstance`)把`intensityScale * brightness`写进材质参数`intensityParameterName`(默认`Brightness`)。
  没选光斑材质时`CreateDynamicMaterialInstance`返回空，直接跳过，不报错。
- **路灯的光斑材质`/Game/Asset/Core/Roadnet/Lamp/M_LampDecal`由`Tools/Internal/Props/make_lamp_actor.py`建**(2026-12-18：原来的在已删的第三方目录里，贴花材质变成空的，引擎画出一块块方形默认贴花)：贴花域、半透明，只写发光，按贴花UV算圆形渐隐、暖黄、峰值约3尼特×`Brightness`。其它灯的光斑材质要求同下。
- **光斑材质的要求**：材质域Deferred Decal，混合模式Translucent/Additive，径向渐变贴图(中心亮、边缘透明)×颜色×`Brightness`标量参数，输出到Emissive和Opacity。

## 依赖关系

- 依赖：UE `UDecalComponent`。
- 被谁依赖：`Element/LampElement`(`RefreshLampEffects`)。
