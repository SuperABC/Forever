#include "suites.h"

#include "test_framework.h"

#include "common/archive.h"
#include "story/dialog.h"
#include "story/dialog_history.h"
#include "story/event.h"
#include "story/script.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>

using namespace std;
namespace fs = std::filesystem;

// dialog：对话的record/label/voice解析、对话历史(Core/story/dialog_history)的搜索正确性(和暴力子串查找逐条比对)、
// 存档往返、大量记录下的搜索耗时。不依赖世界和mod，在本进程里跑。
namespace {
	// 测试自己的确定性伪随机(xorshift)，不用C++随机库(random套件的lint只放行指定文件)。
	struct Rng {
		uint64_t state;
		explicit Rng(uint64_t seed) : state(seed ? seed : 0x9E3779B97F4A7C15ull) {}
		uint32_t Next() {
			state ^= state << 13; state ^= state >> 7; state ^= state << 17;
			return static_cast<uint32_t>(state >> 16);
		}
		int Range(int lo, int hi) { return lo + static_cast<int>(Next() % static_cast<uint32_t>(hi - lo + 1)); }
	};

	string Utf8(const u32string& text) {
		string out;
		for (char32_t c : text) {
			if (c < 0x80) out.push_back(static_cast<char>(c));
			else if (c < 0x800) { out.push_back(static_cast<char>(0xC0 | (c >> 6))); out.push_back(static_cast<char>(0x80 | (c & 0x3F))); }
			else if (c < 0x10000) {
				out.push_back(static_cast<char>(0xE0 | (c >> 12))); out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
			}
			else {
				out.push_back(static_cast<char>(0xF0 | (c >> 18))); out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
			}
		}
		return out;
	}

	// 和dialog_history.cpp的规范化一致(独立实现，用来比对)：全角ASCII转半角、全角空格转空格、ASCII小写。
	u32string Fold(const u32string& text) {
		u32string out;
		for (char32_t c : text) {
			if (c >= 0xFF01 && c <= 0xFF5E) c -= 0xFEE0;
			else if (c == 0x3000) c = U' ';
			if (c >= U'A' && c <= U'Z') c += U'a' - U'A';
			out.push_back(c);
		}
		return out;
	}

	u32string Trim(const u32string& text) {
		size_t b = 0, e = text.size();
		auto blank = [](char32_t c) { return c == U' ' || c == U'\t' || c == U'\r' || c == U'\n'; };
		while (b < e && blank(text[b])) b++;
		while (e > b && blank(text[e - 1])) e--;
		return text.substr(b, e - b);
	}

	// 暴力比对用的一条记录：各字段(规范化后)分开存，匹配不跨字段。
	using Doc = vector<u32string>;

	vector<int> BruteSearch(const vector<Doc>& docs, const u32string& rawQuery) {
		const u32string q = Trim(Fold(rawQuery));
		vector<int> out;
		for (size_t i = 0; i < docs.size(); i++) {
			if (q.empty()) { out.push_back(static_cast<int>(i)); continue; }
			for (const u32string& field : docs[i]) {
				if (field.find(q) != u32string::npos) { out.push_back(static_cast<int>(i)); break; }
			}
		}
		return out;
	}

	// 小字母表，制造大量重复/交叉命中：大小写、全角、中文、空格。
	const char32_t kAlphabet[] = { U'a', U'b', U'A', 0xFF22 /*Ｂ*/, U'中', U'文', U'对', U'话', U' ', 0x3000 };

	u32string RandomText(Rng& rng, int minLen, int maxLen) {
		u32string text;
		const int len = rng.Range(minLen, maxLen);
		for (int i = 0; i < len; i++) text.push_back(kAlphabet[rng.Next() % (sizeof(kAlphabet) / sizeof(kAlphabet[0]))]);
		return text;
	}

