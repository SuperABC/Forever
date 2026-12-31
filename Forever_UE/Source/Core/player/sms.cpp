#include "sms.h"

#include <algorithm>
#include <unordered_map>
#include "player/canvas.h"
#include "common/json.h"
#include <cstdint>
#include <cstdlib>


using namespace std;

int64_t SmsStore::Send(const string& from, const string& to, const string& content,
	const vector<string>& options, const string& label, const string& senderScript, const Time& now) {
	SmsMessage message;
	message.id = nextId++;
	message.from = from;
	message.to = to;
	message.content = content;
	message.label = label;
	message.options = options;
	message.time = now;
	message.senderScript = senderScript;
	messages.push_back(move(message));
	deliveries.push_back({ messages.back().id, string() });
	changeCount++;
	const int64_t id = messages.back().id;
	Trim();
	return id;
}

string SmsStore::Reply(int64_t id, int option, const string& replier, const Time& now, int64_t* outReplyId) {
	SmsMessage* original = FindMutable(id);
	if (!original) return "no sms with id " + to_string(id);
	if (original->to != replier) return "sms " + to_string(id) + " was not sent to " + replier;
	if (original->options.empty()) return "sms " + to_string(id) + " has no reply options";
	if (original->reply >= 0) return "sms " + to_string(id) + " was already replied";
	if (option < 0 || option >= static_cast<int>(original->options.size())) return "option " + to_string(option) + " is out of range";

	original->reply = option;
	original->read = true;
	SmsMessage reply;
	reply.id = nextId++;
	reply.from = replier;
	reply.to = original->from;
	reply.content = original->options[option];
	reply.label = original->label;
	reply.replyTo = original->id;
	reply.time = now;
	const string extraScript = original->senderScript; // push_back可能让original失效，先拷出来
	messages.push_back(move(reply));
	const int64_t replyId = messages.back().id;
	deliveries.push_back({ replyId, extraScript });
	changeCount++;
	if (outReplyId) *outReplyId = replyId;
	Trim();
	return string();
}

vector<SmsStore::Thread> SmsStore::Threads(const string& owner) const {
	vector<Thread> threads;
	if (owner.empty()) return threads;
	unordered_map<string, size_t> index;
	for (const SmsMessage& message : messages) {
		const bool sent = message.from == owner;
		const bool received = message.to == owner;
		if (!sent && !received) continue;
		const string& other = sent ? message.to : message.from;
		auto it = index.find(other);
		if (it == index.end()) {
			it = index.emplace(other, threads.size()).first;
			threads.push_back(Thread{ other });
		}
		Thread& thread = threads[it->second];
		thread.last = &message; // messages按id递增，最后一次赋值就是最新一条
		if (received && !sent && !message.read) thread.unread++;
	}
	for (Thread& thread : threads) {
		const SmsMessage* last = thread.last;
		thread.pending = last && last->to == owner && last->from != owner && !last->options.empty() && last->reply < 0;
	}
	sort(threads.begin(), threads.end(), [](const Thread& a, const Thread& b) {
		if (a.last->time != b.last->time) return a.last->time > b.last->time;
		return a.last->id > b.last->id;
	});
	return threads;
}

vector<const SmsMessage*> SmsStore::Conversation(const string& owner, const string& other) const {
	vector<const SmsMessage*> result;
	if (owner.empty()) return result;
	for (const SmsMessage& message : messages) {
		if ((message.from == owner && message.to == other) || (message.from == other && message.to == owner)) result.push_back(&message);
	}
	return result;
}

int SmsStore::MarkRead(const string& owner, const string& other) {
	int count = 0;
	for (SmsMessage& message : messages) {
		if (message.to == owner && message.from == other && !message.read) {
			message.read = true;
			count++;
		}
	}
	if (count > 0) changeCount++;
	return count;
}

int SmsStore::Unread(const string& owner) const {
	if (owner.empty()) return 0;
	int count = 0;
	for (const SmsMessage& message : messages) {
		if (message.to == owner && message.from != owner && !message.read) count++;
	}
	return count;
}

