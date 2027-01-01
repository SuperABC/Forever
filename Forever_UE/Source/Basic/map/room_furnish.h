#pragma once

// 公共房间(店铺、办公、仓库、车站、屋顶……)共用的家具布局库，设计见room_furnish.md。
// 住宅不用它(room_flat.cpp、building_residence_low_furnish.h各有自己的户型算法)。

#include "map/room_mod.h"
#include "map/geometry.h"

#include <string>
#include <vector>

namespace furnish {
	// 家具整体放大倍数，和住宅的ROOM_FURNITURE_SCALE一致(游戏多是第三视角，原尺寸显得小)。
	inline constexpr float kScale = 1.5f;
	// 天花板底面离地板面的高度 = 层高H - kCeilingGap：家具z从地板面量(地板板厚0.19米)，天花板顶板底面又在层高-0.19米。
	// 吸顶的东西摆在 H-kCeilingGap-件高；挂件顶部不许超过这里，否则会埋进顶板。
	inline constexpr float kCeilingGap = 2.f * (MapGeometry::kSlabThickness * MapGeometry::kMapUnitCm / 100.f - MapGeometry::kSlabWorldShiftCm / 100.f);

	// "门朝向坐标系"里的四面墙：主门在Near墙(y=0)，Far是对面墙(y=D)，Left是x=0，Right是x=W。
	enum class Wall { Near, Far, Left, Right };

	struct Rect {
		float x0 = 0.f, x1 = 0.f, y0 = 0.f, y1 = 0.f;
		float W() const { return x1 - x0; }
		float H() const { return y1 - y0; }
		bool Overlaps(const Rect& o, float eps = 0.01f) const { return x0 < o.x1 - eps && o.x0 < x1 - eps && y0 < o.y1 - eps && o.y0 < y1 - eps; }
		Rect Grown(float m) const { return { x0 - m, x1 + m, y0 - m, y1 + m }; }
	};

	// 布局器：全部按"门朝向坐标系"的真实米数写，不用管房间朝哪。x沿主门那面墙，y从主门往里。
	// yaw(度)：0=正面朝里(+y)，180=正面朝主门，-90=朝+x，90=朝-x。摆不下的件直接跳过，返回false/0。
	class Planner {
	public:
		explicit Planner(const RoomLayoutInfo& info, float scale = kScale);

		float W = 0.f, D = 0.f, H = 0.f; // 房间宽(沿主门墙)、深、层高
		float S = 1.f;                   // 家具放大倍数
		bool openAir = false;            // 露天：不限高

		// 家具放大后的尺寸(米)：Wide=左右宽，Deep=前后深，Tall=高。名字不在尺寸表里返回0。
		float Wide(const std::string& name) const;
		float Deep(const std::string& name) const;
		float Tall(const std::string& name) const;

		// 落地摆一件，(x,y)=中心。accessory=配套件(椅子)：可以进房间中心和门到中心的通道。
		bool Put(const std::string& name, float x, float y, int yaw, bool accessory = false, float z = 0.f);
		// 背贴某面墙，along=沿墙的中心位置，off=离墙再多留多少。
		bool Against(Wall wall, const std::string& name, float along, float off = 0.f, float z = 0.f);
		// 从墙的from到to依次靠墙摆names(循环取)，件间隔gap，最多count件(0=不限)。挡住就往后挪。返回摆了几件。
		int Line(Wall wall, const std::vector<std::string>& names, float from, float to, float gap = 0.05f, int count = 0);
		// 在给的几面墙上随机找一个位置摆一件(从角落往中间试)。返回是否摆下；out*非空时给出位置。
		bool Any(const std::vector<Wall>& walls, const std::string& name, Wall* outWall = nullptr, float* outAlong = nullptr);
		// 墙角：在四个角里挑一个摆(绿植、垃圾桶、柜式空调)。
		bool Corner(const std::string& name);
		// 挂墙/吊顶的东西(不占地)：z=离地高度。只检查不出房间、不和别的高处件重叠、不挡窗和门洞。
		bool Hang(Wall wall, const std::string& name, float along, float z);
		// 在一面墙上找位置挂，fractions是依次试的位置比例。
		bool HangAny(const std::vector<Wall>& walls, const std::string& name, float z);
		bool HangAt(const std::string& name, float x, float y, int yaw, float z, float scale = 1.f); // scale：在统一放大倍数之外再放大

		// 夜里自动亮的灯(Lamp_开头的四种，见room_furnish.md"灯")：一间只挂一盏，在天花板中间；面积超过1000㎡或长边超过短边2倍的挂两盏，沿长边排。
		// 灯随它负责的面积放大(1~2倍)，光强和照射范围跟着变大。要在别的家具都摆完之后调用，露天房间不挂。返回几盏。
		int HangLamps(const std::string& name);
		// 公共房间的默认灯：高大空间挂工矿吊灯，普通层高挂办公灯盘。
		int HangHallLamps() { return HangLamps(H > 6.5f ? "Lamp_Pendant" : "Lamp_Office"); }
		// 天花板上按nx×ny格挂，每格一盏，挂在离格子中心最近、不在楼梯/坡道/电梯/车位上方、又不碰别的东西的地方，找不到就不挂。
		int HangGrid(const std::string& name, int nx, int ny, float scale = 1.f);

