#pragma once

#include "common/utility.h"

#include <cstdint>
#include <string>
#include <vector>


// 全城短信库：一份列表，每条记发件人/收件人姓名(不是市民指针，姓名全局唯一；发件人也可以是"10086"这种非市民名字)。
// "某个市民的收件箱"是查询时按from/to筛出来的，所以切换操控市民后手机看到的就是那个人的短信。详见sms.md。
// 由Player持有、随world.player段存档；手机短信app(app_sms)只是显示，经post读写这里。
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
	static constexpr size_t kMaxMessages = 2000; // 超出删最旧的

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