const SmsMessage* SmsStore::Find(int64_t id) const {
	auto it = lower_bound(messages.begin(), messages.end(), id, [](const SmsMessage& m, int64_t value) { return m.id < value; });
	return it != messages.end() && it->id == id ? &*it : nullptr;
}

SmsMessage* SmsStore::FindMutable(int64_t id) {
	return const_cast<SmsMessage*>(Find(id));
}

vector<SmsDelivery> SmsStore::ConsumeDeliveries() {
	vector<SmsDelivery> taken;
	taken.swap(deliveries);
	return taken;
}

void SmsStore::Trim() {
	if (messages.size() <= kMaxMessages) return;
	// 带选项且还没回复的短信是玩家可操作的状态，不能当普通旧消息删掉(删了Reply就找不到原短信)。
	// 先删最旧的可删消息；如果全是待回复短信就允许暂时超过上限，等回复后再收回。
	size_t excess = messages.size() - kMaxMessages;
	for (vector<SmsMessage>::iterator it = messages.begin(); it != messages.end() && excess > 0;) {
		if (!it->options.empty() && it->reply < 0) {
			++it;
			continue;
		}
		it = messages.erase(it);
		--excess;
	}
}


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

void SmsApp::Init(Canvas* canvas, RequestHandle* request) {
	Layout(canvas);
	screen = Screen::List;
	selection = 0;
	listScroll = 0;
	Sync(canvas, request, true);
}

void SmsApp::Refresh(Canvas* canvas, RequestHandle* request) {
	Layout(canvas);
	Sync(canvas, request, true);
}

void SmsApp::Back(Canvas* canvas, RequestHandle* request) {
	if (screen == Screen::Chat) {
		screen = Screen::List;
		lastError.clear();
		Sync(canvas, request, true);
	}
}

void SmsApp::Loop(Canvas* canvas, int ms, RequestHandle* request) {
	Layout(canvas);
	Sync(canvas, request, false);
	// 正在看这个会话(前台、真的在画)才算已读；后台跑逻辑不标已读。
	if (screen == Screen::Chat && canvas->IsDrawEnabled() && request) {
		const bool hasUnread = any_of(threads.begin(), threads.end(), [this](const ThreadRow& row) { return row.with == chatWith && row.unread > 0; });
		if (hasUnread) {
			JsonValue params(DATA_OBJECT);
			params["with"] = chatWith;
			request->Post("sms read", params);
			Sync(canvas, request, false); // 变更计数变了，立刻重新取，蓝点这一帧就消失
		}
	}
	HandleInput(canvas, request);
	if (canvas->IsDrawEnabled()) Render(canvas);
}

// ---- 数据 ----

void SmsApp::Sync(Canvas* canvas, RequestHandle* request, bool force) {
	if (!request) { loadError = true; return; }
	if (request->Get("sms changes") != RequestStatus::Ok) {
		loadError = true;
		threads.clear();
		messages.clear();
		return;
	}
	const JsonValue& result = request->GetResponse();
	loadError = false;
	const double newChanges = result["changes"].AsDouble();
	const string newOwner = result["owner"].AsString();
	// 跨天也要刷新“今天”（列表里今天显示时刻、以前显示月-日）。日期变化本身不增加短信变更计数。
	string newToday = today;
	if (request->Get("game time") == RequestStatus::Ok) newToday = request->GetResponse()["date"].AsString();
	if (!force && newChanges == changes && newOwner == owner && newToday == today) return;
	if (newOwner != owner) { // 切换了操控的市民：回到列表
		screen = Screen::List;
		chatWith.clear();
		messages.clear();
		selection = 0;
		listScroll = 0;
	}
	changes = newChanges;
	owner = newOwner;
	today = newToday;

	LoadThreads(request);
	if (screen == Screen::Chat) LoadChat(canvas, request);
}

