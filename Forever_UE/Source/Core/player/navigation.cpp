#include "navigation.h"

#include "player/sms.h"
#include "common/json.h"

#include <algorithm>
#include <cstdlib>

using namespace std;

namespace {
	struct Rgb { int r, g, b; };
	const Rgb kBackground{ 18, 18, 24 };
	const Rgb kHeader{ 24, 24, 32 };
	const Rgb kPanel{ 28, 28, 38 };
	const Rgb kText{ 245, 245, 248 };
	const Rgb kSubText{ 150, 150, 162 };
	const Rgb kAccent{ 255, 196, 0 };      // 和M地图的导航路线同色
	const Rgb kDanger{ 255, 90, 90 };
	const Rgb kDivider{ 34, 34, 44 };

	void SetRgb(Canvas* canvas, const Rgb& c) { canvas->SetColor(c.r, c.g, c.b); }

	SmsApp::Measure MeasureWith(Canvas* canvas) {
		return [canvas](const string& s) { return canvas->StringWidth(s); };
	}

	const char* kTabNames[3] = { "园区", "建筑", "房间" };
}

const char* NavigationApp::KindWord(int tab) {
	static const char* words[3] = { "zone", "building", "room" };
	return tab >= 0 && tab < 3 ? words[tab] : "zone";
}

bool NavigationApp::UnitTest(TestPrintFn print) {
	bool ok = true;
	auto check = [&](bool condition, const char* what) { if (!condition) { print(what); ok = false; } };
	check(string(KindWord(0)) == "zone" && string(KindWord(1)) == "building" && string(KindWord(2)) == "room", "app_navigation: KindWord");
	check(string(KindWord(5)) == "zone", "app_navigation: KindWord falls back to zone");
	return ok;
}

// ---- 生命周期 ----

void NavigationApp::Init(Canvas* canvas, RequestHandle* request) {
	Layout(canvas);
	tab = 0;
	typeIndex = -1;
	dropdownOpen = false;
	listScroll = dropScroll = 0;
	LoadTypes(request);
	SyncTarget(request);
}

void NavigationApp::Refresh(Canvas* canvas, RequestHandle* request) {
	// 回到前台：地图可能变了(读档、拆楼)，重新取类型和实例。
	Layout(canvas);
	LoadTypes(request);
	SyncTarget(request);
}

void NavigationApp::Back(Canvas* canvas, RequestHandle* request) {
	dropdownOpen = false;
}

void NavigationApp::Loop(Canvas* canvas, int ms, RequestHandle* request) {
	Layout(canvas);
	// 后台运行(不画)时不用跟着导航目标：回前台Refresh会再取。
	if (!canvas->IsDrawEnabled()) return;
	SyncTarget(request);
	HandleInput(canvas, request);
	Render(canvas);
}

// ---- 数据 ----

void NavigationApp::LoadTypes(RequestHandle* request) {
	const string previous = typeIndex >= 0 && typeIndex < static_cast<int>(types.size()) ? types[typeIndex] : string();
	types.clear();
	typeIndex = -1;
	const string route = string(KindWord(tab)) + " types";
	if (request->Get(route.c_str()) == RequestStatus::Ok) {
		for (auto type : request->GetResponse()["types"]) types.push_back(type.AsString());
	}
	for (size_t i = 0; i < types.size(); i++) if (types[i] == previous) typeIndex = static_cast<int>(i);
	if (typeIndex < 0 && !types.empty()) typeIndex = 0;
	LoadInstances(request);
}

void NavigationApp::LoadInstances(RequestHandle* request) {
	instances.clear();
	listScroll = 0;
	if (typeIndex < 0 || typeIndex >= static_cast<int>(types.size())) return;
	JsonValue params(DATA_OBJECT);
	params["type"] = types[typeIndex];
	const string route = string(KindWord(tab)) + " list";
	if (request->Get(route.c_str(), params) != RequestStatus::Ok) return;
	for (auto address : request->GetResponse()["addresses"]) instances.push_back(address.AsString());
	sort(instances.begin(), instances.end()); // 请求不保证顺序
}

void NavigationApp::SyncTarget(RequestHandle* request) {
	if (request->Get("navigation target") == RequestStatus::Ok) target = request->GetResponse()["address"].AsString();
}

