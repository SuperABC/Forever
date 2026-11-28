#pragma once

#include "player/app_mod.h"

#include <functional>
#include <string>
#include <vector>


// 短信app：Core内置(builtin_apps.h)，任何配置下手机桌面上都有。只是显示——短信存在Core的SmsStore(sms.md)，
// 这里经post读写("sms changes"/"sms threads"/"sms thread"/"sms read"/"sms reply")，自己只留界面状态。
// 会话列表页 + 会话页(左灰右绿气泡、按时间分段)，对方最后一条带选项且没回时底部出选项按钮。详见app_sms.md。
class SmsApp : public AppMod {
public:
	static const char* GetId() { return "app_sms"; }
	virtual const char* GetType() const override { return "app_sms"; }
	virtual const char* GetName() override { return "信息"; }

	virtual bool UnitTest(TestPrintFn print) override;
	virtual void Init(Canvas* canvas, PostHandle* post) override;
	virtual void Loop(Canvas* canvas, int ms, PostHandle* post) override;
	virtual void Back(Canvas* canvas, PostHandle* post) override; // 会话页 -> 会话列表
	virtual void Refresh(Canvas* canvas, PostHandle* post) override;

	// ---- 纯逻辑(UnitTest直接测，CoreTest sms套件调) ----
	using Measure = std::function<int(const std::string&)>;
	// 按像素宽度折行，按UTF-8字符边界切，'\n'强制换行；空文本得到一行空串。
	static std::vector<std::string> Wrap(const std::string& text, int maxWidth, const Measure& measure);
	// 姓名的第一个UTF-8字符(头像上显示)。
	static std::string FirstChar(const std::string& text);
	// 列表里的时间：同一天显示"HH:mm"，否则显示"MM-DD"(date是"YYYY-MM-DD")。
	static std::string ListTime(const std::string& date, const std::string& time, const std::string& today);
	// 按UTF-8字符从尾部截断到不超过maxWidth，截了补"…"。
	static std::string Ellipsize(const std::string& text, int maxWidth, const Measure& measure);

private:
	enum class Screen { List, Chat };

	struct ThreadRow {
		std::string with;
		std::string preview;
		std::string date, time;
		int unread = 0;
		bool pending = false;
	};
	struct Message {
		int id = 0;
		bool mine = false;
		std::string content;
		std::vector<std::string> options;
		int reply = -1;
		std::string date, time;
		double stamp = 0.0; // 分钟数，算相邻两条的间隔
		// 布局缓存(按layoutWidth)
		std::vector<std::string> lines;
		int bubbleWidth = 0, bubbleHeight = 0;
		bool separator = false; // 上面要插一行时间
	};

	// ---- 数据 ----
	void Sync(Canvas* canvas, PostHandle* post, bool force);
	void LoadThreads(PostHandle* post);
	void LoadChat(Canvas* canvas, PostHandle* post);
	void OpenChat(Canvas* canvas, PostHandle* post, const std::string& with);
	void SendReply(PostHandle* post, int option);
	const Message* PendingMessage() const; // 对方最后一条带选项且没回复的那条

	// ---- 输入 ----
	void HandleInput(Canvas* canvas, PostHandle* post);
	void OnPress(int x, int y);
	void OnRelease(Canvas* canvas, PostHandle* post);
	void OnDrag(int x, int y);

	// ---- 布局 ----
	void Layout(Canvas* canvas);
	void LayoutMessages(Canvas* canvas);
	int ListTop() const { return headerHeight; }
	int ListBottom() const { return usableBottom; }
	int ChatBottom() const;
	int OptionBarTop() const { return usableBottom - optionBarHeight; }
	int ListMaxScroll() const;
	int ChatMaxScroll() const;
	void ClampScroll();
	void EnsureRowVisible(int index);
	int HitRow(int y) const;
	int HitOption(int x, int y) const;

	// ---- 绘制 ----
	void Render(Canvas* canvas);
	void RenderList(Canvas* canvas);
	void RenderChat(Canvas* canvas);
	void RenderHeader(Canvas* canvas, const std::string& title, bool back);
	void FillRoundRect(Canvas* canvas, int x1, int y1, int x2, int y2, int radius) const;

	std::string owner;          // 当前操控的市民(手机的"我")
	std::string today;          // 游戏里今天的日期"YYYY-MM-DD"
	double changes = -1.0;      // 上次取数据时的变更计数
	bool loadError = false;
	std::vector<ThreadRow> threads;
	std::vector<Message> messages; // 当前会话
	std::string chatWith;

	Screen screen = Screen::List;
	int selection = 0;          // 列表键盘选中行
	int optionSelection = 0;    // 选项键盘选中
	int listScroll = 0;
	int chatScroll = 0;
	int chatContentHeight = 0;
	bool stickToBottom = true;  // 会话页停在底部时，新消息进来继续贴底
	std::string lastError;

	bool pressed = false;
	bool dragging = false;
	int pressX = 0, pressY = 0, pressScroll = 0;

	int width = 0, height = 0, usableBottom = 0, layoutWidth = -1;
	int titleFont = 0, contentFont = 0, smallFont = 0;
	int headerHeight = 0, rowHeight = 0, avatarRadius = 0;
	int bubblePad = 0, bubbleGap = 0, bubbleMaxWidth = 0, separatorHeight = 0;
	int optionBarHeight = 0, optionButtonHeight = 0;
};
