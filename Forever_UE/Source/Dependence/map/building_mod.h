#pragma once

#include "common/mod.h"
#include "map/feature.h"
#include "map/geometry.h"

#include <string>
#include <vector>
#include <unordered_map>
#include <map>
#include <tuple>
#include <utility>


// (component名字, id)分组key的hash函数对象,singles/rows用。
struct BuildingComponentKeyHash {
	size_t operator()(const std::pair<std::string, int>& key) const {
		return std::hash<std::string>()(key.first) ^ (std::hash<int>()(key.second) << 1);
	}
};

// 楼体在Building自身Quad里的位置,全是比例(中心比例0.5=居中)。故意不复用Quad类型,
// 避免把"中心点+尺寸"语义挪用成"比例袋子"。
struct BuildingFootprintSpec {
	float centerRatioX = 0.5f;
	float centerRatioY = 0.5f;
	float sizeRatioX = 1.f;
	float sizeRatioY = 1.f;
};

// 一层楼可配置的渲染资产,留空的字段由Forever层用组件级默认值兜底。
struct FloorAssetSpec {
	std::string wallMaterial;
	std::string floorMaterial;
	std::string ceilingMaterial;
	std::string stairMeshPath;
	// 近处外观(墙/地板/天花板)是否由框架构造,见building_mod.md。
	bool buildShell = true;
	std::string rampMeshPath;
};

// 一层楼的.layout模板、朝向、资产。
struct FloorLayoutSpec {
	std::string templateName;
	int face = FACE_SOUTH;
	FloorAssetSpec assets;
};

// 一台电梯：轿厢(ElevatorCabin)+门口(ElevatorFront)两个实体，各挂一份Script。shaftIndex是每层.layout模板
// "elevators"数组里的下标,假定跨楼层指向同一口井道。
struct ElevatorSpec {
	int shaftIndex = 0;
	int minFloor = 0;  // 人类直觉层号(0=1楼，负数=地下)，含
	int maxFloor = 0;  // 含
	std::string cabinMeshPath; // 留空用组件默认轿厢网格(SM_Cabin_Residence)
	// 轿厢的Script：cabinMilestoneNames非空才创建,见Core/map/cabin.md。
	std::string cabinScriptModName; // 空=脚本没有ScriptMod(逻辑全在里程碑文件里)
	std::vector<std::string> cabinMilestoneNames;
	// 门口的Script：frontMilestoneNames非空才创建,见Core/map/front.md。
	std::string frontScriptModName;
	std::vector<std::string> frontMilestoneNames;
	// 电梯运动参数：巡航速度(地图单位/秒，0.6=6米/秒)和两端缓入/缓出各自的时间(秒)。
	float cabinCruiseSpeed = 0.6f;
	float cabinEaseSeconds = 1.5f;
};

// 把layout里第parkingIndex个停车位矩形沿垂直朝向方向按spacing(地图单位)切成若干车位,
// categories是允许停入的载具种类(VehicleMod::GetCategory()的名字,如"car"/"bus"/"truck"/"plane")。
struct ParkingSlotSpec {
	int parkingIndex = 0;
	float spacing = 0.f;
	std::vector<std::string> categories;
	// true=开局由Traffic::InitStockedVehicles在每个切出的车位里预置一辆车(从categories里随机选种类再选车型，不挂资产)，
	// 用于没有"主人"的载具(机场的飞机、港口的船)；false=车位留给脚本的grant_vehicle(Traffic::GrantVehicle)按市民/组织所有权分配。
	bool stocked = false;
	// true=这个车位不接公路(船位、机位这类):layout里不给它画车行连接,车位节点不进车行导航图,公路上的车开不进来也开不出去。
	// false(默认)=普通停车位,必须经layout的车行连接接进车行图。Core只认这个标记,不认识具体载具种类。
	bool offRoad = false;
};

// AssignRoomTag/ArrangeRowTag的一条请求：在第level层第slot个single/row槽位按tag加权随机挑房间。
// component空=用抽到的房间自己声明的component；acreage只对row有意义。
struct RoomTagSpec {
	int level = 0;
	int slot = 0;
	std::string tag;
	std::string fallbackRoom;
	std::string component;
	int id = 0;
	float acreage = 0.f;
};

// 设计见building_mod.md。
class BuildingMod {
public:
	BuildingMod() = default;
	virtual ~BuildingMod() = default;

	virtual const char* GetType() const = 0;

	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 创建后由工厂调用一次的初始化钩子；需要填公开字段的mod重写它，不在构造函数里赋值。
	virtual void SetProperty() {}
	// 被政府(公有)拥有的概率[0,1],Map::Checkin读取。
	float stateOwnedChance = 0.2f;

	// 落地后由Building::Layout()调用一次;direction是引用参数,语义见building_mod.md。
	virtual void Layout(int& direction, const Quad& quad,
		const std::unordered_map<int, Road*>& boundaryRoads) {}