void NavigationApp::StartNavigation(RequestHandle* request, const string& address) {
	JsonValue params(DATA_OBJECT);
	params["address"] = address;
	if (request->Post("navigation start", params) != RequestStatus::Ok) {
		message = "无法导航到这里";
		return;
	}
	message.clear();
	target = address;
}

void NavigationApp::StopNavigation(RequestHandle* request) {
	if (request->Post("navigation stop") != RequestStatus::Ok) return;
	message.clear();
	target.clear();
}

// ---- 布局 ----

void NavigationApp::Layout(Canvas* canvas) {
	width = canvas->GetWidth();
	height = canvas->GetHeight();
	const int barHeight = max(20, height * 625 / 10000); // 和Phone::RecomputeLayout一致：底部导航栏Phone自己画、点击不给app
	usableBottom = height - barHeight;
	titleFont = max(26, height / 17);
	contentFont = max(21, height / 23);
	smallFont = max(17, height / 32);
	headerHeight = titleFont * 16 / 10 + height / 60;
	rowHeight = max(44, height / 11);
	typeRowHeight = rowHeight;
	tabWidth = max(60, width * 22 / 100);
	tabHeight = max(48, height / 9);
}

int NavigationApp::DropBottom() const {
	return min(usableBottom, DropTop() + static_cast<int>(types.size()) * rowHeight);
}

int NavigationApp::ListMaxScroll() const {
	return max(0, static_cast<int>(instances.size()) * rowHeight - (ListBottom() - ListTop()));
}

int NavigationApp::DropMaxScroll() const {
	return max(0, static_cast<int>(types.size()) * rowHeight - (DropBottom() - DropTop()));
}

void NavigationApp::ClampScroll() {
	listScroll = max(0, min(listScroll, ListMaxScroll()));
	dropScroll = max(0, min(dropScroll, DropMaxScroll()));
}

int NavigationApp::HitTab(int x, int y) const {
	if (x >= tabWidth || y < headerHeight || y >= usableBottom) return -1;
	const int index = (y - headerHeight) / tabHeight;
	return index >= 0 && index < 3 ? index : -1;
}

int NavigationApp::HitInstance(int x, int y) const {
	if (x < ListLeft() || y < ListTop() || y >= ListBottom() || rowHeight <= 0) return -1;
	const int index = (y - ListTop() + listScroll) / rowHeight;
	return index >= 0 && index < static_cast<int>(instances.size()) ? index : -1;
}

int NavigationApp::HitDropRow(int x, int y) const {
	if (!dropdownOpen || x < ListLeft() || y < DropTop() || y >= DropBottom() || rowHeight <= 0) return -1;
	const int index = (y - DropTop() + dropScroll) / rowHeight;
	return index >= 0 && index < static_cast<int>(types.size()) ? index : -1;
}

bool NavigationApp::HitCancel(int x, int y) const {
	return !target.empty() && y < headerHeight && x >= width * 72 / 100;
}

bool NavigationApp::HitTypeRow(int x, int y) const {
	return x >= ListLeft() && y >= headerHeight && y < headerHeight + typeRowHeight;
}

// ---- 输入 ----

void NavigationApp::HandleInput(Canvas* canvas, RequestHandle* request) {
	while (canvas->HasPendingKey()) canvas->PopKey(); // 只用鼠标(网页版也一样)，键盘不处理
	while (canvas->HasPendingMouseEvent()) {
		const MouseEvent event = canvas->PopMouseEvent();
		if (event.button != 0) continue;
		if (event.down) OnPress(event.x, event.y);
		else OnRelease(request);
	}
	if (pressed) {
		const MouseState mouse = canvas->GetMouseState();
		OnDrag(mouse.x, mouse.y);
	}
	const int wheel = canvas->ConsumeMouseWheel();
	if (wheel != 0) {
		if (dropdownOpen) dropScroll -= wheel * rowHeight;
		else listScroll -= wheel * rowHeight;
		ClampScroll();
	}
}

void NavigationApp::OnPress(int x, int y) {
	if (y >= usableBottom) return;
	pressed = true;
	dragging = false;
	pressX = x;
	pressY = y;
	pressInDrop = dropdownOpen && HitDropRow(x, y) >= 0;
	pressScroll = pressInDrop ? dropScroll : listScroll;
}

