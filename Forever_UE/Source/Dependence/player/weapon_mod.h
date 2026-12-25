#pragma once

#include "common/mod.h"

#include <string>
#include <vector>

class RequestHandle;

// 开火方式:决定Forever层的UForeverWeaponComponent开火时走哪条结算路径(射线/拍照/...)。
// 后续火箭筒等发射物武器的表现不靠FireMode：它们的开火事件照常发给武器脚本，脚本放蓝图Actor，见weapon_mod.md。
enum class FireMode {
	Hitscan = 0,	// 摄像机射线瞬间命中判定：每颗弹丸向武器脚本发一个weapon_fire事件，特效和伤害由脚本的Change完成
	Custom = 1,		// 自定义(相机等):开火后调WeaponMod::OnFire,由mod自己通过RequestHandle向Core发请求,不走射线;仍会向武器脚本发weapon_fire事件
	Launch = 2,		// 发射弹体(火箭筒等):流程和Hitscan完全一样(射线、weapon_fire事件)，但射线只用来算瞄准点、不算子弹——
					// 主程序不拿它做任何结算(现在指：射线打中窗不会把窗打碎)。伤害由脚本放出去的弹体自己结算
};

// 设计见weapon_mod.md:纯数据描述,开火/命中判定在Forever层的UForeverWeaponComponent里。
class WeaponMod {
public:
	WeaponMod() = default;
	virtual ~WeaponMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 子类在这里填下面的字段(不在构造函数里),由Core层Weapon::Weapon()创建实例后立刻调一次。
	virtual void SetProperty() {}

	// ---- 脚本 ----
	// 空=无自定义ScriptMod;和milestoneNames都空则武器没有Script(Weapon::GetScript()==nullptr，开火事件不发)，见MakeScript。
	// 开火后的表现(特效)和伤害全由这个脚本响应weapon_fire事件完成。
	std::string scriptModName;
	std::vector<std::string> milestoneNames;

	// ---- 资产引用 ----
	// 武器模型：静态网格/骨骼网格/Actor蓝图(见common/mod.md"资产路径规则");留空=没有模型(判定逻辑不受影响)。animPath=骨骼网格的动画。
	std::string assetPath;
	std::string animPath;

	// ---- 挂载 ----
	// 预留字段，目前没有读取方；挂载位置由attachOffset/backOffset/anchorOffset决定。
	std::string gripSocketName;

	// 瞄准锚点微调:在Core基础位置(weapon.cpp的kAimBase*)上的偏移,角色本地坐标,cm,X前/Y右/Z上。
	float attachOffsetX = 0.f;
	float attachOffsetY = 0.f;
	float attachOffsetZ = 0.f;

	// ---- 模型和锚点:两个锚点都是枪托(模型原点,+X朝前) ----
	float modelScale = 1.f;

	// "枪托"锚点在模型坐标系里的位置(缩放后,cm,X前/Y右/Z上),默认0=模型原点。
	float anchorOffsetX = 0.f;
	float anchorOffsetY = 0.f;
	float anchorOffsetZ = 0.f;

	// 枪口在模型坐标系里的位置(同anchorOffset坐标系),开火弹道debugLine从这里画出。
	float muzzleOffsetX = 0.f;
	float muzzleOffsetY = 0.f;
	float muzzleOffsetZ = 0.f;

	// 背枪锚点微调:在Core基础位置(weapon.cpp的kBackBase*)上的偏移,相对背枪骨骼,写右肩位置,左肩自动Y取反。
	float backOffsetX = 0.f;
	float backOffsetY = 0.f;
	float backOffsetZ = 0.f;

	// ---- 射击参数 ----
	FireMode fireMode = FireMode::Hitscan;
	float fireRate = 0.15f;        // 两次开火最小间隔，秒
	bool fullAuto = false;         // false=每次按键最多打一发，true=按住连发
	float maxRange = 5000.f;       // UE单位(cm)
	float baseSpread = 1.5f;       // 散射半角，度——命中方向在瞄准方向为轴的这个半角圆锥内随机(0=没有散射)

	int pelletCount = 1;           // 一次开火射出的弹丸数(霰弹枪>1)，每颗弹丸独立散射、各发一次weapon_fire事件

	// ---- 弹药 ----
	// magazineCapacity=0表示这把武器不用弹药(相机):不扣子弹、不换弹、不显示弹药数。
	int magazineCapacity = 12;
	float reloadDuration = 1.5f;   // 秒

	// 换弹时从Player背包按此type扣备弹(Player::ConsumeByType)。
	std::string ammoType;

	// ---- 后坐力:每次开火瞬间在范围内随机踢视角,不自动回正,见weapon_mod.md ----
	float recoilPitchMin = 0.3f;   // 每次开火向上踢的角度范围(度,UE约定Pitch +Up,两个值都为正才保证只往上踢)
	float recoilPitchMax = 0.5f;
	float recoilYawMin = -0.25f;   // 左右踢动范围(度,负=向左)
	float recoilYawMax = 0.25f;

	// ---- 界面/镜头(2026-12-11) ----
	// 武器的HUD界面蓝图(UE资产路径，父类须是UWeaponHudWidget，可以不带"_C")：玩家操控的角色装备这把武器时显示，卸下/切换/下车时关掉。
	// 准星、弹药、换弹进度都由这个蓝图自己画，空串=没有HUD。见weapon_mod.md"HUD"。
	std::string hudWidgetPath;
	// 瞄准时镜头的视野角(度)，0=不变；狙击枪设小值放大视野，转视角灵敏度按视野比例同步变慢。
	float aimFov = 0.f;

	// fireMode==Custom的武器每次开火(通过瞄准/冷却/弹药闸门之后)调一次:mod在这里通过post向Core发请求
	// (比如相机发Post "screen capture"请求截屏),默认什么都不做。request只在这次调用期间有效,不要保存。
	virtual void OnFire(RequestHandle* request) {}

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