		// 在area里按行列摆满：一件占(cellX, cellY)，行列间隔gapX/gapY，整体居中。names循环取。返回件数。
		int Grid(const Rect& area, const std::vector<std::string>& names, int yaw, float gapX, float gapY, int maxCount = 0);
		// 桌子+椅子：桌子摆在(x,y)，长边两侧各perSide把椅子，ends=两头也放。桌子摆不下就什么都不放。
		bool Table(const std::string& table, const std::vector<std::string>& chairs, float x, float y, int yaw, int perSide, bool ends = false);
		// 同Table，但自己找位置：从墙角往中间扫，横竖两种朝向都试，perSide放不下就减少椅子。
		bool TableAny(const std::string& table, const std::vector<std::string>& chairs, int perSide);
		// 靠墙一件+它前面一件(镜台+理发椅、工作台+椅子)，前面那件面朝墙。两件都放得下才放。
		bool Pair(Wall wall, const std::string& back, const std::string& front, float along, float gap = 0.05f);
		// 在area里随机找地方摆，最多试tries次，摆够count件为止。yaws=可选朝向。
		int Scatter(const Rect& area, const std::vector<std::string>& names, int count, const std::vector<int>& yaws, int tries = 40);

		// 留空：额外的禁放区/通道。
		void Keep(const Rect& area) { keep.push_back(area); }
		void KeepPath(float x0, float y0, float x1, float y1, float halfWidth = 0.7f);
		bool Free(const Rect& area, bool accessory = false) const; // 这块地能不能放东西
		const std::vector<Rect>& Blocked() const { return blocked; } // 楼梯/电梯/坡道/车位(RoomLayoutInfo::blocked)
		const std::vector<Rect>& Doors() const { return doorRects; } // 每扇门贴墙的门洞(厚度0)
		bool HasWindow(Wall wall) const;

		// 窗前也允许摆矮东西：高过窗台的才不许挡窗。
		bool lowUnderWindow = true;
		// 公寓：家具由room_flat自己的算法摆好，登记进来只用来避让，再用这个库挂墙上的东西(空调、画、窗帘)。
		void Occupy(const FurnitureSpec& spec);
		float hangMargin = 0.15f; // 挂件离门窗洞边至少这么远
		// 每扇窗两侧各挂一片窗帘(不挡窗)。
		void Curtains();

		// 把结果交给房间mod(RoomMod::AddFurniture)。
		void Commit(RoomMod& mod) const;
		size_t Count() const { return out.size(); }

	private:
		struct Opening { Wall wall; float a0, a1, z0, z1; };
		struct Piece { std::string name; float x, y, z; int yaw; float scale = 1.f; };
		int base = 0;                        // 门朝向坐标系相对房间局部系(u,v)转了几个90度，见.cpp
		float roomU = 0.f, roomV = 0.f;
		std::vector<Opening> doors, windows;
		std::vector<Rect> doorZones, doorRects, blocked, keep, occupied, hung, seats;
		std::vector<Piece> out, others; // others=Occupy登记的，不提交
		struct Line2 { float x0, y0, x1, y1, half; };
		std::vector<Line2> paths;            // 门到房间中心：市民走直线进来，见room_furnish.md
		Rect core;                           // 房间中心：市民站的地方

		void FromRoom(float u, float v, float& x, float& y) const;
		void ToRoom(float x, float y, float& u, float& v) const;
		Wall WallFromRoom(int roomWall) const;
		float WallLength(Wall wall) const { return wall == Wall::Near || wall == Wall::Far ? W : D; }
		static int WallYaw(Wall wall);
		Rect Footprint(const std::string& name, float x, float y, int yaw, float scale = 1.f) const;
		Rect WallRect(Wall wall, float a0, float a1, float depth) const;
		bool CrossesPath(const Rect& r) const;
		bool HidesWindow(const Rect& r, float top) const; // 顶高top的落地件是不是挡了窗
		void AgainstPoint(Wall wall, const std::string& name, float along, float off, float& x, float& y) const;
	};

	// 尺寸表里的名字 -> 资产路径：Lamp_开头的是灯蓝图(继承ALampElement)，其余是网格。
	std::string AssetPath(const std::string& name);

	// 随机小工具(走GetRandom，跟着房间mod的随机流)。
	bool Chance(int percent);
	float Uniform(float a, float b);
	std::string Pick(const std::vector<std::string>& names);
	// 一片办公区：area里一排排背靠背的工位，坐的人一侧配办公椅，排与排之间留过道。返回工位数。
	int Desks(Planner& p, const Rect& area);
	// 吊牌贴着天花板挂(只在层高不超过6.5米的房间挂，太高看不见)。
	bool CeilingSign(Planner& p, const std::string& name, float x, float y, int yaw);
	// 常用收尾：空调、垃圾桶、绿植、挂画/钟、灭火器箱，按房间大小决定数量。
	struct Finish { bool ac = true, bin = true, plants = true, art = false, clock = false, extinguisher = false; };
	void FinishRoom(Planner& p, const Finish& finish);
}
