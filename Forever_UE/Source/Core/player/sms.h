#pragma once

#include "common/utility.h"

#include <cstdint>
#include <string>
#include <vector>
#include "player/app_mod.h"
#include "player/canvas.h"
#include <functional>


// 全城短信库：一份列表，每条记发件人/收件人姓名(不是市民指针，姓名全局唯一；发件人也可以是"10086"这种非市民名字)。
// "某个市民的收件箱"是查询时按from/to筛出来的，所以切换操控市民后手机看到的就是那个人的短信。详见sms.md。
// 由Player持有、随world.player段存档；手机短信app(app_sms)只是显示，经请求读写这里。
struct SmsMessage {
	int64_t id = 0;
	std::string from;
	std::string to;
	std::string content;
	std::string label;                // 脚本自己的分类标签，Core不解读
	std::vector<std::string> options; // 可回复选项，空=不可回复
	int reply = -1;                   // 收件人选了第几个选项，-1=还没回
	int64_t replyTo = -1;             // 这条是对哪条的回复，-1=不是回复
	bool read = false;                // 收件人是否已读
	Time time;                        // 发送时的游戏时钟
	std::string senderScript;         // 执行send_sms的脚本key(玩家回复时把回复送回它)；手机里回复产生的为空
};

// 一次待投递：UE层每帧取走，对非玩家操控的收件人发receive_sms，另外发给extraScript(回复时=原短信的senderScript)。
struct SmsDelivery {
	int64_t id = 0;
	std::string extraScript;
};

class SmsStore {
public:
	static constexpr size_t kMaxMessages = 2000; // 超出删最旧的可删消息；带选项且未回复的不删

	// 追加一条，返回id。options每项是已经求值好的文字。
	int64_t Send(const std::string& from, const std::string& to, const std::string& content,
		const std::vector<std::string>& options, const std::string& label, const std::string& senderScript, const Time& now);

	// replier回复第id条的第option个选项：原短信的收件人必须是replier、带选项且没回复过、下标有效。
	// 成功返回空串并把回复的id写进outReplyId，否则返回失败原因、不改任何状态。
	std::string Reply(int64_t id, int option, const std::string& replier, const Time& now, int64_t* outReplyId = nullptr);

	struct Thread {
		std::string other;       // 对方
		const SmsMessage* last = nullptr;
		int unread = 0;          // 对方发给owner、owner没读的
		bool pending = false;    // 对方最后一条带选项且owner还没回
	};
	// owner的全部会话，按最后一条从新到旧排(同一时刻按id)。
	std::vector<Thread> Threads(const std::string& owner) const;
	// owner和other之间的全部短信，按id从旧到新。
	std::vector<const SmsMessage*> Conversation(const std::string& owner, const std::string& other) const;
	// 把other发给owner的标记为已读，返回标了几条。
	int MarkRead(const std::string& owner, const std::string& other);
	int Unread(const std::string& owner) const;

	const SmsMessage* Find(int64_t id) const;
	const std::vector<SmsMessage>& GetMessages() const { return messages; }

	// 变更计数：内存里的整数，新短信/回复/标记已读都加1，app每帧比较它决定要不要重新取数据。不存档。
	uint64_t ChangeCount() const { return changeCount; }

	// 取走待投递队列(UE层每帧调)。不存档：每帧都清空，存档不会发生在一帧中间。
	std::vector<SmsDelivery> ConsumeDeliveries();

private:
	friend class PlayerSaveCodec;
	SmsMessage* FindMutable(int64_t id);
	void Trim();

	std::vector<SmsMessage> messages; // 按id递增
	int64_t nextId = 1;
	uint64_t changeCount = 0;
	std::vector<SmsDelivery> deliveries;
};


