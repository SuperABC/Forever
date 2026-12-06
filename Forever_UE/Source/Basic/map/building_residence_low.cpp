#include "building_residence_low.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>

// Mohar模型参数，拷贝自building_mohar.cpp：调Mohar的摆位/层高时两边一起改。
// Mohar模型和它的摆位：Z是离地高度(地图单位)；缩放是资产原尺寸的倍数(资产单位×缩放=厘米)；YAW是度，
// 按face=2(朝北)定义——实际朝向不同时Core会自动旋转，见feature.h的DecorationSpec。
#define MOHAR_MESH_PATH "/Game/3rdParty/Mohar/StaticMeshes/mohar.mohar"
#define MOHAR_Z 0.f

// xy缩放自适应：让楼体(MOHAR_BODY_*，就是z=0处的底座)正好放得进建筑quad，取两个方向里较小的那个，
// 再用MAX封顶(地块够大时保持这个大小，不跟着地块放大)。z缩放固定，层高跟它走。
#define MOHAR_SCALE_XY_MAX 0.06f
#define MOHAR_SCALE_Z 0.04f

// 模型初始旋转：资产自身的大门朝向和楼层模板的约定差90度，逆时针转90度(俯视)之后，朝北(face=2)
// 时模型大门也朝北，和模板一致。UE的正yaw俯视是顺时针，所以逆时针90度是-90。
#define MOHAR_YAW -90.f

// 楼体footprint(资产单位，从导出的FBX量的)，按"朝北"(face=2，模板原样)定义、相对模型原点：+X是东、
// +Y是南(大门在北墙)。模型转了MOHAR_YAW之后：朝北X = 资产y，朝北Y = -资产x。其余朝向按InversePoint
// 同一套旋转换算，和模型、楼层模板一起转。
// 范围 = z=0处的底座(资产x -28390~29612，y -30760~27441)，和底座严格对齐：gap铺在楼体矩形外面，
// 楼体比底座大的话两者之间会空出一圈既没有gap也没有底座的地方。南侧阳台/屋顶露台和北侧楼梯平台
// 悬挑出底座最多57cm(0.06缩放)，比角色胶囊体的半径大不了多少，站到栏杆边也不会完全离开楼体的检测盒。
// 这也是四个layout模板的0~1范围(模板里的房间和导航节点全是纯比例，xy缩放怎么变都贴合)。
#define MOHAR_BODY_WEST -30760.f
#define MOHAR_BODY_EAST 27441.f
#define MOHAR_BODY_NORTH -29612.f
#define MOHAR_BODY_SOUTH 28390.f

// 层间分界线的高度(资产单位，z=0是模型底座所在的地面)：取在楼板厚度的正中间。
// 二楼楼板13000~13600，三楼楼板23800~24400，屋顶露台的楼板33400~34000；
// 四楼(屋顶露台)的顶 = 屋脊最高处46760再高1m(z缩放0.04时1m=2500)。
#define MOHAR_FLOOR2_Z 13300.f
#define MOHAR_FLOOR3_Z 24100.f
#define MOHAR_FLOOR4_Z 33700.f
#define MOHAR_TOP_Z 49260.f

// 1地图单位=10m=1000cm。
#define MOHAR_CM_PER_MAP_UNIT 1000.f

// 一楼fg1、二楼fu2、三楼fu3、四楼(屋顶露台)fu4，各层模板独立；ROOMS是模板里single槽位的个数(每个都是room_empty)。
// 模板由Tools之外的一次性脚本按模型实测生成(房间分界在墙中线上，行人导航沿模型里真正走得通的路线)：
// fg1 = 主厅、翼；fu2 = 主厅、翼、露台；fu3 = 西侧三间、东侧两间、东露台、北露台；fu4 = 屋顶露台。
// 门廊、走廊、南廊、楼梯间这些过道不是房间，在模板里是corridor(只占位，没有Room和触发盒)。详见building_mohar.md。
#define MOHAR_FLOOR_COUNT 4
#define MOHAR_FLOOR1_TEMPLATE "3rdparty_mohar_fg1"
#define MOHAR_FLOOR2_TEMPLATE "3rdparty_mohar_fu2"
#define MOHAR_FLOOR3_TEMPLATE "3rdparty_mohar_fu3"
#define MOHAR_FLOOR4_TEMPLATE "3rdparty_mohar_fu4"
#define MOHAR_FLOOR1_ROOMS 2
#define MOHAR_FLOOR2_ROOMS 3
#define MOHAR_FLOOR3_ROOMS 7
#define MOHAR_FLOOR4_ROOMS 1

