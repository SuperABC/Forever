#pragma once

#include "common/mod.h"

#include <string>
#include <vector>
// 设计见asset_mod.md。
// 四分类(不动产/载具/独立物体/容器内容物)是同一个mobility字段;"是否为容器"用volume>0表达,与mobility正交。
// Fixture=可摆放的固定物品：能进背包/拿在手上，但只能通过摆放模式放到场景里；落地后不模拟物理。
// 存档里不存这个枚举，但外部mod按数值编译；新值只能加在末尾。
enum class AssetMobility { Estate, Vehicle, Object, Containee, Fixture };

class AssetMod {
public:
	AssetMod() = default;
	virtual ~AssetMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 子类在这里填下面的字段(不在构造函数里),Core创建实例后立刻调一次。
	virtual void SetProperty() {}

	AssetMobility mobility = AssetMobility::Object;
	float weight = 0.f;
	float size = 0.f;
	float volume = 0.f;    // >0 即为容器，可以AddContent
	bool backpack = false; // 能否放进"后背"槽(容器类通常为true)
	bool weapon = false;   // IsWeapon()——能否放进左肩/右肩，也是"左右手拒绝"的判据
	std::string weaponType; // weapon为true时：在肩膀上激活这件资产时装备的WeaponMod id(比如"weapon_pistol")
	// 每件资产能被"使用"的次数：0=不能使用；正数N=用N次后这一件用完(count-1，count到0销毁，比如汉堡=1)；
	// -1=可以无限使用，永远不消耗。使用的效果不在这里，由这件资产自己的脚本响应use_asset事件(milestoneNames)，
	// 比如satisfy_service满足饱食度；没有脚本就只消耗次数不产生效果。
	int usable = 0;
	// 对应的Industry Product类型(如"product_burger"),商店据此查零售价;空=不能在商店买。与Asset自己的id无代码关联。
	std::string productType;
	// IsThrowable():投掷物(手雷/烟雾弹),与weapon正交。
	bool throwable = false;
	// 是否允许同type合并成一堆、以及从一堆里拆出n个。false=每件永远是独立的(count只能1)，
	// 带单件状态(比如武器的弹匣余量)的物品必须设false。默认可堆叠，兼容已有物品mod。
	bool stackable = true;
	// 是否必须双手拿着。true：两手都空才能拿，拿到后leftHand/rightHand指向同一个Asset。
	// 默认可单手，兼容已有物品mod。
	bool twoHanded = false;
	// 是否可悬挂在墙面。默认false；只有mobility=Fixture使用该字段：
	// true时摆放模式命中墙面直接以墙面交点贴墙(不再向下找地面)；普通Object忽略。
	bool hangable = false;
	// 世界里(掉落物/投掷预览)显示的模型：静态网格/骨骼网格/Actor蓝图(见common/mod.md"资产路径规则"),空=Forever层默认Cube占位;
	// animPath=骨骼网格的动画;meshScale为整体缩放。骨骼网格和Actor的物理用一个和包围盒一样大的方块。
	std::string assetPath;
	std::string animPath;
	float meshScale = 1.f;

	// 资产的Script,两者都空=没有脚本也不挂选项触发盒,见asset_mod.md。
	std::string scriptModName;
	std::vector<std::string> milestoneNames;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
