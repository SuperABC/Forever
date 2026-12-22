#include "building_church.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>

using namespace std;

// 成品模型和它的摆位。模型是自己建的(Forever_UE/Tools/Internal/Props/fam_landmark.py)：真实尺寸(1单位=1厘米)，原点在占地矩形
// 正中的地面，大门在北墙——和楼层模板的"朝北"(face=2)约定一致，所以不用转；实际朝向不同时Core会自动旋转(feature.h的DecorationSpec)。
// 资产在Sample迷你UE工程的插件里(Forever_Mod/Sample/UE/Sample/Plugins/Sample/Content/Model)，挂载成/Sample/Model/...。
#define CHURCH_MESH_PATH "/Sample/Model/Mesh/SM_Landmark_Hall.SM_Landmark_Hall"

// 楼体footprint = 模型占地(厘米)：东西24米、南北15米。模板church_hall_fg里的房间和导航节点全是楼体范围内的纯比例。
#define CHURCH_BODY_X 2400.f
#define CHURCH_BODY_Y 1500.f
// 层高：只有一层，盖过屋脊(9.6米)；钟楼(22米)伸出这一层，不算楼层。
#define CHURCH_FLOOR_HEIGHT 1.f
// 1地图单位=10m=1000cm。
#define CHURCH_CM_PER_MAP_UNIT 1000.f
// 模板里single槽位：0=礼拜堂(隔墙以西)，1=办公室(隔墙以东、钟楼下)。
#define CHURCH_TEMPLATE "church_hall_fg"
// 楼体和地块之间空隙的地面：主程序的石板铺地(只按路径引用，运行时由主程序提供)。
#define CHURCH_GAP_MATERIAL "/Game/Asset/Building/Material/Flagstone.Flagstone"

// 柳树：Sample插件自己的树(Forever_UE/Tools/Internal/Props/fam_willow.py，高约9米、冠幅约9米)，只种在教堂自己的地块里。
// 它的材质是插件里另放的一份M_Tree，风的参数读主程序的MPC_Wind(依赖见Forever_Mod/README.md"mod里的树")。
#define CHURCH_WILLOW_MESH_PATH "/Sample/Model/Mesh/SM_Tree_Willow.SM_Tree_Willow"
// 楼体和地块边之间的空隙不到这么宽(地图单位)就不种；种的时候离地块边不超过CHURCH_WILLOW_INSET_MAX。
#define CHURCH_WILLOW_GAP_MIN 0.5f
#define CHURCH_WILLOW_INSET_MAX 0.4f

int ChurchBuilding::count = 0;

ChurchBuilding::ChurchBuilding() : id(count++) {
}

const char* ChurchBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void ChurchBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// FillRemainder落地传进来的是-1，模型朝向要靠direction决定，所以从有真实边界路的方向里随机挑一个回写。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	int face = direction >= 0 ? direction : FACE_NORTH;
	bool axesSwapped = (face == FACE_WEST || face == FACE_EAST);

	// 水平缩放：地块够大就按真实尺寸放，放不下就整体缩小(朝东/西时宽和进深互换)。竖直方向不缩放，层高固定。
	const float lotSizeX = axesSwapped ? quad.GetSizeY() : quad.GetSizeX();
	const float lotSizeY = axesSwapped ? quad.GetSizeX() : quad.GetSizeY();
	float scaleXY = 1.f;
	if (lotSizeX > 0.f) scaleXY = min(scaleXY, lotSizeX * CHURCH_CM_PER_MAP_UNIT / CHURCH_BODY_X);
	if (lotSizeY > 0.f) scaleXY = min(scaleXY, lotSizeY * CHURCH_CM_PER_MAP_UNIT / CHURCH_BODY_Y);

	// 楼体放在地块正中。
	const float northSizeX = CHURCH_BODY_X * scaleXY / CHURCH_CM_PER_MAP_UNIT;
	const float northSizeY = CHURCH_BODY_Y * scaleXY / CHURCH_CM_PER_MAP_UNIT;
	float bodySizeX = axesSwapped ? northSizeY : northSizeX;
	float bodySizeY = axesSwapped ? northSizeX : northSizeY;
	footprint.centerRatioX = 0.5f;
	footprint.centerRatioY = 0.5f;
	footprint.sizeRatioX = quad.GetSizeX() > 0.f ? min(1.f, bodySizeX / quad.GetSizeX()) : 1.f;
	footprint.sizeRatioY = quad.GetSizeY() > 0.f ? min(1.f, bodySizeY / quad.GetSizeY()) : 1.f;
	// 四角的柳树要落在楼体外面：两个方向的空隙取窄的那个，种在空隙正中偏外。
	const float gap = min(quad.GetSizeX() - bodySizeX, quad.GetSizeY() - bodySizeY) * 0.5f;
	treeInset = gap >= CHURCH_WILLOW_GAP_MIN ? min(CHURCH_WILLOW_INSET_MAX, gap * 0.5f) : 0.f;
	gapMaterial = CHURCH_GAP_MATERIAL;

	basements = 0;
	layers = 1;
	floorHeights = { CHURCH_FLOOR_HEIGHT };
	// 墙、地板、屋顶、陈设都在成品模型里，框架不再画这一层的外壳(buildShell=false)；房间和Room碰撞盒照常生成。
	FloorAssetSpec assets;
	assets.buildShell = false;
	AssignFloor(0, CHURCH_TEMPLATE, face, assets);
	AssignRoom(0, 0, "room_church_hall", "component_church", 0);
	AssignRoom(0, 1, "room_church_office", "component_church", 0);

	DecorationSpec spec;
	spec.assetPath = CHURCH_MESH_PATH;
	spec.position = { 0.5f, 0.f, 0.5f, 0.f }; // 模型原点就是楼体中心
	spec.z = 0.f;
	spec.scaleX = spec.scaleY = scaleXY;
	spec.scaleZ = 1.f;
	spec.yaw = 0.f;
	spec.outdoor = true; // 常驻：远处也看得见(钟楼21米高)，不跟近处LOD出现和消失
	AddDecoration(spec);
}

void ChurchBuilding::LayoutTrees(const Quad& quad, const std::unordered_map<int, Road*>& boundaryRoads) {
	if (treeInset <= 0.f) return;
	// 参考系是整块地块、按朝北写(ratio=0/1是西(北)/东(南)边，offset是离边的距离)，Core按建筑朝向旋转。四个角对称，不用管朝向。
	const float d = treeInset;
	AddTreeSingle({ 0.f, d, 0.f, d }, 1.f, CHURCH_WILLOW_MESH_PATH);
	AddTreeSingle({ 1.f, -d, 0.f, d }, 1.f, CHURCH_WILLOW_MESH_PATH);
	AddTreeSingle({ 0.f, d, 1.f, -d }, 1.f, CHURCH_WILLOW_MESH_PATH);
	AddTreeSingle({ 1.f, -d, 1.f, -d }, 1.f, CHURCH_WILLOW_MESH_PATH);
}

void ChurchBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
}

float ChurchBuilding::RandomAcreage() {
	return 1500.f + GetRandom(1000) / 1000.f * 1500.f;
}

float ChurchBuilding::GetAcreageMin() {
	return 1500.f;
}

float ChurchBuilding::GetAcreageMax() {
	return 3000.f;
}

float ChurchBuilding::GetPower(AREA_TYPE area) {
	// 低密度商业区里偶尔出现一座(主程序的低密度商业建筑权重是1)。
	if (area == AREA_COMMERCE_LOW) {
		return 0.15f;
	}
	return 0.f;
}
