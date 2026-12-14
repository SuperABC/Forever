#pragma once

#include "player/app_mod.h"
#include "player/canvas.h"

#include <string>
#include <vector>

// 手机内置导航app(Core自带，不属于任何mod)：只选导航目标、不画地图。左边三个标签(园区/建筑/房间)，右边上面一行
// 类型下拉框(地图上现有的类型)，下面是这个类型的全部实例，点一下开始导航；标题栏右边的按钮取消导航。
// 只通过请求和游戏交互(zone/building/room types、zone/building/room list、navigation target/start/stop)，见navigation.md。
class NavigationApp : public AppMod {
public:
	static const char* GetId() { return "app_navigation"; }
	virtual const char* GetType() const override { return "app_navigation"; }
	virtual const char* GetName() override { return "NavigationApp"; } // 内置app只有这一份，实例名固定
	virtual const char* GetDisplay() override { return "导航"; }

	virtual bool UnitTest(TestPrintFn print) override;
	virtual void Init(Canvas* canvas, RequestHandle* request) override;
	virtual void Loop(Canvas* canvas, int ms, RequestHandle* request) override;
	virtual void Back(Canvas* canvas, RequestHandle* request) override; // 下拉框开着时收起
	virtual void Refresh(Canvas* canvas, RequestHandle* request) override;

	// 标签下标 -> 请求里的对象种类词("zone"/"building"/"room")。
	static const char* KindWord(int tab);

private:
	// ---- 数据 ----
	void LoadTypes(RequestHandle* request);     // 当前标签的类型列表，保留之前选的类型(还在的话)
	void LoadInstances(RequestHandle* request); // 当前类型的全部实例地址(排序)
	void SyncTarget(RequestHandle* request);    // 当前导航目标
	void StartNavigation(RequestHandle* request, const std::string& address);
	void StopNavigation(RequestHandle* request);

	// ---- 输入 ----
	void HandleInput(Canvas* canvas, RequestHandle* request);
	void OnPress(int x, int y);
	void OnRelease(RequestHandle* request);
	void OnDrag(int x, int y);

	// ---- 布局 ----
	void Layout(Canvas* canvas);
	int ListLeft() const { return tabWidth; }
	int ListTop() const { return headerHeight + typeRowHeight; }
	int ListBottom() const { return usableBottom; }
	int DropTop() const { return headerHeight + typeRowHeight; }
	int DropBottom() const;
	int ListMaxScroll() const;
	int DropMaxScroll() const;
	void ClampScroll();
	int HitTab(int x, int y) const;
	int HitInstance(int x, int y) const;
	int HitDropRow(int x, int y) const;
	bool HitCancel(int x, int y) const;
	bool HitTypeRow(int x, int y) const;

	// ---- 绘制 ----
	void Render(Canvas* canvas);

	int tab = 0;                         // 0园区 1建筑 2房间
	std::vector<std::string> types;      // 当前标签的类型
	int typeIndex = -1;
	std::vector<std::string> instances;  // 当前类型的实例地址
	std::string target;                  // 当前导航目标地址(空=没有)
	std::string message;                 // 最近一次失败的提示
	bool dropdownOpen = false;
	int listScroll = 0, dropScroll = 0;

	bool pressed = false, dragging = false;
	int pressX = 0, pressY = 0, pressScroll = 0;
	bool pressInDrop = false;

	int width = 0, height = 0, usableBottom = 0;
	int titleFont = 0, contentFont = 0, smallFont = 0;
	int headerHeight = 0, typeRowHeight = 0, rowHeight = 0, tabWidth = 0, tabHeight = 0;
};
