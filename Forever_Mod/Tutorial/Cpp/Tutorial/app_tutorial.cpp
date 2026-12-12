#include "app_tutorial.h"

#include "player/canvas.h"

#include <algorithm>


using namespace std;

int TutorialApp::count = 0;

TutorialApp::TutorialApp() : id(count++) {
}

const char* TutorialApp::GetName() {
	name = "Tutorial" + to_string(id);
	return name.data();
}

void TutorialApp::Init(Canvas* canvas, RequestHandle* request) {
	// 按键取自UE层的默认按键(ForeverKeyBindingSubsystem/KeyBindings.ini)，改了默认键要同步这里。
	pages = {
		{ "步行与视角",
			"WASD：移动\n鼠标：转动视角\nShift(按住)：冲刺\n空格：跳跃\nV：切换第一/第三人称\n"
			"鼠标中键(按住)：显示附近的人名\n滚轮：在附近的选项里挑一个\nF：执行选中的选项(对话、开车、坐电梯、睡觉…)" },
		{ "手机、背包、地图",
			"P：打开手机。主屏按Esc关手机；应用里按Esc或空格回主屏，退格键返回上一页，Tab看后台任务\n"
			"B：打开背包，只用鼠标操作。拖动移动一件，Ctrl+拖动移动一整组，双击打开容器，点关闭按钮关掉\n"
			"M：打开地图。滚轮缩放，左键拖动。彩色细线是公交和航线，圆点是车站，大圆点是火车站和机场" },
		{ "暂停与存档",
			"Tab：暂停。可以看金钱、清醒度、饱食度这些状态和当前目标，也能存档、读档、退回主菜单\n"
			"对话时按空格或点鼠标继续，选项用鼠标点\n对话和小游戏进行中不能存档" },
		{ "战斗",
			"1 / 2：拿起左肩 / 右肩上的武器\n鼠标右键(按住)：瞄准\n瞄准时按左键：开火\nR：装弹，用背包里的子弹\n"
			"3 轻按：切换手雷等投掷物\n3 按住：打开投掷物列表\n拿着投掷物瞄准，按左键扔出去\n"
			"相机也是一种“武器”：瞄准后按左键拍照" },
		{ "开车与停车",
			"走到车旁，用滚轮+F选“上车”\nW：油门　S：刹车，停住后倒车\nA / D：转向　空格：手刹\n"
			"Q：下车。出口被挡住时按住Q一秒强制下车\n在停车场的车位里下车，车就停在那里" },
		{ "公共交通",
			"公交车、火车、飞机都在车站停靠\n在站台上靠近车辆选“上车”，坐车时只能用鼠标看风景\n到站停稳后选“下车”\n"
			"打开地图(M)找车站和线路。火车站和机场里坐电梯到站台" },
		{ "船与游泳",
			"在港口靠近船选“驾驶”\nW / S：前进 / 后退　A / D：转向　Q：下船\n"
			"走进水里就会游泳。Shift：快游；低头再按Shift：下潜；空格：上浮\n只能从平缓的岸边走上来" },
		{ "生活",
			"饱食度和清醒度在暂停页(Tab)里看\n吃东西：在背包里把汉堡拖到手上，点“使用”\n"
			"困了在床边选“睡觉”，不困时睡不着\n商店营业时间里找店员选“购买汉堡”\n"
			"死亡后可以选继续，15天后在某个路口醒来" },
	};
	screen = Screen::List;
	selection = 0;
	scroll = 0;
	rowHeight = max(20, canvas->GetHeight() / 12);
}

int TutorialApp::HitRow(int y) const {
	if (y < rowHeight) return -1; // 顶部一行是标题
	int row = y / rowHeight - 1;
	if (row < 0 || row >= static_cast<int>(pages.size())) return -1;
	return row;
}

void TutorialApp::Loop(Canvas* canvas, int ms, RequestHandle* request) {
	while (canvas->HasPendingKey()) {
		int raw = canvas->PopKey();
		if (raw & KEY_RELEASED_FLAG) continue;
		int key = raw & ~KEY_RELEASED_FLAG;
		if (screen == Screen::List) {
			if (key == KEY_UP) { if (selection > 0) selection--; }
			else if (key == KEY_DOWN) { if (selection + 1 < static_cast<int>(pages.size())) selection++; }
			else if (key == KEY_ENTER) { screen = Screen::Detail; scroll = 0; }
		}
		else {
			if (key == KEY_UP) { if (scroll > 0) scroll--; }
			else if (key == KEY_DOWN) { if (scroll < maxScroll) scroll++; }
		}
	}

	while (canvas->HasPendingMouseEvent()) {
		MouseEvent event = canvas->PopMouseEvent();
		if (!event.down || screen != Screen::List) continue;
		int row = HitRow(event.y);
		if (row >= 0) { selection = row; screen = Screen::Detail; scroll = 0; }
	}

	Render(canvas);
}

