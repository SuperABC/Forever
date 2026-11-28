#include "app_sms.h"

#include "player/canvas.h"
#include "common/json.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>


using namespace std;

namespace {
	struct Rgb { int r, g, b; };
	const Rgb kBackground{ 18, 18, 24 };
	const Rgb kHeader{ 24, 24, 32 };
	const Rgb kText{ 245, 245, 248 };
	const Rgb kSubText{ 150, 150, 162 };
	const Rgb kAccent{ 52, 199, 89 };      // 我发的气泡/待回复
	const Rgb kOtherBubble{ 52, 52, 62 };
	const Rgb kUnread{ 10, 132, 255 };
	const Rgb kError{ 255, 110, 110 };
	const Rgb kAvatarPalette[] = {
		{ 236, 72, 110 }, { 255, 140, 66 }, { 66, 165, 245 }, { 102, 187, 106 },
		{ 171, 71, 188 }, { 38, 198, 218 }, { 255, 179, 0 }, { 120, 134, 255 },
	};

	void SetRgb(Canvas* canvas, const Rgb& c) { canvas->SetColor(c.r, c.g, c.b); }
	uint32_t Hash(const string& text) {
		uint32_t h = 2166136261u;
		for (unsigned char c : text) { h ^= c; h *= 16777619u; }
		return h;
	}
	const Rgb& AvatarColor(const string& name) {
		return kAvatarPalette[Hash(name) % (sizeof(kAvatarPalette) / sizeof(kAvatarPalette[0]))];
	}
	size_t Utf8Length(unsigned char lead) {
		if ((lead & 0x80) == 0) return 1;
		if ((lead & 0xE0) == 0xC0) return 2;
		if ((lead & 0xF0) == 0xE0) return 3;
		if ((lead & 0xF8) == 0xF0) return 4;
		return 1;
	}
	void PutCentered(Canvas* canvas, const string& text, int cx, int y) {
		canvas->PutString(text, cx - canvas->StringWidth(text) / 2, y);
	}
	SmsApp::Measure MeasureWith(Canvas* canvas) {
		return [canvas](const string& s) { return canvas->StringWidth(s); };
	}
}

// ---- 纯逻辑 ----

vector<string> SmsApp::Wrap(const string& text, int maxWidth, const Measure& measure) {
	vector<string> lines;
	string line;
	size_t i = 0;
	while (i < text.size()) {
		if (text[i] == '\n') {
			lines.push_back(line);
			line.clear();
			i++;
			continue;
		}
		const size_t length = min(Utf8Length(static_cast<unsigned char>(text[i])), text.size() - i);
		const string character = text.substr(i, length);
		if (!line.empty() && measure(line + character) > maxWidth) {
			lines.push_back(line);
			line.clear();
		}
		line += character;
		i += length;
	}
	lines.push_back(line);
	return lines;
}

string SmsApp::FirstChar(const string& text) {
	if (text.empty()) return string();
	return text.substr(0, min(Utf8Length(static_cast<unsigned char>(text[0])), text.size()));
}

string SmsApp::ListTime(const string& date, const string& time, const string& today) {
	if (date.empty() || date == today) return time;
	return date.size() >= 10 ? date.substr(5, 5) : date; // "YYYY-MM-DD" -> "MM-DD"
}

string SmsApp::Ellipsize(const string& text, int maxWidth, const Measure& measure) {
	if (maxWidth <= 0) return string();
	if (measure(text) <= maxWidth) return text;
	static const string ellipsis = "\xE2\x80\xA6"; // …
	string cut = text;
	while (!cut.empty()) {
		size_t end = cut.size() - 1;
		while (end > 0 && (static_cast<unsigned char>(cut[end]) & 0xC0) == 0x80) end--;
		cut.erase(end);
		if (measure(cut + ellipsis) <= maxWidth) return cut + ellipsis;
	}
	return ellipsis;
}