	// 整张地图生成完后由Map::InitVegetation调用一次,在这里用AddTree*提交树请求。默认不种树。
	virtual void LayoutTrees(const Quad& quad, const std::unordered_map<int, Road*>& boundaryRoads) {}

	// 楼体位置/楼层/LOD材质,在Layout(...)里设置。
	BuildingFootprintSpec footprint;
	int basements = 0;
	int layers = 1;
	// 楼层高度(地图单位),自最深地下室到最高层,长度应为basements+layers,不对由Building::Layout()补默认值。
	std::vector<float> floorHeights;
	// 填充building整块quad与楼体(body)之间空隙的地面材质软路径,空=不填充。空隙是回形环,渲染层用4块cube铺,高度同1楼地面。
	std::string gapMaterial;

	// 这栋楼承载的StationMod id(如"station_bus"),空=非站点建筑,见building_mod.md。
	std::string stationMod;

	// 建筑的Script,milestoneNames非空才创建,见Core/map/map.md"实体脚本"一节。在Layout(...)里设置。
	std::string scriptModName; // 空=脚本没有ScriptMod(逻辑全在里程碑文件里)
	std::vector<std::string> milestoneNames;

	// 长短边朝向偏好的统一落点:preferred是偏好那条边(FACE_WEST/EAST或FACE_NORTH/SOUTH，成对)里随机抽到的一侧。
	// 这一侧在boundaryRoads里有非空路就用它；没有就换同一对的另一侧(preferred^1，同样是长边)；
	// 两侧都没路返回-1，调用方保留原direction(否则outside端点会查不到路)。
	static int ResolvePreferredDirection(int preferred, const std::unordered_map<int, Road*>& boundaryRoads) {
		for (int dir : { preferred, preferred ^ 1 }) {
			auto it = boundaryRoads.find(dir);
			if (it != boundaryRoads.end() && it->second) return dir;
		}
		return -1;
	}

	// level:0=1楼,负数=地下室(-1=地下一层);同一level重复调用覆盖。
	void AssignFloor(int level, const std::string& templateName, int face, FloorAssetSpec assets = {});
	// 所有层(从-basements到layers-1)都用同一个模板+资产。
	void AssignFloors(const std::string& templateName, int face, FloorAssetSpec assets = {});
	// 每层各自一个模板+资产,按最深地下室到最高层排列,长度应为basements+layers。
	void AssignFloors(const std::vector<std::string>& templateNames, int face,
		const std::vector<FloorAssetSpec>& assets = {});

	// 第level层第slot个single槽位实例化成room类型的Room,归入(component,id)分组。
	// 下面三个分配(以及AssignRoomTag/ArrangeRowTag)的component都可以传""：用房间mod自己声明的component(RoomFactory注册的
	// ComponentFunc)，每个Room各自一个实例(id不起作用)；房间没声明component时Core抛ModException。
	void AssignRoom(int level, int slot, const std::string& room, const std::string& component, int id);
	// 第level层第slot个row槽位按目标面积acreage切成若干Room。
	void ArrangeRow(int level, int slot, const std::string& room, float acreage,
		const std::string& component, int id);

	// 同ArrangeRow,但切出的每个Room各自独立一个componentType类型的Component(不共用)。
	void ArrangeRowEach(int level, int slot, const std::string& room, float acreage, const std::string& component);

	// 按tag分配：Core在已启用、声明了这个tag的房间里按权重随机挑一个(RoomFactory::GetTagCandidates)，一个都没有就用
	// fallbackRoom(建筑要把它写进存在依赖；按tag抽到的房间不算依赖)。component非空=归入(component,id)分组，和
	// AssignRoom/ArrangeRow的同key分组共用一个实例；空=用抽到的房间自己声明的component，每间各自一个。见building_mod.md。
	void AssignRoomTag(int level, int slot, const std::string& tag, const std::string& fallbackRoom,
		const std::string& component = "", int id = 0);
	// row版：切出来的每一间各自抽一次。
	void ArrangeRowTag(int level, int slot, const std::string& tag, float acreage, const std::string& fallbackRoom,
		const std::string& component = "", int id = 0);

	// 把第level层第parkingIndex个停车位矩形(layout "parkings")分割出的车位全部归入第slot个single槽位的
	// 房间(通常是room_parking)。spacing是车位最小宽度(地图单位),车位数=floor(矩形边长/spacing),
	// categories见ParkingSlotSpec。同一个房间可以归入多个矩形。
	void AssignParking(int level, int slot, int parkingIndex, float spacing,
		const std::vector<std::string>& categories);
	// 同AssignParking，但直接给完整的ParkingSlotSpec：要指定stocked/offRoad这些标记时用(港口的船位、机场的机位)。
	// spec.spacing=-1=整个矩形一个车位。
	void AssignParking(int level, int slot, const ParkingSlotSpec& spec);

