#include "building_residence_low.h"

#include "building_residence_low_furnish.h"

#include "common/utility.h"

#include <cmath>
#include <algorithm>


using namespace std;

namespace {
	// 一套别墅：模板名是 preset_villa_<key>_f<层号>(层号从1起，每层一个模板，各层都不一样)。
	// 模板里所有矩形/导航节点都是楼体范围内的纯比例，楼体多大就跟着缩放到多大(楼体怎么定见Layout())。
	struct VillaSpec {
		const char* key;
		int layers;       // 地上层数(3或4)，没有地下室
		int rooms[4];     // 每层single槽位的个数(客厅是room_villa，其余是room_empty；带车库的，车库是一楼的第0个)
		bool lineStair;   // 楼梯用直跑的Stair_Line，否则用默认的折返楼梯Stair_Return
		bool garage;      // 一楼带车库：车库是一楼第0个single，一楼模板的parkings[0]是车库里唯一的车位
	};

	// 八套别墅，等概率选一套。前四套不带车库，后四套一楼带一个车库(车库门朝街)。设计见building_residence_low.md。
	const VillaSpec kVillas[] = {
		{ "a", 3, { 4, 5, 2, 0 }, false, false }, // L型门廊：后排主楼+伸向街的客厅翼，内角带柱门廊
		{ "b", 3, { 6, 6, 2, 0 }, false, false }, // U型前院：两翼夹着朝街的前院
		{ "c", 3, { 2, 5, 3, 0 }, false, false }, // 悬挑长盒：二楼长盒子两头悬挑，用柱子撑着
		{ "d", 4, { 4, 4, 2, 1 }, false, false }, // T形退台：四层，逐层往后退出露台
		{ "e", 3, { 6, 5, 2, 0 }, false, true }, // 前置车库L型：车库翼伸向街
		{ "f", 3, { 3, 5, 2, 0 }, true, true },  // 横盒悬挑车道：二楼横盒向街悬挑盖住车道，直跑楼梯
		{ "g", 4, { 5, 4, 2, 1 }, false, true }, // U型后院塔楼：四层，两翼围着后院
		{ "h", 3, { 4, 5, 2, 0 }, false, true }, // Z形错位：前后两个盒子错开，二楼书房悬挑
	};
	constexpr int kVillaCount = sizeof(kVillas) / sizeof(kVillas[0]);

	constexpr float kFloorHeight = 0.36f; // 每层3.6m；模板里门窗的竖向尺寸是按这个层高写的
	constexpr float kMaxAspect = 2.f;     // 楼体长边最多是窄边的这么多倍
	constexpr float kSideGap = 0.2f;      // 楼体和地块边线之间留的空隙(2m)，临街那一侧不留
	constexpr float kMetersPerUnit = 10.f; // 地图单位1=10米

	// 这个槽位是不是这套别墅的客厅(每套正好一个)：客厅用room_villa。
	bool IsLivingRoom(char villa, int level, int slot) {
		for (const VillaRoomDef& room : kVillaRooms) {
			if (room.villa == villa && room.level == level && room.slot == slot) return room.kind == VILLA_ROOM_LIVING;
		}
		return false;
	}
	constexpr const char* kComponent = "component_residence";

	// 墙面材质池(Megascans/Building下的素材文件夹名)：每栋别墅从里面随机挑两种不一样的，一种给主体、一种给点缀。
	const char* const kWallMaterials[] = {
		"Thai_Brick_Wall_tgshdjwk", "Red_Brick_Wall_tgzpcj3bw", "Slate_Stone_Wall_vixiefh",
		"Building_Wall_Brick_Yellow_thklcbdk", "Smooth_Concrete_Wall_uhnlfbvn", "Stained_Concrete_Floor_ukfpacjcw",
		"Cracked_Mud_Wall_th5kfeedy", "Roughcast_Wall_ulmkcf3g", "Rough_Painted_Surface_sbzkzsp0",
		"Flaked_Painted_Green_Wall_tkxkafjaw", "Fresh_Wall_Plaster_wi0oadulw",
	};
	constexpr int kWallMaterialCount = sizeof(kWallMaterials) / sizeof(kWallMaterials[0]);
	constexpr const char* kPavementMaterial = "Stained_Concrete_Floor_ukfpacjcw"; // 一楼人行铺地(入户路、门廊、院子)
	constexpr const char* kDrivewayMaterial = "Damaged_Asphalt_vb1jcedg";         // 车库门口的车道
	// 一楼其余的室外地面(模板里的yard)和楼体外的gap用同一种，每栋从这两种里挑一种。
	const char* const kYardMaterials[] = { "Old_Road_pkigU0", "Old_Road_pbjgt0" };
	constexpr int kYardMaterialCount = sizeof(kYardMaterials) / sizeof(kYardMaterials[0]);