bool SmsApp::UnitTest(TestPrintFn print) {
	bool ok = true;
	auto check = [&](bool condition, const char* what) {
		if (!condition) { print(what); ok = false; }
	};
	auto measure = [](const string& s) { // 每个UTF-8字符算10像素
		int n = 0;
		for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
		return n * 10;
	};
	const vector<string> ascii = Wrap("abcdefg", 30, measure);
	check(ascii.size() == 3 && ascii[0] == "abc" && ascii[1] == "def" && ascii[2] == "g", "app_sms: Wrap ascii by width");
	const vector<string> chinese = Wrap("\xE4\xBD\xA0\xE5\xA5\xBD\xE4\xB8\x96\xE7\x95\x8C", 20, measure); // 你好世界
	check(chinese.size() == 2 && chinese[0] == "\xE4\xBD\xA0\xE5\xA5\xBD" && chinese[1] == "\xE4\xB8\x96\xE7\x95\x8C", "app_sms: Wrap must cut whole UTF-8 characters");
	const vector<string> broken = Wrap("ab\ncd", 100, measure);
	check(broken.size() == 2 && broken[0] == "ab" && broken[1] == "cd", "app_sms: Wrap honours newlines");
	check(Wrap("", 100, measure).size() == 1, "app_sms: Wrap of empty text is one empty line");
	check(Wrap("abc", 5, measure).size() == 3, "app_sms: Wrap keeps at least one character per line");
	check(FirstChar("\xE7\x8E\x8B\xE8\x8A\xB3") == "\xE7\x8E\x8B" && FirstChar("Tom") == "T" && FirstChar("").empty(), "app_sms: FirstChar");
	check(ListTime("2026-01-01", "09:30", "2026-01-01") == "09:30", "app_sms: ListTime today shows the clock");
	check(ListTime("2026-01-01", "09:30", "2026-01-02") == "01-01", "app_sms: ListTime other days show the date");
	check(Ellipsize("abcdef", 40, measure) == "abc\xE2\x80\xA6" && Ellipsize("abc", 40, measure) == "abc", "app_sms: Ellipsize");
	return ok;
}

// ---- 生命周期 ----

void SmsApp::Init(Canvas* canvas, PostHandle* post) {
	Layout(canvas);
	screen = Screen::List;
	selection = 0;
	listScroll = 0;
	Sync(canvas, post, true);
}

void SmsApp::Refresh(Canvas* canvas, PostHandle* post) {
	Layout(canvas);
	Sync(canvas, post, true);
}

void SmsApp::Back(Canvas* canvas, PostHandle* post) {
	if (screen == Screen::Chat) {
		screen = Screen::List;
		lastError.clear();
		Sync(canvas, post, true);
	}
}

void SmsApp::Loop(Canvas* canvas, int ms, PostHandle* post) {
	Layout(canvas);
	Sync(canvas, post, false);
	// 正在看这个会话(前台、真的在画)才算已读；后台跑逻辑不标已读。
	if (screen == Screen::Chat && canvas->IsDrawEnabled() && post) {
		const bool hasUnread = any_of(threads.begin(), threads.end(), [this](const ThreadRow& row) { return row.with == chatWith && row.unread > 0; });
		if (hasUnread) {
			JsonValue request(DATA_OBJECT);
			request["post"] = "sms read";
			request["with"] = chatWith;
			post->Post(request);
			Sync(canvas, post, false); // 变更计数变了，立刻重新取，蓝点这一帧就消失
		}
	}
	HandleInput(canvas, post);
	if (canvas->IsDrawEnabled()) Render(canvas);
}

// ---- 数据 ----

void SmsApp::Sync(Canvas* canvas, PostHandle* post, bool force) {
	if (!post) { loadError = true; return; }
	JsonValue request(DATA_OBJECT);
	request["post"] = "sms changes";
	post->Post(request);
	const JsonValue& result = post->GetResult();
	if (result["result"].AsString() != "success") {
		loadError = true;
		threads.clear();
		messages.clear();
		return;
	}
	loadError = false;
	const double newChanges = result["changes"].AsDouble();
	const string newOwner = result["owner"].AsString();
	if (!force && newChanges == changes && newOwner == owner) return;
	if (newOwner != owner) { // 切换了操控的市民：回到列表
		screen = Screen::List;
		chatWith.clear();
		messages.clear();
		selection = 0;
		listScroll = 0;
	}
	changes = newChanges;
	owner = newOwner;

	JsonValue timeRequest(DATA_OBJECT);
	timeRequest["post"] = "game time";
	post->Post(timeRequest);
	if (post->GetResult()["result"].AsString() == "success") today = post->GetResult()["date"].AsString();

	LoadThreads(post);
	if (screen == Screen::Chat) LoadChat(canvas, post);
}