	// 往第level层第slot个single槽位的房间里直接摆一件家具/固定物品(户型固定的建筑自己摆，不经房间mod的Layout)，
	// 位置是楼体局部坐标、按face=2定义，见feature.h的BuildingFurnitureSpec。assetPath为空忽略；槽位上没有房间的那几件被跳过。
	void AssignFurniture(int level, int slot, const BuildingFurnitureSpec& spec);
	// 往同一个房间里摆一件指定AssetMod类型的物品(如床等Fixture)，见feature.h的BuildingAssetSpec。
	void AssignAsset(int level, int slot, const BuildingAssetSpec& spec);

	// 声明一台电梯(轿厢+门口),同一口井可声明多台(楼层范围不能重叠,重叠的后一条被跳过)。
	// cabin*/front*分别是轿厢/门口自己的Script，milestoneNames留空就不建那一份Script。
	void AssignElevator(int shaftIndex, int minFloor, int maxFloor, std::string cabinMeshPath = "",
		std::string cabinScriptModName = "", std::vector<std::string> cabinMilestoneNames = {},
		std::string frontScriptModName = "", std::vector<std::string> frontMilestoneNames = {},
		float cabinCruiseSpeed = 0.6f, float cabinEaseSeconds = 1.5f);

	// 子类还必须实现一组static方法(基类不声明),通过RegisterBuilding注册,见building_mod.md。

	// 供Building::Layout()读取,mod通过上面的Assign*/ArrangeRow写入,不直接操作。
	std::unordered_map<int, FloorLayoutSpec> floors;
	// (component,id) -> [(level, slot, roomType)]，AssignRoom记录的single槽位。
	std::unordered_map<std::pair<std::string, int>, std::vector<std::tuple<int, int, std::string>>,
		BuildingComponentKeyHash> singles;
	// (component,id) -> [(level, slot, roomType, acreage)]，ArrangeRow记录的row槽位。
	std::unordered_map<std::pair<std::string, int>, std::vector<std::tuple<int, int, std::string, float>>,
		BuildingComponentKeyHash> rows;
	// ArrangeRowEach记录的row槽位:(level, slot, roomType, acreage, componentType),每个Room独立Component。
	std::vector<std::tuple<int, int, std::string, float, std::string>> eachRows;
	// AssignRoomTag/ArrangeRowTag记录的按tag分配请求，按调用顺序。
	std::vector<RoomTagSpec> tagSingles;
	std::vector<RoomTagSpec> tagRows;
	// (level, single槽位) -> [车位矩形分割规格],AssignParking记录。
	std::map<std::pair<int, int>, std::vector<ParkingSlotSpec>> parkings;
	// AssignElevator记录的电梯列表。
	std::vector<ElevatorSpec> elevators;
	// (level, single槽位) -> [家具],AssignFurniture记录。
	std::map<std::pair<int, int>, std::vector<BuildingFurnitureSpec>> furniture;
	// (level, single槽位) -> [按AssetMod类型生成的物品],AssignAsset记录。
	std::map<std::pair<int, int>, std::vector<BuildingAssetSpec>> assets;

	// 面的标签->材质实例软路径(如"roof"->"/Game/Asset/Core/Building/Material/RoofGrey.RoofGrey"),在Layout()里用
	// SetSurfaceMaterial填写。墙、地板、天花板的六个面在.layout里各有标签,共用这一张表;没有标签、或标签没登记的面,
	// 退回楼层资产(FloorAssetSpec)/框架默认的白色。Core在Building::ReadFloor实例化每层时把材质抄到每个面上。
	void SetSurfaceMaterial(const std::string& tag, const std::string& materialPath);
	std::unordered_map<std::string, std::string> surfaceMaterials;

	// 窗：.layout里窗洞的标签 -> WindowSpec,在Layout()里填写。没有标签或没登记的窗洞只是洞,见feature.h。
	std::unordered_map<std::string, WindowSpec> windowSpecs;

	// 非single/row元素(目前只有corridor)上的门,tag->DoorSpec,在Layout()里填写,见feature.h/door.h。
	std::unordered_map<std::string, DoorSpec> doorSpecs;

	// 在LayoutTrees里提交树请求(记进trees),参考系见building_mod.md。
	void AddTreeSingle(const PointParams& position, float scale, const std::string& assetPath, const std::string& animPath = "");
	void AddTreeLine(const PointParams& from, const PointParams& to, int num, float scale,
		const std::string& assetPath, const std::string& animPath = "");
	void AddTreeArea(const PointParams& from, const PointParams& to, int num, float scale,
		const std::string& assetPath, const std::string& animPath = "");
	TreeRequests trees;

	// 放一个自定义模型(静态网格/骨骼网格/Actor蓝图),在Layout()里调用,见feature.h的DecorationSpec。
	void AddDecoration(const DecorationSpec& spec);

	// AddDecoration的记录。
	std::vector<DecorationSpec> decorations;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
