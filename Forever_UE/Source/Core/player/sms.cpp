#include "sms.h"

#include <algorithm>
#include <unordered_map>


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
	messages.erase(messages.begin(), messages.begin() + (messages.size() - kMaxMessages));
}
