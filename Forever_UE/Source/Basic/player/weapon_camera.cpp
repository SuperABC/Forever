#include "weapon_camera.h"

#include "common/handle.h"
#include "common/json.h"

using namespace std;

int CameraWeapon::count = 0;

CameraWeapon::CameraWeapon(const std::string& args) : id(count++), extraScripts(ModArgs(args).GetList("script")) {
}

const char* CameraWeapon::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void CameraWeapon::SetProperty() {
	milestoneNames = extraScripts; // 本身没有脚本，只有--script追加的
	// 相机：不用弹药(magazineCapacity=0)、没有伤害/散射/后坐力，开火走Custom：OnFire里向Core发Post "screen capture"请求截屏。
	fireMode = FireMode::Custom;
	fireRate = 1.f;      // 两次拍照最小间隔
	fullAuto = false;
	maxRange = 0.f;
	baseSpread = 0.f;
	magazineCapacity = 0;
	reloadDuration = 0.f;
	recoilPitchMin = 0.f;
	recoilPitchMax = 0.f;
	recoilYawMin = 0.f;
	recoilYawMax = 0.f;

	// 非"_C"结尾=单个StaticMesh；镜头已在模型里朝+X。
	firstPersonMeshPath = "/Game/Asset/Weapon/Mesh/SM_Weapon_Camera.SM_Weapon_Camera";

	// 模型是真实尺寸，不缩放；挂载偏移是按新模型算的，没在游戏里调过。
	modelScale = 1.f;
	attachOffsetX = -7.f;
	attachOffsetZ = -0.4f;
	backOffsetX = -5.6f;
	backOffsetY = -5.6f;
	backOffsetZ = -6.9f;
	// 武器HUD(准星/弹药/换弹进度)，Tools/Internal/make_weapon_huds.py生成，见UI/WeaponHudWidget.md。
	hudWidgetPath = "/Game/Blueprint/UI/Weapon/WBP_CameraHud";
}

void CameraWeapon::OnFire(RequestHandle* request) {
	if (!request) return;

	// 截屏由Core转给UE层执行(Core看不到UE)，文件名前缀交给UE层拼时间戳存放。
	JsonValue params(DATA_OBJECT);
	params["name"] = "photo";
	request->Post("screen capture", params);
}
