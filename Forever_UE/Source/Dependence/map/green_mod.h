#pragma once

#include "common/mod.h"
#include "map/feature.h"
#include "map/geometry.h"

#include <string>
#include <vector>


// 绿化区一条边上的一段：[t0,t1]是沿这条边(起点t=0到终点t=1)的比例，material=这一段挨着的建筑/园区的
// 楼体空隙填充材质(BuildingMod/ZoneMod::gapMaterial，UE软路径)，没挨着建筑或那栋楼没设材质=空串。
struct GreenGapSegment {
	float t0 = 0.f, t1 = 1.f;
	std::string material;
};

// 绿化多边形的只读地形取样。Core在InitGreens时用Map::SampleHeight在包围盒上铺一张高度栅格，
// 让绿化mod按坡度和海拔调整布景密度；mod自己不用、也不能反向访问Map。
// 坐标/高度都是地图单位(1=10m)；坡度SampleSlope返回梯度模长(高度/水平距离)，0=平地，1=45°。
struct GreenTerrain {
	int width = 0, height = 0;
	float minX = 0.f, minY = 0.f;
	float stepX = 0.f, stepY = 0.f;
	std::vector<float> heights; // 行主序：y * width + x

	bool IsEmpty() const { return width < 2 || height < 2 || heights.size() != static_cast<size_t>(width) * height; }
	float SampleHeight(float x, float y) const;
	float SampleSlope(float x, float y) const;
};

// Core把一块绿化多边形交给mod的只读输入，设计见green_mod.md。
struct GreenShape {
	std::vector<float> xy;       // 顶点{x0,y0,x1,y1,...}，地图单位(1=10m)，有符号面积>0，首尾不重复，可以是凹多边形
	float minX = 0.f, minY = 0.f, maxX = 0.f, maxY = 0.f; // 包围盒
	bool linked = false;         // 是否有至少一条边连到了真实道路
	// 每条边按相邻地块里建筑/园区的实际占地切成的材质段：edgeGaps[i]=边i的若干段，按t从小到大，正好盖住[0,1]，
	// 相邻两段材质不同。边不挨地块=一段空串。
	std::vector<std::vector<GreenGapSegment>> edgeGaps;
	// 所有边上段长加起来最长的那种非空材质(并列取先出现的)；一段都没有=空串。
	std::string longestGap;
	GreenTerrain terrain;        // 同一块范围上的地形高度栅格(见GreenTerrain)
};

// 市民活动圆(绿化局部=世界坐标，地图单位)。
struct GreenCircle {
	float x = 0.f, y = 0.f, r = 0.f;
};

// 设计见green_mod.md。
class GreenMod {
public:
	GreenMod() = default;
	virtual ~GreenMod() = default;

	virtual const char* GetType() const = 0;

	virtual const char* GetName() = 0;
	// 给玩家看的名字(界面、短信、事件的$$local字段里显示用)。GetType是mod id、GetName是每个实例唯一的实例名，都不适合直接给玩家看。
	// 默认退回GetName()，要显示的mod自己重写。目前Core读它的有Party(党名)、Vehicle/Asset(对话历史来源名、事件字段、投掷物列表)和App(手机桌面图标名)。
	virtual const char* GetDisplay() { return GetName(); }

	// 单元测试：print输出关键信息，返回是否通过。没有深度测试的mod用FOREVER_MOD_GENERIC_UNIT_TEST(见common/mod.h)。
	virtual bool UnitTest(TestPrintFn print) = 0;
	// 创建后由工厂调用一次的初始化钩子；需要填公开字段的mod重写它，不在构造函数里赋值。
	virtual void SetProperty() {}

	// Core在绿化区落地后调用一次：基类实现把shape拷进本mod自己的成员(在mod所在DLL里执行，
	// 容器的分配器不会错位)、清空上一次的输出，再调LayoutGreen()。子类不覆盖这个函数。
	virtual void Layout(const GreenShape& shape);

