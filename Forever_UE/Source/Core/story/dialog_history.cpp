#include "story/dialog_history.h"

#include "common/archive.h"

#include <algorithm>

using namespace std;

namespace {
	// 字段分隔符：二元组不跨过它，查询里不会出现(规范化把控制字符留着，但NUL输入框打不出来)。
	constexpr char32_t kSeparator = 0;

	// 规范化单个码点：ASCII大写转小写；全角ASCII(U+FF01~FF5E)转半角再转小写；全角空格转半角空格。
	char32_t Fold(char32_t c) {
		if (c >= 0xFF01 && c <= 0xFF5E) c -= 0xFEE0;
		else if (c == 0x3000) c = U' ';
		if (c >= U'A' && c <= U'Z') c += U'a' - U'A';
		return c;
	}

	// UTF-8解码+规范化，坏字节按U+FFFD。
	void AppendFolded(const string& text, u32string& out) {
		const size_t n = text.size();
		size_t i = 0;
		while (i < n) {
			const unsigned char b = static_cast<unsigned char>(text[i]);
			char32_t c = 0xFFFD;
			size_t len = 1;
			if (b < 0x80) { c = b; }
			else if ((b >> 5) == 0x6 && i + 1 < n) { c = ((b & 0x1F) << 6) | (text[i + 1] & 0x3F); len = 2; }
			else if ((b >> 4) == 0xE && i + 2 < n) { c = ((b & 0x0F) << 12) | ((text[i + 1] & 0x3F) << 6) | (text[i + 2] & 0x3F); len = 3; }
			else if ((b >> 3) == 0x1E && i + 3 < n) {
				c = ((b & 0x07) << 18) | ((text[i + 1] & 0x3F) << 12) | ((text[i + 2] & 0x3F) << 6) | (text[i + 3] & 0x3F); len = 4;
			}
			out.push_back(Fold(c));
			i += len;
		}
	}

	bool IsBlank(char32_t c) { return c == U' ' || c == U'\t' || c == U'\r' || c == U'\n'; }

	u32string NormalizeQuery(const string& query) {
		u32string q;
		AppendFolded(query, q);
		size_t begin = 0, end = q.size();
		while (begin < end && IsBlank(q[begin])) begin++;
		while (end > begin && IsBlank(q[end - 1])) end--;
		return q.substr(begin, end - begin);
	}

	uint64_t Bigram(char32_t a, char32_t b) { return (static_cast<uint64_t>(a) << 32) | static_cast<uint64_t>(b); }

	// 有序表里加入doc(已在就不动)。新记录总在末尾，直接追加；给旧组补内容才走二分插入。
	void AddPosting(vector<uint32_t>& list, uint32_t doc) {
		if (list.empty() || list.back() < doc) { list.push_back(doc); return; }
		auto it = lower_bound(list.begin(), list.end(), doc);
		if (it == list.end() || *it != doc) list.insert(it, doc);
	}

	void WriteTime(ByteWriter& w, const Time& t) {
		w.I32(t.GetYear()); w.I32(t.GetMonth()); w.I32(t.GetDay());
		w.I32(t.GetHour()); w.I32(t.GetMinute()); w.I32(t.GetSecond()); w.I32(t.GetMillisecond());
	}

	Time ReadTime(ByteReader& r) {
		int year = r.I32(), month = r.I32(), day = r.I32();
		int hour = r.I32(), minute = r.I32(), second = r.I32(), millisecond = r.I32();
		return Time(year, month, day, hour, minute, second, millisecond);
	}
}

// ---- TextIndex ----

void DialogHistory::TextIndex::Clear() {
	texts.clear();
	bigrams.clear();
	unigrams.clear();
	version++;
	lastQuery.clear();
	lastResult.clear();
	lastVersion = UINT64_MAX;
}