void SmsApp::LoadThreads(PostHandle* post) {
	threads.clear();
	if (owner.empty()) return;
	JsonValue request(DATA_OBJECT);
	request["post"] = "sms threads";
	post->Post(request);
	const JsonValue& result = post->GetResult();
	if (result["result"].AsString() != "success" || !result["threads"].IsArray()) return;
	for (unsigned int i = 0; i < result["threads"].size(); i++) {
		const JsonValue& item = result["threads"][i];
		ThreadRow row;
		row.with = item["with"].AsString();
		row.unread = item["unread"].AsInt();
		row.pending = item["pending"].AsBool();
		const JsonValue& last = item["last"];
		row.preview = (last["mine"].AsBool() ? string("我：") : string()) + last["content"].AsString();
		replace(row.preview.begin(), row.preview.end(), '\n', ' ');
		row.date = last["date"].AsString();
		row.time = last["time"].AsString();
		threads.push_back(row);
	}
	selection = min(selection, max(0, static_cast<int>(threads.size()) - 1));
	ClampScroll();
}

void SmsApp::LoadChat(Canvas* canvas, PostHandle* post) {
	messages.clear();
	if (owner.empty() || chatWith.empty()) return;
	JsonValue request(DATA_OBJECT);
	request["post"] = "sms thread";
	request["with"] = chatWith;
	post->Post(request);
	const JsonValue& result = post->GetResult();
	if (result["result"].AsString() == "success" && result["messages"].IsArray()) {
		for (unsigned int i = 0; i < result["messages"].size(); i++) {
			const JsonValue& item = result["messages"][i];
			Message message;
			message.id = item["id"].AsInt();
			message.mine = item["mine"].AsBool();
			message.content = item["content"].AsString();
			message.reply = item["reply"].AsInt();
			message.date = item["date"].AsString();
			message.time = item["time"].AsString();
			message.stamp = item["stamp"].AsDouble();
			const JsonValue& options = item["options"];
			for (unsigned int k = 0; k < options.size(); k++) message.options.push_back(options[k].AsString());
			messages.push_back(message);
		}
	}
	const Message* pending = PendingMessage();
	optionSelection = pending ? min(optionSelection, static_cast<int>(pending->options.size()) - 1) : 0;
	optionSelection = max(0, optionSelection);
	layoutWidth = -1;
	Layout(canvas); // 选项栏高度跟着待回复的那条变
	if (stickToBottom) chatScroll = ChatMaxScroll();
	ClampScroll();
}

void SmsApp::OpenChat(Canvas* canvas, PostHandle* post, const string& with) {
	chatWith = with;
	screen = Screen::Chat;
	stickToBottom = true;
	optionSelection = 0;
	lastError.clear();
	LoadChat(canvas, post);
}

void SmsApp::SendReply(PostHandle* post, int option) {
	const Message* pending = PendingMessage();
	if (!pending || !post || option < 0 || option >= static_cast<int>(pending->options.size())) return;
	JsonValue request(DATA_OBJECT);
	request["post"] = "sms reply";
	request["id"] = pending->id;
	request["option"] = option;
	post->Post(request);
	if (post->GetResult()["result"].AsString() != "success") {
		lastError = "回复失败";
		return;
	}
	lastError.clear();
	stickToBottom = true;
	changes = -1.0; // 下一帧Sync一定重新取
}

const SmsApp::Message* SmsApp::PendingMessage() const {
	if (messages.empty()) return nullptr;
	const Message& last = messages.back();
	return !last.mine && !last.options.empty() && last.reply < 0 ? &last : nullptr;
}

// ---- 布局 ----