void NavigationApp::OnDrag(int x, int y) {
	if (!dragging && abs(y - pressY) > max(6, rowHeight / 6)) dragging = true;
	if (!dragging) return;
	if (pressInDrop) dropScroll = pressScroll - (y - pressY);
	else listScroll = pressScroll - (y - pressY);
	ClampScroll();
}

void NavigationApp::OnRelease(RequestHandle* request) {
	if (!pressed) return;
	pressed = false;
	if (dragging) { dragging = false; return; }
	const int x = pressX, y = pressY;

	// 下拉框开着：点中一行就换类型，点别处只收起(不穿透到下面的列表)。
	if (dropdownOpen) {
		const int row = HitDropRow(x, y);
		dropdownOpen = false;
		if (row >= 0 && row != typeIndex) {
			typeIndex = row;
			LoadInstances(request);
		}
		return;
	}
	if (HitCancel(x, y)) { StopNavigation(request); return; }
	const int tabHit = HitTab(x, y);
	if (tabHit >= 0) {
		if (tabHit != tab) {
			tab = tabHit;
			typeIndex = -1;
			LoadTypes(request);
		}
		return;
	}
	if (HitTypeRow(x, y)) {
		if (!types.empty()) { dropdownOpen = true; dropScroll = 0; }
		return;
	}
	const int instance = HitInstance(x, y);
	if (instance >= 0) StartNavigation(request, instances[instance]);
}

// ---- 绘制 ----

