#pragma once

#include <array>
#include <string>
#include <vector>


// 编辑器(MapEditor"线路"工具)手工设计的独立线路：实体线路(节点+连线)和线路环。
// roadnet mod(roadnet_file)从.roadnet的output.transit读出来放进RoadnetMod::transit，Core原样拷贝一份，
// route mod在`--skip`时通过RouteMod::SetManualTransit拿到它的只读指针，用它代替自己的自动布局，见route_mod.md"手动线路"。
// 全是值类型。注意：route mod只读，不要往里写(跨DLL堆)。
struct TransitData {
	struct Node {
		float x = 0.f, y = 0.f, z = 0.f; // 地图单位(element)，z=该节点高度
		bool isExtern = false;           // 城外连接点(在地图边界上，线路从这里出城/回城)，route mod目前只当普通节点用
	};
	// 连线展开成的一段(和路网output.roads的一条完全同一套，编辑器planPieces+makeControls算好)：
	// 段起点=上一段终点(第一段=from节点)，(x,y,z)=段终点(最后一段=to节点)，controls=3D控制点[x,y,z,权重](0个=平直线，
	// 1个=平的二次曲线，2个=三次)，kind=这一段的类型(hug几乎全平时编辑器会降成ground)。
	struct Piece {
		float x = 0.f, y = 0.f, z = 0.f;
		std::vector<std::array<float, 4>> controls;
		std::string kind = "ground";
	};
	// 一条实体线路：from->to，平面是二次Bezier(hasCtrl=false是直线)；3D形状看pieces(非hug一段扁S，hug按地形每1单位一段)。
	// kind：ground平地 / hug路面贴合地形 / fit地形贴合路面 / mouth隧道口 / tunnel隧道 / bridge桥。route=所属route mod id。
	// 桥：chain/order/reverse=编辑器把经过度数2节点的连续桥归成的链(行进顺序、这一段是否反着画)，chain<0=自成一链；
	// 隧道口：wallFrom/wallTo=这一端连着隧道，要加端墙。都和路网output.roads的同名字段一致。
	struct Conn {
		int from = -1, to = -1;
		bool hasCtrl = false;
		float cx = 0.f, cy = 0.f;
		std::string kind = "ground";
		std::string route;
		std::vector<Piece> pieces;
		int chain = -1, order = 0;
		bool reverse = false;
		bool wallFrom = false, wallTo = false;
	};
	// 线路环上的一项：preset>=0是预设建筑(下标=roadnet output.presets的原下标，stop=是否停靠)，否则node>=0是线路节点(只表示"经过")。
	struct Item {
		int preset = -1;
		bool stop = false;
		int node = -1;
	};
	// 一个闭环：首尾相接。
	// name=给玩家看的线路名(编辑器里起的，空=没起)；vehicles=计划车辆数：0=这条线不投放载具，负数=没填(用route mod自己的默认)。
	struct Loop {
		std::string route;
		std::vector<Item> items;
		std::string name;
		int vehicles = -1;
	};

	// 路网路线(公交)的一个站：贴在路网某条路的某一侧。road=roadnet output.roads的下标(= Map::GetRoads()的下标)，
	// (x,y)=站点在该路中线上的垂足(Core/mod自己投影出沿路的t)，rightSide=沿Start->End的右手边(side0，行车方向Start->End)，
	// station=站点mod id(如station_bus)，由持有该id的StationMod::AssignManualRoads摆放(避开路面开口)。
	struct RoadStop {
		int road = -1;
		float x = 0.f, y = 0.f;
		bool rightSide = true;
		std::string station;
		std::string name; // 给玩家看的站名(编辑器里起的，空=没起，用自动名)
	};
	// 一条公交环线：站依次首尾相接。route=所属route mod id(route_bus)。
	struct RoadLine {
		std::string route;
		std::vector<RoadStop> stops;
		std::string name; // 给玩家看的线路名(空=没起)
	};

	std::vector<Node> nodes;
	std::vector<Conn> conns;
	std::vector<Loop> loops;
	std::vector<RoadLine> roadLines;

	bool Empty() const { return nodes.empty() && conns.empty() && loops.empty() && roadLines.empty(); }
};