void SmsApp::Layout(Canvas* canvas) {
	const int newWidth = canvas->GetWidth();
	height = canvas->GetHeight();
	if (newWidth != width) layoutWidth = -1;
	width = newWidth;
	const int barHeight = max(20, height * 625 / 10000); // 和Phone::RecomputeLayout一致：底部导航栏Phone自己画、点击不给app
	usableBottom = height - barHeight;

	titleFont = max(26, height / 17);
	contentFont = max(21, height / 23);
	smallFont = max(17, height / 32);

	headerHeight = titleFont * 16 / 10 + height / 60;
	rowHeight = max(48, height / 9);
	avatarRadius = rowHeight * 32 / 100;
	bubblePad = max(6, contentFont * 45 / 100);
	bubbleGap = max(6, height / 80);
	bubbleMaxWidth = width * 70 / 100;
	separatorHeight = smallFont * 18 / 10;
	optionButtonHeight = max(32, height / 14);
	optionBarHeight = PendingMessage() ? optionButtonHeight + bubbleGap * 2 : smallFont * 2 + bubbleGap;

	LayoutMessages(canvas);
	ClampScroll();
}

void SmsApp::LayoutMessages(Canvas* canvas) {
	if (layoutWidth == width) return;
	layoutWidth = width;
	canvas->SetFontSize(contentFont);
	const int lineHeight = canvas->GetFontHeight();
	const Measure measure = MeasureWith(canvas);
	chatContentHeight = bubbleGap;
	for (size_t i = 0; i < messages.size(); i++) {
		Message& message = messages[i];
		message.separator = i == 0 || message.stamp - messages[i - 1].stamp > 60.0;
		message.lines = Wrap(message.content, bubbleMaxWidth - bubblePad * 2, measure);
		int widest = 0;
		for (const string& line : message.lines) widest = max(widest, measure(line));
		message.bubbleWidth = widest + bubblePad * 2;
		message.bubbleHeight = static_cast<int>(message.lines.size()) * lineHeight + bubblePad * 2;
		chatContentHeight += (message.separator ? separatorHeight : 0) + message.bubbleHeight + bubbleGap;
	}
}

int SmsApp::ChatBottom() const {
	return OptionBarTop();
}

int SmsApp::ListMaxScroll() const {
	return max(0, static_cast<int>(threads.size()) * rowHeight - (ListBottom() - ListTop()));
}

int SmsApp::ChatMaxScroll() const {
	return max(0, chatContentHeight - (ChatBottom() - ListTop()));
}

void SmsApp::ClampScroll() {
	listScroll = max(0, min(listScroll, ListMaxScroll()));
	chatScroll = max(0, min(chatScroll, ChatMaxScroll()));
}

void SmsApp::EnsureRowVisible(int index) {
	if (index < 0 || rowHeight <= 0) return;
	const int top = index * rowHeight;
	const int view = ListBottom() - ListTop();
	if (top < listScroll) listScroll = top;
	else if (top + rowHeight > listScroll + view) listScroll = top + rowHeight - view;
	ClampScroll();
}

int SmsApp::HitRow(int y) const {
	if (y < ListTop() || y >= ListBottom() || rowHeight <= 0) return -1;
	const int row = (y - ListTop() + listScroll) / rowHeight;
	return row >= 0 && row < static_cast<int>(threads.size()) ? row : -1;
}

int SmsApp::HitOption(int x, int y) const {
	const Message* pending = PendingMessage();
	if (!pending || y < OptionBarTop() || y >= usableBottom) return -1;
	const int count = static_cast<int>(pending->options.size());
	const int slot = width / max(1, count);
	return max(0, min(count - 1, x / max(1, slot)));
}

// ---- 输入 ----