	// 子类在这里布置：AddCircle/FindLargestCircle指定活动圆，AddDecoration/AddTree*摆放植被和模型。
	// 此时polygon/min*/max*/linked都已就绪。
	virtual void LayoutGreen() {}

	// ---- 输入(Layout时拷入，LayoutGreen里只读) ----
	std::vector<float> polygon;
	float minX = 0.f, minY = 0.f, maxX = 0.f, maxY = 0.f;
	bool linked = false;
	std::vector<std::vector<GreenGapSegment>> edgeGaps; // 见GreenShape::edgeGaps
	std::string longestGap;                             // 见GreenShape::longestGap
	GreenTerrain terrain;                               // 见GreenShape::terrain；坡度和海拔用于布景密度

	// ---- 地面(LayoutGreen里设置；Layout先复位成不铺) ----
	// 是否给绿化区铺一层地面。铺的话材质取longestGap，没有就取defaultGroundMaterial，两个都空就不铺。
	// 只铺在可建设格子上，高度=可建设地面+20cm(和楼体空隙地面一样)，由Core算三角形、UE铺网格。
	bool addGround = false;
	std::string defaultGroundMaterial; // UE软路径，同gapMaterial的写法

	// ---- 输出(值类型，Core读走快照) ----
	// 市民活动圆。Core会按"接路的边+圆心到边的最短连线必须在多边形内"过滤，保留下来的重新编号。
	std::vector<GreenCircle> circles;
	void AddCircle(float x, float y, float r);

	// 自定义模型：position是相对**包围盒**(原点西北角，+X东+Y南，PointParams的ratio相对包围盒宽高)的位置，
	// 不旋转；Core换算成世界坐标后丢弃落在多边形外的。
	void AddDecoration(const DecorationSpec& spec);
	std::vector<DecorationSpec> decorations;

	// 树请求，参考系同上(包围盒)；Core展开时丢弃多边形外的点。
	void AddTreeSingle(const PointParams& position, float scale, const std::string& assetPath, const std::string& animPath = "");
	void AddTreeLine(const PointParams& from, const PointParams& to, int num, float scale,
		const std::string& assetPath, const std::string& animPath = "");
	void AddTreeArea(const PointParams& from, const PointParams& to, int num, float scale,
		const std::string& assetPath, const std::string& animPath = "");
	TreeRequests trees;

	// ---- 工具(非虚，编进各自DLL，内部用GetRandom，Core在mod实例的RandomScope里调Layout) ----
	// 当前多边形内、避开已加入circles的圆之外还能放下的最大圆。找不到(剩余空间小于0.01)返回false，
	// 不会自动加进circles，调用方决定半径(可缩小)后AddCircle。
	bool FindLargestCircle(float& cx, float& cy, float& r);

	// 多边形内均匀随机一点。首次调用耳切三角化并缓存，之后每次O(log t)、没有拒绝采样。
	void RandomPoint(float& x, float& y);

	// 多边形面积(地图单位²，1单位=10m)。
	float GetPolygonArea() const;

	// 子类还必须实现两个static查询(基类不声明)并通过RegisterGreen注册：
	//   static float GetPowerFree();   没连路网的绿化区的权重
	//   static float GetPowerLinked(); 连了路网的绿化区的权重
	// 权重0=这类绿化区不选它。见green_mod.md。

	// ---- 存档(见common/mod.md) ----
	virtual void SaveState(StateWriter&) const {}
	virtual void LoadState(StateReader&) {}
	virtual int GetStateVersion() const { return 0; }
	// GetName用的static count,存档保存/读档恢复;没有计数器的类保持默认。
	virtual int GetInstanceCounter() const { return -1; }
	virtual void SetInstanceCounter(int) {}

private:
	// RandomPoint的缓存：三角形顶点下标+面积前缀和，Layout时清空。
	std::vector<int> triangleIndices;
	std::vector<float> triangleCumulative;
	bool triangulated = false;
};
