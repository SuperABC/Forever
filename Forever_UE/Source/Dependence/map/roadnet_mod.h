#pragma once

#include "common/mod.h"
#include "map/geometry.h"
#include "map/feature.h"
#include "map/transit.h"

#include <string>
#include <vector>
#include <unordered_map>
#include <functional>


// 设计见roadnet_mod.md。
class RoadnetMod {
public:
	RoadnetMod() = default;
	virtual ~RoadnetMod() = default;

	virtual const char* GetType() const = 0;
	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 创建后由工厂调用一次的初始化钩子；需要填公开字段的mod重写它，不在构造函数里赋值。
	virtual void SetProperty() {}
	// 构建路网,结果填进下面externs/intersections/roads/lots。nodeStaticCount是宿主的Node::count,
	// 实现开头必须先Node::SetCount(nodeStaticCount),否则跨DLL的id会冲突。
	// getHeight按地图element单位的连续坐标返回地形高度(含细化高度)。
	// getTerrain返回原始地形名(越界返回空串)；isConstruction返回该element是否可建设(3x3范围内高度一致，即一块平地，
	// 和地形类型、水都无关，越界为false)。它不保证高度是0——抬高的平台也是可建设的，高度用getHeight查；
	// 只想在z=0上建的mod自己加一句判断。放建筑/地块只认isConstruction，不要再拿地形名判断。
	virtual void DistributeRoadnet(int width, int height,
		const std::function<const std::string&(int, int)>& getTerrain,
		const std::function<bool(int, int)>& isConstruction,
		const std::function<std::pair<bool, float>(int, int)>& getWater,
		const std::function<float(float, float)>& getHeight,
		int nodeStaticCount) = 0;

	// 整张地图生成完后由Map::InitVegetation调用一次,hostRoads是Core持有的路网(只读,已带全部开口)。
	// 在这里用AddTree*提交请求。默认不种树。
	virtual void LayoutTrees(const std::vector<Road*>& hostRoads) {}
	// 同LayoutTrees的时机和只读约定,用AddLamp*提交路灯请求(见feature.h的LampRequests)。默认不放灯。
	virtual void LayoutLamps(const std::vector<Road*>& hostRoads) {}

	// 工具方法(非虚):把connection上[t1,t2]这一段包成Quad追加进hatches,挖地形洞用。
	void AddHatch(const Connection* connection, float t1, float t2, float width);

	// 工具方法(非虚):隧道口专用,挖洞并带侧壁;其它挖洞用AddHatch。
	// startWallBottom/endWallBottom：洞的t1端/t2端的端墙底部绝对高度(地图element单位)，默认kNoEndWall=这端不做墙。
	// 端墙从该端头地形最高处一直封到墙底，用来堵住隧道资产房顶和地形之间的空洞。
	void AddTunnelHatch(const Connection* connection, float t1, float t2, float width,
		float startWallBottom = kNoEndWall, float endWallBottom = kNoEndWall);

	// 工具方法(非虚):请求把地形贴合到connection上[t1,t2]的路面高度,立即采样成折线进terrainFits,不保留指针。
	void AddTerrainFit(const Connection* connection, float t1, float t2, float width, float falloff);

	std::vector<Node> externs;
	std::vector<Intersection> intersections;
	std::vector<Road> roads;

	// 每个lot自己登记边界Road映射。边界Road*必须指向this->roads里的元素本身(不能复制),
	// 且登记前roads不能再增长,原因见roadnet_mod.md。
	std::vector<Lot> lots;

	// 路网指定的绿化区(多边形)，mod在DistributeRoadnet里填，宿主(Map::InitGreens)读走，见green_mod.md。
	// links里的road是roads下标(不是指针)，Core按下标翻译成自己的Road*副本。
	struct GreenSite {
		struct Link {
			int edge = 0;   // 多边形第edge条边：points[edge] -> points[(edge+1)%n]
			int road = -1;  // roads下标
		};
		std::vector<float> xy;   // 顶点{x0,y0,x1,y1,...}，地图单位，宿主会规整成有符号面积>0
		std::vector<Link> links;
		std::string modId;       // 指定的green mod id；空=Core按权重随机选。id没注册/没启用时Core也退化成随机
		// 每条边相邻的地块：和顶点等长，第i项=边i(points[i]->points[i+1])挨着的地块在lots里的下标，-1=没有。
		// 可以为空(=都没有)。Core按它把边切成材质段(见green_mod.h的GreenShape::edgeGaps)。
		std::vector<int> lots;
	};
	std::vector<GreenSite> greens;