// 短信app：Core内置(app.h)，任何配置下手机桌面上都有。只是显示——短信存在Core的SmsStore(sms.md)，
// 这里经请求读写(Get "sms changes"/"sms threads"/"sms messages"，Post "sms read"/"sms reply")，自己只留界面状态。
// 会话列表页 + 会话页(左灰右绿气泡、按时间分段)，对方最后一条带选项且没回时底部出选项按钮
// (上下堆叠、一个一行、长的折行，多了选项栏封顶后自己滚)。详见sms.md。
class SmsApp : public AppMod {
public:
	static const char* GetId() { return "app_sms"; }
	virtual const char* GetType() const override { return "app_sms"; }
	virtual const char* GetName() override { return "SmsApp"; } // 内置app只有这一份，实例名固定
	virtual const char* GetDisplay() override { return "信息"; }

	virtual bool UnitTest(TestPrintFn print) override;
	virtual void Init(Canvas* canvas, RequestHandle* request) override;
	virtual void Loop(Canvas* canvas, int ms, RequestHandle* request) override;
	virtual void Back(Canvas* canvas, RequestHandle* request) override; // 会话页 -> 会话列表
	virtual void Refresh(Canvas* canvas, RequestHandle* request) override;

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
	void Sync(Canvas* canvas, RequestHandle* request, bool force);
	void LoadThreads(RequestHandle* request);
	void LoadChat(Canvas* canvas, RequestHandle* request);
	void OpenChat(Canvas* canvas, RequestHandle* request, const std::string& with);
	void SendReply(RequestHandle* request, int option);
	const Message* PendingMessage() const; // 对方最后一条带选项且没回复的那条

	// ---- 输入 ----
	void HandleInput(Canvas* canvas, RequestHandle* request);
	void OnPress(int x, int y);
	void OnRelease(Canvas* canvas, RequestHandle* request);
	void OnDrag(int x, int y);

	// ---- 布局 ----
	void Layout(Canvas* canvas);
	void LayoutMessages(Canvas* canvas);
	void LayoutOptions(Canvas* canvas); // 待回复那条的选项：每个一行(长的折成多行)，算每个按钮的高度和位置
	int ListTop() const { return headerHeight; }
	int ListBottom() const { return usableBottom; }
	int ChatBottom() const;
	int OptionBarTop() const { return usableBottom - optionBarHeight; }
	int ListMaxScroll() const;
	int ChatMaxScroll() const;
	int OptionMaxScroll() const;
	void ClampScroll();
	void EnsureRowVisible(int index);
	void EnsureOptionVisible(int index);
	int HitRow(int y) const;
	int HitOption(int x, int y) const;

	// ---- 绘制 ----
	void Render(Canvas* canvas);
	void RenderList(Canvas* canvas);
	void RenderChat(Canvas* canvas);
	void RenderHeader(Canvas* canvas, const std::string& title, bool back);
	void RenderOptions(Canvas* canvas);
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
	int optionsFor = -1;        // 选项是哪条短信(id)的：待回复的那条换了就把选中和滚动重置
	int optionScroll = 0;       // 选项栏自己的滚动(选项多/长时选项栏封顶，里面滚)
	int listScroll = 0;
	int chatScroll = 0;
	int chatContentHeight = 0;
	bool stickToBottom = true;  // 会话页停在底部时，新消息进来继续贴底
	std::string lastError;

	bool pressed = false;
	bool dragging = false;
	bool pressInOptions = false; // 在选项栏里按下：拖动滚选项栏，不滚消息
	int pressX = 0, pressY = 0, pressScroll = 0;

	int width = 0, height = 0, usableBottom = 0, layoutWidth = -1;
	int titleFont = 0, contentFont = 0, smallFont = 0;
	int headerHeight = 0, rowHeight = 0, avatarRadius = 0;
	int bubblePad = 0, bubbleGap = 0, bubbleMaxWidth = 0, separatorHeight = 0;
	int optionBarHeight = 0, optionButtonHeight = 0; // 选项栏实际高度 / 单行选项按钮的最小高度
	// 选项布局缓存(和消息一起按layoutWidth重算)：每个选项折好的行、在选项栏内容里的顶部和高度
	std::vector<std::vector<std::string>> optionLines;
	std::vector<int> optionTops, optionHeights;
	int optionContentHeight = 0;
	Bitmap optionPanelImage; // 绘制时裁剪用：先画选项栏存下来，画完消息再盖回去(Canvas没有裁剪)
};