void SmsApp::HandleInput(Canvas* canvas, PostHandle* post) {
	while (canvas->HasPendingKey()) {
		const int raw = canvas->PopKey();
		if (raw & KEY_RELEASED_FLAG) continue;
		const int key = raw & ~KEY_RELEASED_FLAG;
		if (screen == Screen::List) {
			const int count = static_cast<int>(threads.size());
			if (key == KEY_UP && selection > 0) { selection--; EnsureRowVisible(selection); }
			else if (key == KEY_DOWN && selection + 1 < count) { selection++; EnsureRowVisible(selection); }
			else if (key == KEY_ENTER && selection < count) { OpenChat(canvas, post, threads[selection].with); return; }
		}
		else {
			const Message* pending = PendingMessage();
			const int optionCount = pending ? static_cast<int>(pending->options.size()) : 0;
			if (key == KEY_LEFT && optionSelection > 0) optionSelection--;
			else if (key == KEY_RIGHT && optionSelection + 1 < optionCount) optionSelection++;
			else if (key == KEY_ENTER && optionCount > 0) SendReply(post, optionSelection);
			else if (key == KEY_UP) { chatScroll -= rowHeight / 2; ClampScroll(); stickToBottom = chatScroll >= ChatMaxScroll(); }
			else if (key == KEY_DOWN) { chatScroll += rowHeight / 2; ClampScroll(); stickToBottom = chatScroll >= ChatMaxScroll(); }
		}
	}

	while (canvas->HasPendingMouseEvent()) {
		const MouseEvent event = canvas->PopMouseEvent();
		if (event.button != 0) continue;
		if (event.down) OnPress(event.x, event.y);
		else OnRelease(canvas, post);
	}
	if (pressed) {
		const MouseState mouse = canvas->GetMouseState();
		OnDrag(mouse.x, mouse.y);
	}

	const int wheel = canvas->ConsumeMouseWheel();
	if (wheel != 0) {
		if (screen == Screen::List) listScroll -= wheel * rowHeight;
		else {
			chatScroll -= wheel * rowHeight;
			ClampScroll();
			stickToBottom = chatScroll >= ChatMaxScroll();
		}
		ClampScroll();
	}
}

void SmsApp::OnPress(int x, int y) {
	pressed = true;
	dragging = false;
	pressX = x;
	pressY = y;
	pressScroll = screen == Screen::List ? listScroll : chatScroll;
}

void SmsApp::OnDrag(int x, int y) {
	const int bottom = screen == Screen::List ? ListBottom() : ChatBottom();
	if (pressY < ListTop() || pressY >= bottom) return; // 只有在列表/消息区按下才能拖
	if (!dragging && abs(y - pressY) > max(6, rowHeight / 6)) dragging = true;
	if (!dragging) return;
	if (screen == Screen::List) listScroll = pressScroll - (y - pressY);
	else {
		chatScroll = pressScroll - (y - pressY);
		ClampScroll();
		stickToBottom = chatScroll >= ChatMaxScroll();
	}
	ClampScroll();
}

void SmsApp::OnRelease(Canvas* canvas, PostHandle* post) {
	if (!pressed) return;
	pressed = false;
	if (dragging) { dragging = false; return; }
	// 点击：按按下的位置判定。
	const int x = pressX, y = pressY;
	if (screen == Screen::List) {
		const int row = HitRow(y);
		if (row < 0) return;
		selection = row;
		OpenChat(canvas, post, threads[row].with);
		return;
	}
	if (y < ListTop() && x < width / 4) { Back(canvas, post); return; }
	const int option = HitOption(x, y);
	if (option >= 0) {
		optionSelection = option;
		SendReply(post, option);
	}
}

// ---- 绘制 ----

void SmsApp::Render(Canvas* canvas) {
	if (screen == Screen::Chat) RenderChat(canvas);
	else RenderList(canvas);
}

void SmsApp::FillRoundRect(Canvas* canvas, int x1, int y1, int x2, int y2, int radius) const {
	radius = max(0, min(radius, min((x2 - x1) / 2, (y2 - y1) / 2)));
	if (radius <= 1) { canvas->PutRect(x1, y1, x2, y2, true); return; }
	canvas->PutRect(x1 + radius, y1, x2 - radius, y2, true);
	canvas->PutRect(x1, y1 + radius, x2, y2 - radius, true);
	canvas->PutCircle(x1 + radius, y1 + radius, radius, true);
	canvas->PutCircle(x2 - radius, y1 + radius, radius, true);
	canvas->PutCircle(x1 + radius, y2 - radius, radius, true);
	canvas->PutCircle(x2 - radius, y2 - radius, radius, true);
}

