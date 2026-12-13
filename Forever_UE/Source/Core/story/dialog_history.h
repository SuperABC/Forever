#pragma once

#include "common/utility.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class ByteWriter;
class ByteReader;

// 前景对话组里的一行：普通台词(options为空)，或一组选项(options非空，chosen是玩家选中的下标，-1=还没选)。
struct DialogHistoryLine {
	std::string speaker;
	std::string content;
	std::vector<std::string> options;
	int chosen = -1;
};

// 前景对话的一组：一个milestone触发一次产生的对话(含选项分支里的)。sourceKind/sourceName/option只在
// option_dialog触发、点的对象有显示名时非空，否则都空(界面上算"其他")，见dialog_history.md。
struct DialogHistoryGroup {
	Time time;
	std::string sourceKind; // citizen/vehicle/door/elevator_cabin/elevator_front/asset
	std::string sourceName;
	std::string option;
	std::vector<DialogHistoryLine> lines;
};

// 背景对话的一条。
struct DialogHistoryEntry {
	Time time;
	std::string speaker;
	std::string content;
};

// 一局里的对话历史(Story持有，跟随存档)：前景按组、背景按条，各带一个子串搜索索引，见dialog_history.md。
class DialogHistory {
public:
	void Clear();

	void AddBackground(const Time& time, const std::string& speaker, const std::string& content);

	// 新建一个前景组，返回组下标。
	int BeginGroup(const Time& time, const std::string& sourceKind, const std::string& sourceName, const std::string& option);
	// 往组里加一行台词/一组选项，返回行下标；group无效返回-1。
	int AddLine(int group, const std::string& speaker, const std::string& content);
	int AddOptions(int group, const std::vector<std::string>& options);
	// 标出选中的选项(index是AddOptions时的下标)。
	void ChooseOption(int group, int line, int index);

	const std::vector<DialogHistoryGroup>& GetGroups() const;
	const std::vector<DialogHistoryEntry>& GetBackground() const;

	// 子串搜索(不分大小写/全半角，首尾空白忽略，空查询=全部)，out按时间先后(下标升序)。
	// 前景搜来源对象名、option_dialog的选项、组内每行的说话人/内容/选项；背景搜说话人和内容。
	void SearchGroups(const std::string& query, std::vector<int>& out);
	void SearchBackground(const std::string& query, std::vector<int>& out);

	// 存档(ScriptSaveCodec在world.scripts末尾调用)：只存数据，读档后重建索引。
	void Save(ByteWriter& w) const;
	bool Load(ByteReader& r);

private:
	// 倒排索引：每条记录一份规范化后的码点文本(字段之间插分隔符，匹配不跨字段)，
	// 相邻两码点(二元组)和单个码点各一张"记录号升序表"。
	class TextIndex {
	public:
		void Clear();
		// 给记录doc追加一个字段：doc等于记录数时新建记录，否则追加到已有记录。
		void Append(uint32_t doc, const std::string& field);
		void Search(const std::string& query, std::vector<int>& out);

	private:
		std::vector<std::u32string> texts;
		std::unordered_map<uint64_t, std::vector<uint32_t>> bigrams;
		std::unordered_map<uint32_t, std::vector<uint32_t>> unigrams;
		uint64_t version = 0;
		// 上一次查询：新查询包含它且数据没变时，只在上次结果里复核。
		std::u32string lastQuery;
		std::vector<uint32_t> lastResult;
		uint64_t lastVersion = UINT64_MAX;
	};

	std::vector<DialogHistoryGroup> groups;
	std::vector<DialogHistoryEntry> background;
	TextIndex groupIndex;
	TextIndex backgroundIndex;
};