	void CheckParsing() {
		TestRun& run = TestRun::Get();
		const fs::path path = fs::temp_directory_path() / "forever_coretest_dialog_record.script";
		{
			ofstream file(path, ios::binary);
			file << R"({
	"milestones": [
		{
			"milestone": "dialog_record_test",
			"triggers": [ { "type": "game_start" } ],
			"visible": false, "drop": "true", "description": "", "goal": "", "changes": [],
			"dialogs": [
				{ "list": [
					{ "speaker": "\"A\"", "content": "\"kept\"" },
					{ "speaker": "\"A\"", "content": "\"hidden\"", "record": false },
					[
						{ "option": "\"o1\"", "dialogs": [], "changes": [] },
						{ "option": "\"o2\"", "record": false, "dialogs": [ { "list": [ { "speaker": "\"B\"", "content": "\"nested\"" } ] } ], "changes": [] }
					]
				] },
				{ "record": false, "list": [ { "speaker": "\"B\"", "content": "\"all hidden\"" } ] }
			],
			"subsequences": []
		}
	]
})";
		}

		vector<const Dialog*> dialogs;
		{
			Script script(nullptr, "");
			script.ReadMilestones(path.string());
			GameStartEvent event;
			ScriptContext context;
			context.self = &script;
			// ListensTo：激活的里程碑里有这种事件的触发器才算监听(广播给大量脚本时靠它跳过不相干的)。
			run.Check(script.ListensTo(event.GetType()) && !script.ListensTo("time_up"), "ListensTo: true only for event types an active milestone triggers on");
			for (const ScriptAction& action : script.MatchEvent(&event, context, nullptr)) {
				if (const Dialog* const* dialog = get_if<const Dialog*>(&action)) dialogs.push_back(*dialog);
			}
			run.Check(!script.ListensTo(event.GetType()), "ListensTo: false once the listening milestone has been dropped");
			run.Check(dialogs.size() == 2, "dialog parsing: the milestone yields its two dialogs", to_string(dialogs.size()));
			if (dialogs.size() == 2) {
				run.Check(dialogs[0]->GetRecord() && !dialogs[1]->GetRecord(), "dialog record: defaults to true, \"record\": false is read");
				const Milestone* m0 = Script::FindDialogMilestone(dialogs[0]);
				run.Check(m0 && m0 == Script::FindDialogMilestone(dialogs[1]) && m0->GetName() == "dialog_record_test",
					"FindDialogMilestone maps both top-level dialogs to their milestone");
				vector<Section> sections = dialogs[0]->GetDialogs();
				if (sections.size() == 3) {
					run.Check(sections[0].GetRecord() && !sections[1].GetRecord(), "section record: defaults to true, \"record\": false is read");
					vector<Option> options = sections[2].GetOptions();
					run.Check(options.size() == 2 && options[0].GetRecord() && !options[1].GetRecord(), "option record: defaults to true, \"record\": false is read");
					if (options.size() == 2 && !options[1].GetDialogs().empty()) {
						run.Check(Script::FindDialogMilestone(options[1].GetDialogs()[0]) == nullptr, "nested option dialogs are not top-level milestone dialogs");
					}
					sections[0].EvaluateText(context);
					auto [speaker, content, label, voice] = sections[0].GetSpeaking();
					run.Check(speaker == "A" && content == "kept" && label.empty() && voice.empty(), "a line without label/voice evaluates both to empty",
						speaker + "|" + content + "|" + label + "|" + voice);
				}
				else {
					run.Check(false, "dialog parsing: the first dialog has three sections", to_string(sections.size()));
				}
			}
		}
		Script::ClearCache();
		error_code ec;
		fs::remove(path, ec);
	}

	// 随机建一份历史(同时记一份暴力比对用的规范化字段)，组可以在建了后面的组之后再补行/选选项。
	void BuildRandomHistory(Rng& rng, DialogHistory& history, vector<Doc>& groupDocs, vector<Doc>& backgroundDocs, int groups, int entries) {
		Time time(2026, 1, 1, 8, 0, 0);
		for (int i = 0; i < entries; i++) {
			const u32string speaker = RandomText(rng, 0, 3), content = RandomText(rng, 0, 12);
			history.AddBackground(time, Utf8(speaker), Utf8(content));
			backgroundDocs.push_back({ Fold(speaker), Fold(content) });
		}
		auto addLine = [&](int group) {
			if (rng.Range(0, 3) == 0) {
				vector<string> options;
				const int count = rng.Range(1, 3);
				for (int k = 0; k < count; k++) {
					const u32string option = RandomText(rng, 1, 5);
					options.push_back(Utf8(option));
					groupDocs[group].push_back(Fold(option));
				}
				const int line = history.AddOptions(group, options);
				if (rng.Range(0, 1) == 0) history.ChooseOption(group, line, rng.Range(0, count - 1));
			}
			else {
				const u32string speaker = RandomText(rng, 0, 3), content = RandomText(rng, 0, 10);
				history.AddLine(group, Utf8(speaker), Utf8(content));
				groupDocs[group].push_back(Fold(speaker));
				groupDocs[group].push_back(Fold(content));
			}
		};
		for (int g = 0; g < groups; g++) {
			const bool source = rng.Range(0, 2) == 0;
			const u32string name = source ? RandomText(rng, 1, 4) : u32string(), option = source ? RandomText(rng, 1, 4) : u32string();
			const int group = history.BeginGroup(time, source ? "citizen" : "", Utf8(name), Utf8(option));
			groupDocs.push_back({ Fold(name), Fold(option) });
			const int lines = rng.Range(0, 4);
			for (int k = 0; k < lines; k++) addLine(group);
			// 给前面某个旧组补内容(选了选项后的分支对话会这样)。
			if (g > 0 && rng.Range(0, 4) == 0) addLine(rng.Range(0, g - 1));
		}
	}

	void CheckSearch(const TestOptions& options) {
		TestRun& run = TestRun::Get();
		Rng rng(options.EffectiveSeeds()[0] * 2654435761ull + 17);
		DialogHistory history;
		vector<Doc> groupDocs, backgroundDocs;
		BuildRandomHistory(rng, history, groupDocs, backgroundDocs, 600, 2500);

		int mismatches = 0, queries = 0;
		string firstBad;
		vector<int> got;
		auto check = [&](bool groups, const u32string& query) {
			queries++;
			if (groups) history.SearchGroups(Utf8(query), got);
			else history.SearchBackground(Utf8(query), got);
			const vector<int> expected = BruteSearch(groups ? groupDocs : backgroundDocs, query);
			if (got != expected) {
				mismatches++;
				if (firstBad.empty()) firstBad = string(groups ? "groups" : "background") + " query '" + Utf8(query) + "': got " +
					to_string(got.size()) + ", expected " + to_string(expected.size());
			}
		};
		for (int i = 0; i < 400; i++) {
			// 随机查询(含空串、纯空白、首尾空白、大小写和全半角混写)。
			const u32string query = RandomText(rng, 0, 4);
			check(true, query);
			check(false, query);
		}
		// 逐字输入：同一个查询的各个前缀依次查(走增量复核)，中间退格一次。
		for (int i = 0; i < 100; i++) {
			const u32string full = RandomText(rng, 2, 6);
			for (size_t len = 1; len <= full.size(); len++) {
				check(true, full.substr(0, len));
				check(false, full.substr(0, len));
				if (len == full.size() / 2) { check(true, full.substr(0, len - 1)); check(false, full.substr(0, len - 1)); }
			}
		}
		// 增量查询的缓存在数据变了以后必须作废：查一次、加记录、再查同一个更长的查询。
		{
			history.SearchBackground(Utf8(U"中"), got);
			const u32string added = U"中文对话";
			history.AddBackground(Time(2026, 1, 2, 9, 0, 0), "", Utf8(added));
			backgroundDocs.push_back({ Fold(u32string()), Fold(added) });
			check(false, U"中文");
		}
		run.Metric("dialog history search queries checked", queries);
		run.Check(mismatches == 0, "dialog history search matches brute-force substring search (time order, no cross-field hits)",
			to_string(mismatches) + " mismatched, first: " + firstBad);

		// 存档往返：Save -> Load -> Save逐字节一致，读回来的搜索结果一致。
		ByteWriter w1;
		history.Save(w1);
		const vector<uint8_t> bytes = w1.Take();
		DialogHistory restored;
		ByteReader reader(bytes);
		const bool loaded = restored.Load(reader);
		ByteWriter w2;
		restored.Save(w2);
		run.Check(loaded && reader.AtEnd() && w2.Take() == bytes, "dialog history Save->Load->Save is byte identical");
		vector<int> a, b;
		bool sameSearch = true;
		for (const u32string& q : { u32string(U"中"), u32string(U"ab"), u32string(U"对话"), u32string() }) {
			history.SearchGroups(Utf8(q), a); restored.SearchGroups(Utf8(q), b); sameSearch = sameSearch && a == b;
			history.SearchBackground(Utf8(q), a); restored.SearchBackground(Utf8(q), b); sameSearch = sameSearch && a == b;
		}
		run.Check(sameSearch, "a loaded dialog history searches the same as the original (index rebuilt)");
		bool sameChosen = restored.GetGroups().size() == history.GetGroups().size();
		for (size_t g = 0; sameChosen && g < history.GetGroups().size(); g++) {
			const auto& la = history.GetGroups()[g].lines;
			const auto& lb = restored.GetGroups()[g].lines;
			sameChosen = la.size() == lb.size();
			for (size_t l = 0; sameChosen && l < la.size(); l++) sameChosen = la[l].chosen == lb[l].chosen && la[l].options == lb[l].options;
		}
		run.Check(sameChosen, "chosen options survive the dialog history round trip");
	}

	void MeasureSearch(const TestOptions& options) {
		TestRun& run = TestRun::Get();
		Rng rng(options.EffectiveSeeds()[0] + 99);
		// 真实一点的文本：常用汉字段里取300个 + 字母数字，台词8~30字。
		vector<char32_t> chars;
		for (char32_t c = 0x4E00; c < 0x4E00 + 300; c++) chars.push_back(c);
		for (char32_t c = U'a'; c <= U'z'; c++) chars.push_back(c);
		for (char32_t c = U'0'; c <= U'9'; c++) chars.push_back(c);
		auto text = [&](int lo, int hi) {
			u32string t;
			const int len = rng.Range(lo, hi);
			for (int i = 0; i < len; i++) t.push_back(chars[rng.Next() % chars.size()]);
			return t;
		};
		const int entries = options.quick ? 50000 : 100000, groups = options.quick ? 10000 : 20000;
		DialogHistory history;
		vector<u32string> samples;
		const auto buildStart = chrono::steady_clock::now();
		Time time(2026, 1, 1, 8, 0, 0);
		for (int i = 0; i < entries; i++) {
			const u32string content = text(8, 30);
			if (i % 50 == 0) samples.push_back(content);
			history.AddBackground(time, Utf8(text(2, 3)), Utf8(content));
		}
		for (int g = 0; g < groups; g++) {
			const int group = history.BeginGroup(time, "citizen", Utf8(text(2, 3)), Utf8(text(2, 4)));
			for (int k = 0; k < 4; k++) history.AddLine(group, Utf8(text(2, 3)), Utf8(text(8, 30)));
		}
		const double buildMs = chrono::duration<double, milli>(chrono::steady_clock::now() - buildStart).count();
		run.Metric("dialog history build (" + to_string(entries) + " lines + " + to_string(groups) + " groups)", buildMs, "ms");

		vector<int> out;
		for (int len : { 1, 2, 3, 5 }) {
			vector<double> times;
			for (int i = 0; i < 200; i++) {
				const u32string& sample = samples[rng.Next() % samples.size()];
				const size_t start = rng.Next() % (sample.size() - len + 1);
				const string query = Utf8(sample.substr(start, len));
				const auto t0 = chrono::steady_clock::now();
				history.SearchBackground(query, out);
				history.SearchGroups(query, out);
				times.push_back(chrono::duration<double, milli>(chrono::steady_clock::now() - t0).count());
			}
			sort(times.begin(), times.end());
			double sum = 0;
			for (double t : times) sum += t;
			run.Metric("dialog history search " + to_string(len) + "-char query avg (both columns)", sum / times.size(), "ms");
			run.Metric("dialog history search " + to_string(len) + "-char query p99 (both columns)", times[times.size() * 99 / 100], "ms");
		}
	}
}

void RunDialogSuite(const TestOptions& options) {
	TestRun& run = TestRun::Get();
	run.Begin("dialog", options.EffectiveSeeds()[0], options.selfCommand + " --suite dialog");
	CheckParsing();
	CheckSearch(options);
	MeasureSearch(options);
}