void NavigationApp::Render(Canvas* canvas) {
	SetRgb(canvas, kBackground);
	canvas->PutRect(0, 0, width - 1, height - 1, true);
	const SmsApp::Measure measure = MeasureWith(canvas);
	const int pad = max(8, width / 40);

	// 实例列表(先画，滚出去的部分被后画的类型行/标题栏盖住)。
	canvas->SetFontSize(contentFont);
	const int lineHeight = canvas->GetFontHeight();
	if (instances.empty()) {
		SetRgb(canvas, kSubText);
		canvas->PutString(types.empty() ? "地图上没有这类对象" : "没有实例", ListLeft() + pad, ListTop() + pad);
	}
	for (int i = 0; i < static_cast<int>(instances.size()); i++) {
		const int y = ListTop() + i * rowHeight - listScroll;
		if (y + rowHeight <= ListTop() || y >= ListBottom()) continue;
		const bool current = instances[i] == target;
		if (current) {
			SetRgb(canvas, kPanel);
			canvas->PutRect(ListLeft(), y, width - 1, y + rowHeight - 1, true);
			SetRgb(canvas, kAccent);
			canvas->PutRect(ListLeft(), y, ListLeft() + 3, y + rowHeight - 1, true);
		}
		SetRgb(canvas, current ? kAccent : kText);
		canvas->PutString(SmsApp::Ellipsize(instances[i], width - ListLeft() - pad * 2, measure), ListLeft() + pad, y + (rowHeight - lineHeight) / 2);
		SetRgb(canvas, kDivider);
		canvas->PutLine(ListLeft() + pad, y + rowHeight - 1, width - 1, y + rowHeight - 1);
	}
	if (ListMaxScroll() > 0) {
		const int view = ListBottom() - ListTop(), total = static_cast<int>(instances.size()) * rowHeight;
		const int barLength = max(20, view * view / max(1, total));
		const int barTop = ListTop() + (view - barLength) * listScroll / max(1, ListMaxScroll());
		SetRgb(canvas, kSubText);
		canvas->PutRect(width - 4, barTop, width - 2, barTop + barLength, true);
	}

	// 类型行：当前类型 + 下拉三角。
	SetRgb(canvas, kPanel);
	canvas->PutRect(ListLeft(), headerHeight, width - 1, headerHeight + typeRowHeight - 1, true);
	SetRgb(canvas, types.empty() ? kSubText : kText);
	const string typeText = typeIndex >= 0 && typeIndex < static_cast<int>(types.size()) ? types[typeIndex] : string("（无）");
	const int triangle = max(6, contentFont / 3);
	canvas->PutString(SmsApp::Ellipsize(typeText, width - ListLeft() - pad * 3 - triangle * 2, measure), ListLeft() + pad,
		headerHeight + (typeRowHeight - lineHeight) / 2);
	const int tx = width - pad - triangle, ty = headerHeight + typeRowHeight / 2;
	if (dropdownOpen) canvas->PutTriangle(tx - triangle, ty + triangle / 2, tx + triangle, ty + triangle / 2, tx, ty - triangle / 2, true);
	else canvas->PutTriangle(tx - triangle, ty - triangle / 2, tx + triangle, ty - triangle / 2, tx, ty + triangle / 2, true);
	SetRgb(canvas, kDivider);
	canvas->PutLine(ListLeft(), headerHeight + typeRowHeight - 1, width - 1, headerHeight + typeRowHeight - 1);

	// 左侧标签栏。
	SetRgb(canvas, kHeader);
	canvas->PutRect(0, headerHeight, tabWidth - 1, usableBottom - 1, true);
	for (int i = 0; i < 3; i++) {
		const int y = headerHeight + i * tabHeight;
		if (i == tab) {
			SetRgb(canvas, kPanel);
			canvas->PutRect(0, y, tabWidth - 1, y + tabHeight - 1, true);
			SetRgb(canvas, kAccent);
			canvas->PutRect(0, y, 3, y + tabHeight - 1, true);
		}
		SetRgb(canvas, i == tab ? kText : kSubText);
		canvas->PutString(kTabNames[i], (tabWidth - canvas->StringWidth(kTabNames[i])) / 2, y + (tabHeight - lineHeight) / 2);
	}

	// 下拉列表(最后画，盖在实例列表上)。
	if (dropdownOpen) {
		SetRgb(canvas, kHeader);
		canvas->PutRect(ListLeft(), DropTop(), width - 1, DropBottom() - 1, true);
		for (int i = 0; i < static_cast<int>(types.size()); i++) {
			const int y = DropTop() + i * rowHeight - dropScroll;
			if (y + rowHeight <= DropTop() || y >= DropBottom()) continue;
			if (i == typeIndex) {
				SetRgb(canvas, kPanel);
				canvas->PutRect(ListLeft(), y, width - 1, y + rowHeight - 1, true);
			}
			SetRgb(canvas, i == typeIndex ? kAccent : kText);
			canvas->PutString(SmsApp::Ellipsize(types[i], width - ListLeft() - pad * 2, measure), ListLeft() + pad, y + (rowHeight - lineHeight) / 2);
			SetRgb(canvas, kDivider);
			canvas->PutLine(ListLeft() + pad, y + rowHeight - 1, width - 1, y + rowHeight - 1);
		}
		SetRgb(canvas, kSubText);
		canvas->PutRect(ListLeft(), DropBottom() - 1, width - 1, DropBottom() - 1, true);
	}

	// 标题栏：当前导航目标(或提示) + 取消导航按钮。
	SetRgb(canvas, kHeader);
	canvas->PutRect(0, 0, width - 1, headerHeight - 1, true);
	const int cancelLeft = width * 72 / 100;
	if (!target.empty()) {
		canvas->SetFontSize(smallFont);
		const int buttonHeight = canvas->GetFontHeight() * 18 / 10;
		const int by = (headerHeight - buttonHeight) / 2;
		SetRgb(canvas, kDanger);
		canvas->PutRect(cancelLeft, by, width - pad, by + buttonHeight, true);
		SetRgb(canvas, kText);
		const char* label = "取消导航";
		canvas->PutString(label, cancelLeft + (width - pad - cancelLeft - canvas->StringWidth(label)) / 2, by + (buttonHeight - canvas->GetFontHeight()) / 2);
	}
	canvas->SetFontSize(target.empty() && message.empty() ? titleFont : smallFont);
	const int titleRight = target.empty() ? width - pad : cancelLeft - pad;
	string title = !message.empty() ? message : (target.empty() ? string("导航") : "导航中：" + target);
	SetRgb(canvas, !message.empty() ? kDanger : (target.empty() ? kText : kAccent));
	canvas->PutString(SmsApp::Ellipsize(title, titleRight - pad, measure), pad, (headerHeight - canvas->GetFontHeight()) / 2);
}