	// Megascans/Building下某个素材文件夹里和文件夹同名的材质实例(1K贴图)的软路径。
	std::string MegascansMaterial(const char* folder) {
		return std::string("/Game/3rdParty/Megascans/Building/") + folder + "/" + folder + "." + folder;
	}
	constexpr int kComponentId = 0;
}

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
	// direction对显式占位是真实方向，权重CDF/FillRemainder落地时是-1：-1时从boundaryRoads随机
	// 挑一个有真实边界路的方向回写，行人导航的"outside"端点要靠它找到该连的路，见building_mod.h的Layout()注释。
	if (direction < 0) {
		std::vector<int> candidates;
		for (auto& [dir, road] : boundaryRoads) {
			if (road) candidates.push_back(dir);
		}
		if (!candidates.empty()) {
			direction = candidates[GetRandom(static_cast<int>(candidates.size()))];
		}
	}
	// 偏好方向：长边正对的路(别墅都是面宽大于等于进深)，只有那条边确实有路时才采用。
	int preferredDirection = quad.GetSizeX() > quad.GetSizeY() ? FACE_NORTH + GetRandom(2) : FACE_WEST + GetRandom(2);
	int resolvedDirection = ResolvePreferredDirection(preferredDirection, boundaryRoads);
	if (resolvedDirection >= 0) direction = resolvedDirection;
	const int face = direction >= 0 ? direction : FACE_NORTH;

	// 八套别墅等概率选一套。
	const VillaSpec& villa = kVillas[GetRandom(kVillaCount)];

	// 楼体：先从地块里扣掉除临街那一侧以外三边各kSideGap(相邻两栋别墅的窗不会贴在一起；临街那边不留，入户路/车道直接接到路上)，
	// 剩下的范围里铺满窄边；长边不超过窄边的kMaxAspect倍时也铺满，超过就限制成窄边的kMaxAspect倍并居中。
	// 模板全是楼体范围内的比例，跟着楼体缩放；朝向只决定模板的北边线(车道/入户路的起点)转到哪条边。
	// 地块局部系里西=X小的一侧、北=Y小的一侧(和模板、InversePoint同一套)。
	const float quadX = quad.GetSizeX(), quadY = quad.GetSizeY();
	const float gap = min(kSideGap, min(quadX, quadY) * 0.1f); // 地块小得离谱时别把楼体挤没
	const float gapWest = face == FACE_WEST ? 0.f : gap, gapEast = face == FACE_EAST ? 0.f : gap;
	const float gapNorth = face == FACE_NORTH ? 0.f : gap, gapSouth = face == FACE_SOUTH ? 0.f : gap;
	const float availX = quadX - gapWest - gapEast, availY = quadY - gapNorth - gapSouth;
	const float shortSide = min(availX, availY);
	const float bodyX = min(availX, shortSide * kMaxAspect), bodyY = min(availY, shortSide * kMaxAspect);
	if (quadX > 0.f && quadY > 0.f) {
		footprint = BuildingFootprintSpec{ (gapWest + availX * 0.5f) / quadX, (gapNorth + availY * 0.5f) / quadY, bodyX / quadX, bodyY / quadY };
	}

	basements = 0;
	layers = villa.layers;
	floorHeights.assign(layers, kFloorHeight);

	// 材质(模板里的标签 -> Megascans材质实例)。
	// 墙：每栋随机挑两种不一样的。模板里外墙面只有outside_main/outside_accent两个标签，按体块打(不按房间类型)：
	// 同一个体块从一楼到屋顶露台的栏板、连同撑着它的柱子都是同一个标签，两种标签只在转角处相接，
	// 每套别墅哪块是main哪块是accent见building_residence_low.md。室内墙面(inside_room/stair/garage)不登记，退回默认材质(白墙)。
	const int mainIndex = GetRandom(kWallMaterialCount);
	const int accentIndex = (mainIndex + 1 + GetRandom(kWallMaterialCount - 1)) % kWallMaterialCount;
	const std::string mainMaterial = MegascansMaterial(kWallMaterials[mainIndex]);
	const std::string accentMaterial = MegascansMaterial(kWallMaterials[accentIndex]);
	SetSurfaceMaterial("outside_main", mainMaterial);
	SetSurfaceMaterial("outside_accent", accentMaterial);
	// 一楼室外地面：pavement=人行铺地，driveway=车库门口的车道，yard=楼体范围内其余没盖东西的地面；gap和yard同一种。
	const std::string yardMaterial = MegascansMaterial(kYardMaterials[GetRandom(kYardMaterialCount)]);
	SetSurfaceMaterial("pavement", MegascansMaterial(kPavementMaterial));
	SetSurfaceMaterial("driveway", MegascansMaterial(kDrivewayMaterial));
	SetSurfaceMaterial("yard", yardMaterial);
	gapMaterial = yardMaterial;
	// 还没指定(用默认材质)的标签：地面terrace(楼上露台)/garage(车库地面)，天花板roof(露在外面的屋顶)，以及没带标签的室内地面和天花板。
	// 门洞标签(给以后配门用)：entrance(入户门) / garage(车库门) / terrace(通露台的门) / room(房间门)。
	FloorAssetSpec assets;
	if (villa.lineStair) assets.stairMeshPath = "/Game/Asset/Building/Mesh/Stair_Line.Stair_Line";
	for (int level = 0; level < layers; level++) {
		AssignFloor(level, string("preset_villa_") + villa.key + "_f" + std::to_string(level + 1), face, assets);
		// 每栋只有客厅是room_villa(住宅，容量6，这栋楼住的人都记在它身上)，其余房间(车库也是)还是room_empty，
		// 都挂在同一个component下。哪个槽位是客厅查户型表(building_residence_low_rooms.h)。
		for (int slot = 0; slot < villa.rooms[level]; slot++) {
			AssignRoom(level, slot, IsLivingRoom(villa.key[0], level, slot) ? "room_villa" : "room_empty", kComponent, kComponentId);
		}
	}
	// 车库里只有一个车位：spacing=-1=整个车位矩形(就是车库)算一个，不按宽度切。车行导航在一楼模板里，见building_residence_low.md。
	if (villa.garage) {
		ParkingSlotSpec spec;
		spec.parkingIndex = 0;
		spec.spacing = -1.f;
		spec.categories = { "car" };
		AssignParking(0, 0, spec);
	}

	// 家具：户型固定，由建筑自己摆(不经房间mod)。按户型表里每个房间的用途和矩形比例、乘上楼体的真实尺寸得到房间的真实大小，
	// 再在里面布局，见building_residence_low_furnish.h和building_residence_low.md"家具"。模板系(face 2)的x轴在楼体朝南北时
	// 对着楼体的X边，朝东西时对着Y边；摆出来的位置仍按face 2给，Core按最终朝向换算。
	const bool templateAlongX = (face == FACE_NORTH || face == FACE_SOUTH);
	const float bodyWidthMeters = (templateAlongX ? bodyX : bodyY) * kMetersPerUnit;
	const float bodyDepthMeters = (templateAlongX ? bodyY : bodyX) * kMetersPerUnit;
	for (const villa_furnish::Placed& placed : villa_furnish::FurnishVilla(villa.key[0], bodyWidthMeters, bodyDepthMeters, [](int n) { return GetRandom(n); })) {
		const villa_furnish::Piece& piece = placed.piece;
		BuildingFurnitureSpec spec;
		spec.meshPath = "/Game/Asset/Room/Mesh/" + piece.name + "." + piece.name;
		spec.position = { 0.f, piece.x / kMetersPerUnit, 0.f, piece.y / kMetersPerUnit };
		spec.z = piece.z / kMetersPerUnit;
		spec.yaw = piece.yaw;
		spec.scaleX = spec.scaleY = spec.scaleZ = piece.scale;
		if (piece.name.rfind("Bed_", 0) == 0) {
			// 床和公寓(room_residence)里一样做成固定物品：走近弹"睡觉"，见Resource/Story/fixture_bed.script。
			spec.fixtureType = "bed";
			spec.milestoneNames = { "fixture_bed" };
		}
		AssignFurniture(placed.level, placed.slot, spec);
	}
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