// 每层要不要由框架构造墙壁/地板/天花板(FloorAssetSpec::buildShell)：成品模型已经包含这些，四层
// 都关掉；房间/Room碰撞盒照常生成。核对某一层的房间范围时把那一层临时改成true就能看到框架画的楼层。
#define MOHAR_FLOOR1_BUILD_SHELL false
#define MOHAR_FLOOR2_BUILD_SHELL false
#define MOHAR_FLOOR3_BUILD_SHELL false
#define MOHAR_FLOOR4_BUILD_SHELL false

// 楼体和地块之间空隙的地面材质：从模型底座顶面的铺石贴图裁出来的(BasicAlign材质实例)，见building_mohar.md。
#define MOHAR_GAP_MATERIAL "/Game/3rdParty/Mohar/Materials/MoharBase.MoharBase"



using namespace std;

int ResidenceLowBuilding::count = 0;

ResidenceLowBuilding::ResidenceLowBuilding() : id(count++) {
}

const char* ResidenceLowBuilding::GetName() {
	name = string(GetType()) + std::to_string(id);
	return name.data();
}

void ResidenceLowBuilding::Layout(int& direction, const Quad& quad,
	const std::unordered_map<int, Road*>& boundaryRoads) {
	// 挂示例脚本entity_event(进出事件只发给这个实体自己的Script)，见Resource/Story/entity_event.script。
	milestoneNames = { "entity_event" };
	// 固定用Mohar独栋模型，下面整段拷贝自building_mohar.cpp(Basic里各mod各自一份拷贝，不互相include)。
	// 和ResidenceBuilding一样：FillRemainder落地传进来的是-1，模型朝向要靠direction决定，
	// 所以从有真实边界路的方向里随机挑一个回写。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}

	// 各层用3rdparty_mohar_fg1/fu2/fu3/fu4模板拟合模型里的房间；楼体外观由下面的成品模型提供，每层的
	// buildShell控制框架要不要再构造近处的墙壁/地板/天花板(远处方块照常画)，见MOHAR_FLOOR*_BUILD_SHELL。
	int face = direction >= 0 ? direction : FACE_NORTH;
	bool axesSwapped = (face == FACE_WEST || face == FACE_EAST);

	// xy缩放：地块在朝北坐标系里的宽/进深(朝东/西时互换)除以楼体的宽/进深，取小的，再封顶。
	const float lotSizeX = axesSwapped ? quad.GetSizeY() : quad.GetSizeX();
	const float lotSizeY = axesSwapped ? quad.GetSizeX() : quad.GetSizeY();
	const float bodyUnitsX = MOHAR_BODY_EAST - MOHAR_BODY_WEST;
	const float bodyUnitsY = MOHAR_BODY_SOUTH - MOHAR_BODY_NORTH;
	float scaleXY = MOHAR_SCALE_XY_MAX;
	if (lotSizeX > 0.f) scaleXY = min(scaleXY, lotSizeX * MOHAR_CM_PER_MAP_UNIT / bodyUnitsX);
	if (lotSizeY > 0.f) scaleXY = min(scaleXY, lotSizeY * MOHAR_CM_PER_MAP_UNIT / bodyUnitsY);
	const float unitXY = scaleXY / MOHAR_CM_PER_MAP_UNIT; // 资产单位 -> 地图单位(水平)

	// 楼体放在地块正中，尺寸在朝东/西时宽和进深互换。
	const float northSizeX = bodyUnitsX * unitXY;
	const float northSizeY = bodyUnitsY * unitXY;
	float bodySizeX = axesSwapped ? northSizeY : northSizeX;
	float bodySizeY = axesSwapped ? northSizeX : northSizeY;
	footprint.centerRatioX = 0.5f;
	footprint.centerRatioY = 0.5f;
	footprint.sizeRatioX = quad.GetSizeX() > 0.f ? min(1.f, bodySizeX / quad.GetSizeX()) : 1.f;
	footprint.sizeRatioY = quad.GetSizeY() > 0.f ? min(1.f, bodySizeY / quad.GetSizeY()) : 1.f;
	gapMaterial = MOHAR_GAP_MATERIAL;

	basements = 0;
	layers = MOHAR_FLOOR_COUNT;
	// 层高：层间分界线落在模型楼板的厚度中间(z缩放固定，不跟xy缩放变)；四楼一直盖到屋脊上方1m。
	const float unitZ = MOHAR_SCALE_Z / MOHAR_CM_PER_MAP_UNIT; // 资产单位 -> 地图单位(竖直)
	floorHeights = { MOHAR_Z + MOHAR_FLOOR2_Z * unitZ, (MOHAR_FLOOR3_Z - MOHAR_FLOOR2_Z) * unitZ,
		(MOHAR_FLOOR4_Z - MOHAR_FLOOR3_Z) * unitZ, (MOHAR_TOP_Z - MOHAR_FLOOR4_Z) * unitZ };
	// 各层的房间挂在同一个component下(一栋独栋住宅)。房间全是room_empty：模型里已经有自己的陈设，
	// 不让room_residence再摆家具；房间只用来划分范围(触发盒)和当行人导航的终点。
	const char* floorTemplates[MOHAR_FLOOR_COUNT] = { MOHAR_FLOOR1_TEMPLATE, MOHAR_FLOOR2_TEMPLATE,
		MOHAR_FLOOR3_TEMPLATE, MOHAR_FLOOR4_TEMPLATE };
	const bool floorBuildShell[MOHAR_FLOOR_COUNT] = { MOHAR_FLOOR1_BUILD_SHELL, MOHAR_FLOOR2_BUILD_SHELL,
		MOHAR_FLOOR3_BUILD_SHELL, MOHAR_FLOOR4_BUILD_SHELL };
	const int floorRooms[MOHAR_FLOOR_COUNT] = { MOHAR_FLOOR1_ROOMS, MOHAR_FLOOR2_ROOMS, MOHAR_FLOOR3_ROOMS,
		MOHAR_FLOOR4_ROOMS };
	for (int level = 0; level < MOHAR_FLOOR_COUNT; level++) {
		FloorAssetSpec assets;
		assets.buildShell = floorBuildShell[level];
		AssignFloor(level, floorTemplates[level], face, assets);
		for (int slot = 0; slot < floorRooms[level]; slot++) {
			AssignRoom(level, slot, "room_empty", "component_residence", 0);
		}
	}

	DecorationSpec spec;
	spec.meshPath = MOHAR_MESH_PATH;
	// 模型位置是相对楼体中心的：模型原点相对楼体中心是-(楼体中心相对模型原点)，InversePoint按朝向旋转这个offset。
	const float bodyCenterX = (MOHAR_BODY_WEST + MOHAR_BODY_EAST) * 0.5f * unitXY;
	const float bodyCenterY = (MOHAR_BODY_NORTH + MOHAR_BODY_SOUTH) * 0.5f * unitXY;
	spec.position = { 0.5f, -bodyCenterX, 0.5f, -bodyCenterY };
	spec.z = MOHAR_Z;
	spec.scaleX = spec.scaleY = scaleXY;
	spec.scaleZ = MOHAR_SCALE_Z;
	spec.yaw = MOHAR_YAW;
	AddDecoration(spec);
}

void ResidenceLowBuilding::Assign(const vector<Lot*>& lots, PlacementEmitFunc emit, void* context) {
	// 不用显式占位。
}

float ResidenceLowBuilding::RandomAcreage() {
	return 2000.f * (1.f + GetRandom(1000) / 1000.f);
}

float ResidenceLowBuilding::GetAcreageMin() {
	return 2000.f;
}

float ResidenceLowBuilding::GetAcreageMax() {
	return 4000.f;
}

float ResidenceLowBuilding::GetPower(AREA_TYPE area) {
	// 只在住宅低密度分区上有权重，和其余类型的分区互斥，见building_residence_low.md。
	if (area == AREA_RESIDENCE_LOW) {
		return 1.f;
	}
	return 0.f;
}
