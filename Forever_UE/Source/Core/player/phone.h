#pragma once

#include "player/app.h"
#include "player/canvas.h"
#include "common/handle.h"

#include <string>
#include <vector>


// Phone：手机UI/多任务外壳，不是<Concept>Factory家族成员，本身不可被Mod替换，是这个项目
// 自己的固定逻辑。三态设计(Home桌面网格/InApp当前App全屏/TaskList最近任务缩略图切换器)。
// AppEntry直接持有一个真正的App*实例(这个项目的AppMod是Factory创建真实实例的模式，见
// app_mod.h)。所有布局(网格列宽/图标大小/底部工具栏高度等)按画布宽高的比例算——这个
// Phone的画布分辨率会随宿主(UPhoneWidget)的显示尺寸变化，见RecomputeLayout/Resize。
//
// 生命周期：跟Puzzle不同，Phone需要跨越"开手机->关手机->再开手机"保持状态(多任务/最近
// 任务要留着)，所以只在第一次打开手机时创建一次，此后由宿主Widget只切换可见性，不
// delete/重建，见Source/Forever/UI/PhoneWidget.h。
class RequestImplement; // Core的请求实现(common/implement.h)，这里只用指针，不引头文件(免得带进它的Fail等名字)

class Phone {
public:
	Phone();
	~Phone(); // delete entries里所有还活着的App*

	// 首次创建时调用一次：记录画布尺寸、算好初始布局、枚举已启用的App类型(桌面图标)。
	void Init(int width, int height);

	// 画布尺寸变化(宿主视口/DPI变化)时调用：只重算布局，不重置state/entries/当前打开的App，
	// 跟Init()的区别是不会清空已有的多任务状态。尺寸没变化时直接跳过。
	void Resize(int width, int height);

	// 每帧调用一次
	// @canvas: 画布，不持有所有权
	// @ms: 距上一帧的毫秒数
	// @request: 向Core发请求的句柄(主屏日期/时间靠Get "game time"，见Core/common/implement.md)
	// @return: 0表示继续，非0表示请求关闭整个手机UI(目前只有Home界面按ESC才会触发)
	// 打开过(在最近任务里、还没被关掉)的App每帧都跑：前台那个用canvas画，其余的用一块关掉绘制的画布(hiddenCanvas)
	// 只跑逻辑(比如Music app放完一首接下一首)。后台App没有输入。
	// request是Core的RequestImplement(UE传的就是它；ModHost/ModWeb传继承shim里最小RequestImplement的StubRequest)：
	// 调app期间给它标上来源kRequestSourcePhone，app在这期间发的请求(比如放歌)Core就知道是手机发的。
	int Loop(Canvas* canvas, int ms, RequestImplement* request);

	// 手机关着(宿主不显示)时每帧调用：所有打开过的App都用不绘制的画布只跑逻辑。开局手机还没创建、在任务列表里
	// 关掉的App已经被delete，都不会跑。
	void LoopHidden(int ms, RequestImplement* request); // 同Loop：期间的请求标成手机来源

	// 桌面上的App类型(图标顺序)，Init之后有效。
	const std::vector<std::string>& GetAppTypes() const { return appTypes; }

private:
	enum class State { Home, InApp, TaskList };
	enum class BottomButton { None, Back, Home, Tasks };

	struct AppEntry {
		std::string type;
		bool initialized = false;
		App* app = nullptr; // 真正持有的实例，见类注释第1点

		// 关闭这个App前(离开InApp状态时)存的原始BGRA像素快照，任务列表缩略图用。宽高
		// 单独记录(不是复用Phone当前的width/height)——因为快照拍下的那一刻画布尺寸可能
		// 跟"现在"的画布尺寸不一样(比如拍完快照之后用户拖动了窗口)，PutRawImage需要按
		// 快照自己实际的尺寸解读这份像素数据，否则会读越界。
		std::vector<uint8_t> snapshot;
		int snapshotWidth = 0;
		int snapshotHeight = 0;
	};

	int width = 0, height = 0;

	// 桌面图标网格布局，RecomputeLayout()按画布宽高的比例重算。
	int gridCols = 3;
	int cellWidth = 0, cellHeight = 0, gridStartY = 0, iconSize = 0;

	// 任务列表缩略图网格布局。
	int taskCols = 2;
	int taskCellWidth = 0, taskCellHeight = 0, thumbWidth = 0, thumbHeight = 0;

	// 底部工具栏(返回/主页/任务)，三态都常驻渲染。
	int barHeight = 0, barY = 0;

	std::vector<std::string> appNames; // 与appTypes一一对应，桌面图标下显示的App::GetDisplay()
	std::vector<std::string> appTypes; // 已启用的App类型(桌面图标顺序)，来自AppFactory::GetRegisteredIds()，跳过AppMod::showOnDesktop为false的
	std::vector<AppEntry> entries;     // 打开过的App("最近任务")
	Canvas hiddenCanvas;               // 后台App用的画布：和真画布同尺寸，关掉绘制(Canvas::SetDrawEnabled(false))
	// 不在前台的、已经Init过的App各跑一帧逻辑(skipType=前台那个，空=全部)。
	void TickBackgroundApps(int ms, RequestHandle* request, const std::string& skipType);
	State state = State::Home;
	int homeSelection = 0;
	int taskSelection = 0;
	std::string currentAppType;        // state==InApp时，当前在跑的App类型(entries里的一项)

	// HandleHomeInput在Home态识别到ESC时置true，Loop()读到之后当作"关闭整个手机UI"的
	// 请求(返回非0)，每帧开头清零——只有Home态会设置它，InApp/TaskList态的ESC语义是
	// "退一级"(见HandleInAppInput/HandleTaskListInput)，不会碰这个标记。
	bool pendingClose = false;

	void BuildAppList();
	int FindEntry(const std::string& type) const;

	// 从桌面/任务列表点开一个App：entries里没有就先创建一个新的App*，再转发给OpenApp。
	void LaunchApp(Canvas* canvas, const std::string& type, RequestHandle* request);

	// 打开entries[entryIndex]：第一次(initialized==false)调App::Init，否则调App::Refresh
	// (从后台恢复不重新Init)。
	void OpenApp(Canvas* canvas, int entryIndex, RequestHandle* request);

	void SaveSnapshot(Canvas* canvas, int entryIndex);
	void CloseEntry(int entryIndex, RequestHandle* request); // 先调App::Exit，再从entries里erase，delete App*

	// 离开当前InApp状态前先存缩略图，再切到Home/TaskList状态。
	void GoHome(Canvas* canvas, RequestHandle* request);
	void GoTaskList(Canvas* canvas, RequestHandle* request);

	void HandleHomeInput(Canvas* canvas, RequestHandle* request);

	// InApp状态下，只拦截Phone自己关心的几个键(ESC/Tab/Space/Backspace)，其余按键/鼠标
	// 事件原样PushKey/PushMouseButton还给队列，留给当前App的Loop()自己消费(未命中的输入
	// 事件重新入队交给下一层处理)。
	void HandleInAppInput(Canvas* canvas, RequestHandle* request);

	void HandleTaskListInput(Canvas* canvas, RequestHandle* request);

	void RenderHome(Canvas* canvas, RequestHandle* request);
	void RenderTaskList(Canvas* canvas);
	void RenderBottomBar(Canvas* canvas);

	void RecomputeLayout(int width, int height);

	int HitHomeGrid(int x, int y) const;
	int HitTaskGrid(int x, int y) const;
	bool HitTaskCloseButton(int entryIndex, int x, int y) const;
	BottomButton HitBottomBar(int x, int y) const;
};