void DialogHistory::TextIndex::Append(uint32_t doc, const string& field) {
	if (doc > texts.size()) return;
	if (doc == texts.size()) texts.emplace_back();
	u32string& text = texts[doc];
	if (!text.empty()) text.push_back(kSeparator);
	const size_t begin = text.size();
	AppendFolded(field, text);
	for (size_t i = begin; i < text.size(); i++) {
		AddPosting(unigrams[text[i]], doc);
		// 二元组的前一个码点可以是本字段第一个之前的分隔符：那种不建(i>begin才建)。
		if (i > begin) AddPosting(bigrams[Bigram(text[i - 1], text[i])], doc);
	}
	version++;
}

void DialogHistory::TextIndex::Search(const string& query, vector<int>& out) {
	out.clear();
	const u32string q = NormalizeQuery(query);
	if (q.empty()) {
		out.reserve(texts.size());
		for (size_t i = 0; i < texts.size(); i++) out.push_back(static_cast<int>(i));
		return;
	}

	vector<uint32_t> result;
	if (lastVersion == version && !lastQuery.empty() && q.find(lastQuery) != u32string::npos) {
		// 逐字输入：新查询包含上一次的，结果只会是上次结果的子集，复核即可。
		for (uint32_t doc : lastResult) {
			if (texts[doc].find(q) != u32string::npos) result.push_back(doc);
		}
	}
	else if (q.size() == 1) {
		auto it = unigrams.find(q[0]);
		if (it != unigrams.end()) result = it->second;
	}
	else {
		// 查询里所有不同二元组的表，从最短的开始求交集，再复核连续出现(二元组都在≠子串在)。
		vector<const vector<uint32_t>*> lists;
		vector<uint64_t> seen;
		bool missing = false;
		for (size_t i = 1; i < q.size() && !missing; i++) {
			const uint64_t gram = Bigram(q[i - 1], q[i]);
			if (find(seen.begin(), seen.end(), gram) != seen.end()) continue;
			seen.push_back(gram);
			auto it = bigrams.find(gram);
			if (it == bigrams.end()) missing = true;
			else lists.push_back(&it->second);
		}
		if (!missing && !lists.empty()) {
			sort(lists.begin(), lists.end(), [](const auto* a, const auto* b) { return a->size() < b->size(); });
			vector<uint32_t> candidates = *lists[0];
			vector<uint32_t> merged;
			for (size_t k = 1; k < lists.size() && !candidates.empty(); k++) {
				merged.clear();
				set_intersection(candidates.begin(), candidates.end(), lists[k]->begin(), lists[k]->end(), back_inserter(merged));
				candidates.swap(merged);
			}
			for (uint32_t doc : candidates) {
				if (lists.size() == 1 && q.size() == 2) { result.push_back(doc); continue; } // 两个字的查询就是一个二元组，不用复核
				if (texts[doc].find(q) != u32string::npos) result.push_back(doc);
			}
		}
	}

	lastQuery = q;
	lastResult = result;
	lastVersion = version;
	out.reserve(result.size());
	for (uint32_t doc : result) out.push_back(static_cast<int>(doc));
}

// ---- DialogHistory ----

void DialogHistory::Clear() {
	groups.clear();
	background.clear();
	groupIndex.Clear();
	backgroundIndex.Clear();
}

void DialogHistory::AddBackground(const Time& time, const string& speaker, const string& content) {
	const uint32_t doc = static_cast<uint32_t>(background.size());
	background.push_back({ time, speaker, content });
	backgroundIndex.Append(doc, speaker);
	backgroundIndex.Append(doc, content);
}

int DialogHistory::BeginGroup(const Time& time, const string& sourceKind, const string& sourceName, const string& option) {
	const uint32_t doc = static_cast<uint32_t>(groups.size());
	DialogHistoryGroup group;
	group.time = time;
	group.sourceKind = sourceKind;
	group.sourceName = sourceName;
	group.option = option;
	groups.push_back(move(group));
	groupIndex.Append(doc, sourceName);
	groupIndex.Append(doc, option);
	return static_cast<int>(doc);
}