void SmsApp::RenderHeader(Canvas* canvas, const string& title, bool back) {
	SetRgb(canvas, kHeader);
	canvas->PutRect(0, 0, width - 1, ListTop() - 1, true);
	canvas->SetFontSize(titleFont);
	SetRgb(canvas, kText);
	const int textY = (ListTop() - canvas->GetFontHeight()) / 2;
	if (back) {
		const int chevron = max(8, titleFont / 3);
		const int cx = width / 14, cy = ListTop() / 2;
		canvas->PutLine(cx + chevron / 2, cy - chevron, cx - chevron / 2, cy, 3);
		canvas->PutLine(cx - chevron / 2, cy, cx + chevron / 2, cy + chevron, 3);
		PutCentered(canvas, Ellipsize(title, width * 7 / 10, MeasureWith(canvas)), width / 2, textY);
	}
	else {
		canvas->PutString(title, width / 20, textY);
		if (!owner.empty()) {
			canvas->SetFontSize(smallFont);
			SetRgb(canvas, kSubText);
			const string me = Ellipsize(owner, width / 2, MeasureWith(canvas));
			canvas->PutString(me, width - width / 20 - canvas->StringWidth(me), (ListTop() - canvas->GetFontHeight()) / 2);
		}
	}
	canvas->SetColor(40, 40, 52);
	canvas->PutLine(0, ListTop() - 1, width - 1, ListTop() - 1);
}

void SmsApp::RenderList(Canvas* canvas) {
	SetRgb(canvas, kBackground); // ClearScreen固定清成黑色，底色自己铺
	canvas->PutRect(0, 0, width - 1, height - 1, true);
	const int left = width / 20;

	canvas->SetFontSize(contentFont);
	const int contentHeight = canvas->GetFontHeight();
	canvas->SetFontSize(smallFont);
	const int smallHeight = canvas->GetFontHeight();
	for (size_t i = 0; i < threads.size(); i++) {
		const int index = static_cast<int>(i);
		const int y = ListTop() + index * rowHeight - listScroll;
		if (y + rowHeight <= ListTop() || y >= ListBottom()) continue;
		const ThreadRow& row = threads[i];
		if (index == selection) {
			canvas->SetColor(30, 30, 40);
			canvas->PutRect(0, y, width - 1, y + rowHeight - 1, true);
		}
		// 头像：姓名首字 + 按名字算出的底色
		const int cx = left + avatarRadius, cy = y + rowHeight / 2;
		SetRgb(canvas, AvatarColor(row.with));
		canvas->PutCircle(cx, cy, avatarRadius, true);
		canvas->SetFontSize(max(14, avatarRadius));
		SetRgb(canvas, kText);
		PutCentered(canvas, FirstChar(row.with), cx, cy - canvas->GetFontHeight() / 2);

		const int textLeft = cx + avatarRadius + width / 30;
		const int textTop = y + (rowHeight - contentHeight - smallHeight) / 2;
		canvas->SetFontSize(smallFont);
		const string when = ListTime(row.date, row.time, today);
		const int whenWidth = canvas->StringWidth(when);
		SetRgb(canvas, kSubText);
		canvas->PutString(when, width - left - whenWidth, textTop + (contentHeight - smallHeight) / 2);

		canvas->SetFontSize(contentFont);
		SetRgb(canvas, kText);
		canvas->PutString(Ellipsize(row.with, width - left - whenWidth - textLeft - width / 30, MeasureWith(canvas)), textLeft, textTop);

		// 第二行：[待回复] + 预览，右侧未读数
		canvas->SetFontSize(smallFont);
		int previewRight = width - left;
		if (row.unread > 0) {
			const string count = row.unread > 99 ? string("99+") : to_string(row.unread);
			const int radius = max(smallHeight / 2 + 2, canvas->StringWidth(count) / 2 + 4);
			const int bx = width - left - radius, by = textTop + contentHeight + smallHeight / 2;
			SetRgb(canvas, kUnread);
			FillRoundRect(canvas, bx - radius, by - smallHeight / 2 - 2, bx + radius, by + smallHeight / 2 + 2, smallHeight / 2 + 2);
			SetRgb(canvas, kText);
			PutCentered(canvas, count, bx, by - smallHeight / 2);
			previewRight = bx - radius - width / 40;
		}
		int previewLeft = textLeft;
		if (row.pending) {
			const string tag = "[待回复]";
			SetRgb(canvas, kAccent);
			canvas->PutString(tag, previewLeft, textTop + contentHeight);
			previewLeft += canvas->StringWidth(tag) + width / 80;
		}
		SetRgb(canvas, kSubText);
		canvas->PutString(Ellipsize(row.preview, previewRight - previewLeft, MeasureWith(canvas)), previewLeft, textTop + contentHeight);

		canvas->SetColor(34, 34, 44);
		canvas->PutLine(textLeft, y + rowHeight - 1, width - 1, y + rowHeight - 1);
	}
	if (ListMaxScroll() > 0) {
		const int view = ListBottom() - ListTop();
		const int total = static_cast<int>(threads.size()) * rowHeight;
		const int barLength = max(20, view * view / max(1, total));
		const int barTop = ListTop() + (view - barLength) * listScroll / max(1, ListMaxScroll());
		canvas->SetColor(80, 80, 92);
		canvas->PutRect(width - 4, barTop, width - 2, barTop + barLength, true);
	}

	RenderHeader(canvas, "信息", false);

	if (threads.empty()) {
		canvas->SetFontSize(contentFont);
		SetRgb(canvas, loadError ? kError : kSubText);
		const char* hint = loadError ? "无法读取短信" : (owner.empty() ? "没有正在操控的市民" : "没有短信");
		PutCentered(canvas, hint, width / 2, (ListTop() + ListBottom()) / 2 - canvas->GetFontHeight() / 2);
	}
}