void TutorialApp::Back(Canvas* canvas, RequestHandle* request) {
	if (screen == Screen::Detail) screen = Screen::List;
	// 已经在目录：交给Phone决定是否离开App
}

void TutorialApp::Refresh(Canvas* canvas, RequestHandle* request) {
	Render(canvas);
}

void TutorialApp::Render(Canvas* canvas) {
	if (screen == Screen::List) RenderList(canvas);
	else RenderDetail(canvas);
}

void TutorialApp::RenderList(Canvas* canvas) const {
	canvas->SetColor(28, 40, 36);
	canvas->ClearScreen();

	// 字号同app_notes：标题height/17，内容height/23。
	canvas->SetFontSize(max(26, canvas->GetHeight() / 17));
	canvas->SetColor(255, 255, 255);
	canvas->PutString("新手教程", canvas->GetWidth() / 40, canvas->GetHeight() / 60);

	canvas->SetFontSize(max(21, canvas->GetHeight() / 23));
	for (size_t i = 0; i < pages.size(); i++) {
		int y = rowHeight * (static_cast<int>(i) + 1);
		bool selected = static_cast<int>(i) == selection;
		canvas->SetColor(selected ? 60 : 38, selected ? 96 : 56, selected ? 84 : 50);
		canvas->PutRect(0, y, canvas->GetWidth() - 1, y + rowHeight - 2, true);
		canvas->SetColor(255, 255, 255);
		int textTop = y + (rowHeight - canvas->GetFontHeight()) / 2;
		canvas->PutString(to_string(i + 1) + ". " + pages[i].title, canvas->GetWidth() / 30, textTop);
	}
}

void TutorialApp::RenderDetail(Canvas* canvas) {
	canvas->SetColor(20, 28, 26);
	canvas->ClearScreen();
	if (selection < 0 || selection >= static_cast<int>(pages.size())) return;
	const Page& page = pages[selection];

	const int margin = canvas->GetWidth() / 30;
	canvas->SetFontSize(max(26, canvas->GetHeight() / 17));
	canvas->SetColor(255, 255, 255);
	canvas->PutString(page.title, margin, canvas->GetHeight() / 60);

	canvas->SetFontSize(max(21, canvas->GetHeight() / 23));
	const int lineHeight = canvas->GetFontHeight();
	const int top = canvas->GetHeight() / 9;
	const int bottom = canvas->GetHeight() - canvas->GetHeight() / 12;
	const int visibleLines = max(1, (bottom - top) / max(1, lineHeight));
	vector<string> lines = WrapText(canvas, page.body, canvas->GetWidth() - margin * 2);
	maxScroll = max(0, static_cast<int>(lines.size()) - visibleLines);
	scroll = min(scroll, maxScroll);

	canvas->SetColor(230, 230, 230);
	for (int i = 0; i < visibleLines && scroll + i < static_cast<int>(lines.size()); i++) {
		canvas->PutString(lines[scroll + i], margin, top + i * lineHeight);
	}

	canvas->SetColor(160, 170, 165);
	string hint = maxScroll > 0 ? "上下键翻动　退格键返回目录" : "退格键返回目录";
	canvas->PutString(hint, margin, bottom);
}

vector<string> TutorialApp::WrapText(const Canvas* canvas, const string& text, int maxWidth) {
	vector<string> lines;
	string current;
	size_t i = 0;
	while (i < text.size()) {
		unsigned char lead = static_cast<unsigned char>(text[i]);
		size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 1;
		string glyph = text.substr(i, length);
		i += length;
		if (glyph == "\n") {
			lines.push_back(current);
			current.clear();
			continue;
		}
		if (!current.empty() && canvas->StringWidth(current + glyph) > maxWidth) {
			lines.push_back(current);
			current.clear();
		}
		current += glyph;
	}
	if (!current.empty()) lines.push_back(current);
	return lines;
}
