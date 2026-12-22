# ForeverCharacterAnimInstance

人物动画蓝图 `ABP_Unarmed` 的 C++ 父类(2026-12-22)。动画图照常算完姿势(含脚部 IK)以后，在 C++ 里对结果再做统一的修正，不用改动画图本身，对所有角色、所有动画都生效。

## 现在做的修正

- **两腿收窄 `legAdduction`**(度，默认 4)：Mannequin 的走路、待机动画两脚分得比较开。两条大腿各绕髋关节、在正面看的平面里往身体中线转这么多度，小腿跟着走，脚掌再转回原来的朝向(脚底仍然贴地)。每度大约让一只脚往里挪 1.5 厘米。0 = 不修正。可以在 `ABP_Unarmed` 的类默认值里改。

## 做法

- `FForeverCharacterAnimInstanceProxy::Evaluate_WithRoot`：先调 `EvaluateAnimationNode_WithRoot` 让动画图出姿势，再转成组件空间改骨骼，转回局部空间，返回 true。骨骼按名字找(`thigh_l/r`、`foot_l/r`)，找不到就跳过。
- 参数在 `PreUpdate`(游戏线程)从动画实例拷到代理里，工作线程只读代理。
- 父类是用 `Tools/Internal/Human/reparent_anim_blueprint.py` 无界面换的(只需跑一次)。

以后"骨骼随年龄缩放"这类逻辑也可以加在这里(见 `Tools/Internal/Human/README.md`"留给逻辑的接口")。