void SmsApp::RenderChat(Canvas* canvas) {
	SetRgb(canvas, kBackground);
	canvas->PutRect(0, 0, width - 1, height - 1, true);
	const int side = width / 25;

	canvas->SetFontSize(contentFont);
	const int lineHeight = canvas->GetFontHeight();
	int y = ListTop() + bubbleGap - chatScroll;
	for (const Message& message : messages) {
		if (message.separator) {
			if (y + separatorHeight > ListTop() && y < ChatBottom()) {
				canvas->SetFontSize(smallFont);
				SetRgb(canvas, kSubText);
				const string stamp = message.date == today ? message.time : ListTime(message.date, message.time, today) + " " + message.time;
				PutCentered(canvas, stamp, width / 2, y + (separatorHeight - canvas->GetFontHeight()) / 2);
			}
			y += separatorHeight;
		}
		if (y + message.bubbleHeight > ListTop() && y < ChatBottom()) {
			const int x1 = message.mine ? width - side - message.bubbleWidth : side;
			SetRgb(canvas, message.mine ? kAccent : kOtherBubble);
			FillRoundRect(canvas, x1, y, x1 + message.bubbleWidth, y + message.bubbleHeight, bubblePad + 2);
			canvas->SetFontSize(contentFont);
			SetRgb(canvas, kText);
			for (size_t k = 0; k < message.lines.size(); k++) {
				canvas->PutString(message.lines[k], x1 + bubblePad, y + bubblePad + static_cast<int>(k) * lineHeight);
			}
		}
		y += message.bubbleHeight + bubbleGap;
	}

	// 底栏：待回复时是选项按钮，否则是提示
	SetRgb(canvas, kHeader);
	canvas->PutRect(0, OptionBarTop(), width - 1, usableBottom - 1, true);
	canvas->SetColor(40, 40, 52);
	canvas->PutLine(0, OptionBarTop(), width - 1, OptionBarTop());
	const Message* pending = PendingMessage();
	if (pending) {
		const int count = static_cast<int>(pending->options.size());
		const int slot = width / max(1, count);
		const int top = OptionBarTop() + bubbleGap;
		canvas->SetFontSize(contentFont);
		for (int i = 0; i < count; i++) {
			const int x1 = i * slot + side / 2, x2 = (i + 1) * slot - side / 2;
			const bool selected = i == optionSelection;
			if (selected) SetRgb(canvas, kAccent);
			else canvas->SetColor(58, 58, 70);
			FillRoundRect(canvas, x1, top, x2, top + optionButtonHeight, optionButtonHeight / 2);
			SetRgb(canvas, kText);
			const string text = Ellipsize(pending->options[i], x2 - x1 - side, MeasureWith(canvas));
			PutCentered(canvas, text, (x1 + x2) / 2, top + (optionButtonHeight - canvas->GetFontHeight()) / 2);
		}
	}
	else {
		canvas->SetFontSize(smallFont);
		if (!lastError.empty()) SetRgb(canvas, kError);
		else SetRgb(canvas, kSubText);
		const string hint = lastError.empty() ? string("暂不支持发送消息") : lastError;
		PutCentered(canvas, hint, width / 2, OptionBarTop() + (optionBarHeight - canvas->GetFontHeight()) / 2);
	}

	RenderHeader(canvas, chatWith, true);
}