int DialogHistory::AddLine(int group, const string& speaker, const string& content) {
	if (group < 0 || group >= static_cast<int>(groups.size())) return -1;
	DialogHistoryLine line;
	line.speaker = speaker;
	line.content = content;
	groups[group].lines.push_back(move(line));
	groupIndex.Append(static_cast<uint32_t>(group), speaker);
	groupIndex.Append(static_cast<uint32_t>(group), content);
	return static_cast<int>(groups[group].lines.size()) - 1;
}

int DialogHistory::AddOptions(int group, const vector<string>& options) {
	if (group < 0 || group >= static_cast<int>(groups.size()) || options.empty()) return -1;
	DialogHistoryLine line;
	line.options = options;
	groups[group].lines.push_back(move(line));
	for (const string& option : options) groupIndex.Append(static_cast<uint32_t>(group), option);
	return static_cast<int>(groups[group].lines.size()) - 1;
}

void DialogHistory::ChooseOption(int group, int line, int index) {
	if (group < 0 || group >= static_cast<int>(groups.size())) return;
	vector<DialogHistoryLine>& lines = groups[group].lines;
	if (line < 0 || line >= static_cast<int>(lines.size())) return;
	if (index < 0 || index >= static_cast<int>(lines[line].options.size())) return;
	lines[line].chosen = index;
}

const vector<DialogHistoryGroup>& DialogHistory::GetGroups() const { return groups; }

const vector<DialogHistoryEntry>& DialogHistory::GetBackground() const { return background; }

void DialogHistory::SearchGroups(const string& query, vector<int>& out) { groupIndex.Search(query, out); }

void DialogHistory::SearchBackground(const string& query, vector<int>& out) { backgroundIndex.Search(query, out); }

void DialogHistory::Save(ByteWriter& w) const {
	w.U32(static_cast<uint32_t>(groups.size()));
	for (const DialogHistoryGroup& group : groups) {
		WriteTime(w, group.time);
		w.Str(group.sourceKind);
		w.Str(group.sourceName);
		w.Str(group.option);
		w.U32(static_cast<uint32_t>(group.lines.size()));
		for (const DialogHistoryLine& line : group.lines) {
			w.Str(line.speaker);
			w.Str(line.content);
			w.U32(static_cast<uint32_t>(line.options.size()));
			for (const string& option : line.options) w.Str(option);
			w.I32(line.chosen);
		}
	}
	w.U32(static_cast<uint32_t>(background.size()));
	for (const DialogHistoryEntry& entry : background) {
		WriteTime(w, entry.time);
		w.Str(entry.speaker);
		w.Str(entry.content);
	}
}

bool DialogHistory::Load(ByteReader& r) {
	Clear();
	const uint32_t groupCount = r.U32();
	for (uint32_t g = 0; g < groupCount && !r.Failed(); g++) {
		const Time time = ReadTime(r);
		const string sourceKind = r.Str();
		const string sourceName = r.Str();
		const string option = r.Str();
		const int group = BeginGroup(time, sourceKind, sourceName, option);
		const uint32_t lineCount = r.U32();
		for (uint32_t l = 0; l < lineCount && !r.Failed(); l++) {
			const string speaker = r.Str();
			const string content = r.Str();
			vector<string> options(r.U32());
			for (string& text : options) text = r.Str();
			const int chosen = r.I32();
			if (r.Failed()) break;
			if (options.empty()) AddLine(group, speaker, content);
			else ChooseOption(group, AddOptions(group, options), chosen);
		}
	}
	const uint32_t entryCount = r.Failed() ? 0 : r.U32();
	for (uint32_t e = 0; e < entryCount && !r.Failed(); e++) {
		const Time time = ReadTime(r);
		const string speaker = r.Str();
		const string content = r.Str();
		if (r.Failed()) break;
		AddBackground(time, speaker, content);
	}
	return !r.Failed();
}