void SmsApp::LoadThreads(RequestHandle* request) {
	threads.clear();
	if (owner.empty()) return;
	if (request->Get("sms threads") != RequestStatus::Ok) return;
	const JsonValue& result = request->GetResponse();
	if (!result["threads"].IsArray()) return;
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

void SmsApp::LoadChat(Canvas* canvas, RequestHandle* request) {
	messages.clear();
	if (owner.empty() || chatWith.empty()) return;
	JsonValue params(DATA_OBJECT);
	params["with"] = chatWith;
	const bool loaded = request->Get("sms messages", params) == RequestStatus::Ok;
	const JsonValue& result = request->GetResponse();
	if (loaded && result["messages"].IsArray()) {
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
	const int pendingId = pending ? pending->id : -1;
	if (pendingId != optionsFor) { // 新的一条待回复：从第一个选项、选项栏顶部开始
		optionsFor = pendingId;
		optionSelection = 0;
		optionScroll = 0;
	}
	optionSelection = pending ? min(optionSelection, static_cast<int>(pending->options.size()) - 1) : 0;
	optionSelection = max(0, optionSelection);
	layoutWidth = -1;
	Layout(canvas); // 选项栏高度跟着待回复的那条变
	if (stickToBottom) chatScroll = ChatMaxScroll();
	ClampScroll();
}

void SmsApp::OpenChat(Canvas* canvas, RequestHandle* request, const string& with) {
	chatWith = with;
	screen = Screen::Chat;
	stickToBottom = true;
	optionSelection = 0;
	optionScroll = 0;
	optionsFor = -1;
	lastError.clear();
	LoadChat(canvas, request);
}

void SmsApp::SendReply(RequestHandle* request, int option) {
	const Message* pending = PendingMessage();
	if (!pending || !request || option < 0 || option >= static_cast<int>(pending->options.size())) return;
	JsonValue params(DATA_OBJECT);
	params["id"] = pending->id;
	params["option"] = option;
	if (request->Post("sms reply", params) != RequestStatus::Ok) {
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

	LayoutMessages(canvas);
	// 选项栏：按内容高度，封顶在可用区的一半(剩下一半看消息)，超出部分在选项栏里滚。
	optionBarHeight = PendingMessage() ? min(optionContentHeight, (usableBottom - headerHeight) / 2) : smallFont * 2 + bubbleGap;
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
	LayoutOptions(canvas);
}

void SmsApp::LayoutOptions(Canvas* canvas) {
	optionLines.clear();
	optionTops.clear();
	optionHeights.clear();
	optionContentHeight = 0;
	const Message* pending = PendingMessage();
	if (!pending) return;
	canvas->SetFontSize(contentFont);
	const int lineHeight = canvas->GetFontHeight();
	const Measure measure = MeasureWith(canvas);
	const int side = width / 25, padX = bubblePad * 2;
	int y = bubbleGap;
	for (const string& option : pending->options) {
		vector<string> lines = Wrap(option, width - side * 2 - padX * 2, measure);
		const int h = max(optionButtonHeight, static_cast<int>(lines.size()) * lineHeight + bubblePad * 2);
		optionLines.push_back(move(lines));
		optionTops.push_back(y);
		optionHeights.push_back(h);
		y += h + bubbleGap;
	}
	optionContentHeight = y;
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

int SmsApp::OptionMaxScroll() const {
	return PendingMessage() ? max(0, optionContentHeight - optionBarHeight) : 0;
}

void SmsApp::ClampScroll() {
	listScroll = max(0, min(listScroll, ListMaxScroll()));
	chatScroll = max(0, min(chatScroll, ChatMaxScroll()));
	optionScroll = max(0, min(optionScroll, OptionMaxScroll()));
}

void SmsApp::EnsureOptionVisible(int index) {
	if (index < 0 || index >= static_cast<int>(optionTops.size())) return;
	const int top = optionTops[index] - bubbleGap;
	const int bottom = optionTops[index] + optionHeights[index] + bubbleGap;
	if (top < optionScroll) optionScroll = top;
	else if (bottom > optionScroll + optionBarHeight) optionScroll = bottom - optionBarHeight;
	ClampScroll();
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
	const int side = width / 25;
	if (x < side || x > width - side) return -1;
	const int contentY = y - OptionBarTop() + optionScroll;
	for (size_t i = 0; i < optionTops.size(); i++) {
		if (contentY >= optionTops[i] && contentY < optionTops[i] + optionHeights[i]) return static_cast<int>(i);
	}
	return -1; // 点在两个选项的间隙里
}

// ---- 输入 ----

void SmsApp::HandleInput(Canvas* canvas, RequestHandle* request) {
	while (canvas->HasPendingKey()) {
		const int raw = canvas->PopKey();
		if (raw & KEY_RELEASED_FLAG) continue;
		const int key = raw & ~KEY_RELEASED_FLAG;
		if (screen == Screen::List) {
			const int count = static_cast<int>(threads.size());
			if (key == KEY_UP && selection > 0) { selection--; EnsureRowVisible(selection); }
			else if (key == KEY_DOWN && selection + 1 < count) { selection++; EnsureRowVisible(selection); }
			else if (key == KEY_ENTER && selection < count) { OpenChat(canvas, request, threads[selection].with); return; }
		}
		else {
			const Message* pending = PendingMessage();
			const int optionCount = pending ? static_cast<int>(pending->options.size()) : 0;
			// 有待回复时上下(左右同)在选项之间移动；没有时上下滚消息。
			if (optionCount > 0 && (key == KEY_UP || key == KEY_LEFT)) {
				if (optionSelection > 0) optionSelection--;
				EnsureOptionVisible(optionSelection);
			}
			else if (optionCount > 0 && (key == KEY_DOWN || key == KEY_RIGHT)) {
				if (optionSelection + 1 < optionCount) optionSelection++;
				EnsureOptionVisible(optionSelection);
			}
			else if (key == KEY_ENTER && optionCount > 0) SendReply(request, optionSelection);
			else if (key == KEY_UP) { chatScroll -= rowHeight / 2; ClampScroll(); stickToBottom = chatScroll >= ChatMaxScroll(); }
			else if (key == KEY_DOWN) { chatScroll += rowHeight / 2; ClampScroll(); stickToBottom = chatScroll >= ChatMaxScroll(); }
		}
	}

	while (canvas->HasPendingMouseEvent()) {
		const MouseEvent event = canvas->PopMouseEvent();
		if (event.button != 0) continue;
		if (event.down) OnPress(event.x, event.y);
		else OnRelease(canvas, request);
	}
	if (pressed) {
		const MouseState mouse = canvas->GetMouseState();
		OnDrag(mouse.x, mouse.y);
	}

	const int wheel = canvas->ConsumeMouseWheel();
	if (wheel != 0) {
		const int mouseY = canvas->GetMouseState().y;
		if (screen == Screen::List) listScroll -= wheel * rowHeight;
		else if (PendingMessage() && mouseY >= OptionBarTop() && mouseY < usableBottom) optionScroll -= wheel * rowHeight / 2;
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
	pressInOptions = screen == Screen::Chat && PendingMessage() && y >= OptionBarTop() && y < usableBottom;
	pressScroll = screen == Screen::List ? listScroll : (pressInOptions ? optionScroll : chatScroll);
}

void SmsApp::OnDrag(int x, int y) {
	if (pressInOptions) { // 选项栏里拖：滚选项(只有选项超出选项栏时才有得滚)，松手不算点击
		if (!dragging && abs(y - pressY) > max(6, rowHeight / 6)) dragging = true;
		if (!dragging) return;
		optionScroll = pressScroll - (y - pressY);
		ClampScroll();
		return;
	}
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

void SmsApp::OnRelease(Canvas* canvas, RequestHandle* request) {
	if (!pressed) return;
	pressed = false;
	if (dragging) { dragging = false; return; }
	// 点击：按按下的位置判定。
	const int x = pressX, y = pressY;
	if (screen == Screen::List) {
		const int row = HitRow(y);
		if (row < 0) return;
		selection = row;
		OpenChat(canvas, request, threads[row].with);
		return;
	}
	if (y < ListTop() && x < width / 4) { Back(canvas, request); return; }
	const int option = HitOption(x, y);
	if (option >= 0) {
		optionSelection = option;
		SendReply(request, option);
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

	// Canvas没有裁剪：选项栏先画(滚出栏顶的按钮会画到消息区)，存下这块，再铺消息区底色盖掉溢出的部分、画消息，
	// 最后把选项栏盖回去(盖掉消息溢出到栏里的部分)。底部导航栏Phone在app之后画，栏底不用管。
	const Message* pending = PendingMessage();
	if (pending) {
		RenderOptions(canvas);
		canvas->GetImage(0, OptionBarTop(), width - 1, usableBottom - 1, optionPanelImage);
		SetRgb(canvas, kBackground);
		canvas->PutRect(0, 0, width - 1, OptionBarTop() - 1, true);
	}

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

	// 底栏：待回复时是选项按钮(上面已经画好存着)，否则是提示
	if (pending) canvas->PutImage(0, OptionBarTop(), optionPanelImage);
	else {
		SetRgb(canvas, kHeader);
		canvas->PutRect(0, OptionBarTop(), width - 1, usableBottom - 1, true);
		canvas->SetColor(40, 40, 52);
		canvas->PutLine(0, OptionBarTop(), width - 1, OptionBarTop());
		canvas->SetFontSize(smallFont);
		if (!lastError.empty()) SetRgb(canvas, kError);
		else SetRgb(canvas, kSubText);
		const string hint = lastError.empty() ? string("暂不支持发送消息") : lastError;
		PutCentered(canvas, hint, width / 2, OptionBarTop() + (optionBarHeight - canvas->GetFontHeight()) / 2);
	}

	RenderHeader(canvas, chatWith, true);
}

void SmsApp::RenderOptions(Canvas* canvas) {
	const int panelTop = OptionBarTop();
	SetRgb(canvas, kHeader);
	canvas->PutRect(0, panelTop, width - 1, usableBottom - 1, true);
	const int side = width / 25, padX = bubblePad * 2;
	canvas->SetFontSize(contentFont);
	const int lineHeight = canvas->GetFontHeight();
	for (size_t i = 0; i < optionTops.size(); i++) {
		const int top = panelTop + optionTops[i] - optionScroll;
		const int h = optionHeights[i];
		if (top + h <= panelTop || top >= usableBottom) continue;
		if (static_cast<int>(i) == optionSelection) SetRgb(canvas, kAccent);
		else canvas->SetColor(58, 58, 70);
		// 单行时是胶囊形；多行时圆角不超过单行按钮的一半，否则长选项两端圆得太厉害。
		FillRoundRect(canvas, side, top, width - side, top + h, min(optionButtonHeight / 2, h / 2));
		SetRgb(canvas, kText);
		const vector<string>& lines = optionLines[i];
		const int textTop = top + (h - static_cast<int>(lines.size()) * lineHeight) / 2;
		for (size_t k = 0; k < lines.size(); k++) {
			canvas->PutString(lines[k], side + padX, textTop + static_cast<int>(k) * lineHeight);
		}
	}
	if (OptionMaxScroll() > 0) { // 选项多到要滚：右侧滚动条
		const int view = optionBarHeight;
		const int barLength = max(20, view * view / max(1, optionContentHeight));
		const int barTop = panelTop + (view - barLength) * optionScroll / max(1, OptionMaxScroll());
		canvas->SetColor(80, 80, 92);
		canvas->PutRect(width - 4, barTop, width - 2, barTop + barLength, true);
	}
	canvas->SetColor(40, 40, 52);
	canvas->PutLine(0, panelTop, width - 1, panelTop);
}