	// 路网指定的园区/建筑"预设"：当作该mod自己Assign出来的结果，Core在所有mod的Assign之前先按顺序落地(Map::PlacePresets)。
	// lotIndex是lots下标；矩形(x0,x1,y0,y1)在该lot本地坐标系里(原点WEST-NORTH角、x向东、y向南，单位同lot尺寸，lot尺寸已扣四向缩进)，
	// direction=矩形贴靠的那条有路的边(FACE_WEST/EAST/NORTH/SOUTH，指矩形所在子地块的那一侧)。
	// modId是园区还是建筑由Core按Factory查：ZoneFactory认得(已注册且启用)这个id就按园区，否则按建筑；不看id格式。
	struct PlacementPreset {
		int lotIndex = -1;
		std::string modId;
		int direction = 0;
		float x0 = 0.f, x1 = 0.f, y0 = 0.f, y1 = 0.f;
		int outputIndex = -1; // 该预设在.roadnet output.presets里的原下标(解析时丢弃无效项会让presets下标错位，线路环靠它引用预设)
		std::string name;     // 给玩家看的名字(编辑器里给预设起的，如车站名；空=没起)。落成建筑后，挂在这栋建筑上的站点用它当显示名
	};
	std::vector<PlacementPreset> presets;

	// 编辑器手工设计的独立线路(火车铁轨/飞机航线)和线路环，见transit.h；Core原样拷贝，Route mod在--skip时使用。
	TransitData transit;

	// 工具方法(非虚):请求给一段桥(chains里每条链是按行驶顺序首尾相接的Connection，通常是同一座桥拆出的几段Road)放桥墩,
	// 宿主(Roadnet::PlacePiers)按defaultSpacing/minSpacing选位、避开其它道路。链按值拷贝保存。参数含义同RouteMod::AddPier(PierRequest)。
	void AddPier(const std::string& mesh, std::vector<std::vector<Connection>> chains, float defaultSpacing, float minSpacing, float radius);
	std::vector<PierRequest> piers;

	// AddHatch/AddTunnelHatch产出的挖洞标记,宿主(Map::InitRoadnet)转发进Map::AddHatch。
	std::vector<TerrainHatch> hatches;

	// AddTerrainFit产出的请求,宿主按值拷贝走,见Map::ApplyTerrainFits。
	std::vector<TerrainFitRequest> terrainFits;

	// Zone/Building裁剪Lot时自动生成的小路材质路径,留空由Forever层退化用默认材质。
	std::string pathRoadMaterial;

	// 路树/路灯位置是否还要过Map::CanPlaceTree(有水面/有隧道口挖洞的格子不放)：默认true(程序化路网按几何排点，靠它避开河面)；
	// 路网文件(roadnet_file)置false——每条路自己指定放什么就放什么，Core只丢掉出图的点。构造函数里设置。
	bool filterRoadPlants = true;

	// 工具方法(非虚):在LayoutTrees里提交树请求(记进trees),参考系为整张地图,见roadnet_mod.md。
	void AddTreeSingle(const PointParams& position, float scale, const std::string& assetPath, const std::string& animPath = "");
	void AddTreeLine(const PointParams& from, const PointParams& to, int num, float scale,
		const std::string& assetPath, const std::string& animPath = "");
	void AddTreeArea(const PointParams& from, const PointParams& to, int num, float scale,
		const std::string& assetPath, const std::string& animPath = "");
	TreeRequests trees;

	// 工具方法(非虚):在LayoutLamps里提交路灯请求(记进lamps),参考系同树。
	void AddLampSingle(const PointParams& position, float rotationDegrees, const std::string& blueprintPath);
	void AddLampLine(const PointParams& from, const PointParams& to, int num, float rotationDegrees,
		const std::string& blueprintPath);
	void AddLampArea(const PointParams& from, const PointParams& to, int num, float rotationDegrees,
		const std::string& blueprintPath);
	LampRequests lamps;

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}
};
