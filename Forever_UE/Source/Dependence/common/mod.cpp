#include "mod.h"

#include "common/path.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <fstream>


using namespace std;

bool CheckModIdentity(const char* conceptName, const char* type, const char* name, TestPrintFn print) {
	auto say = [&](const string& text) { if (print) print(text.c_str()); };
	bool ok = true;
	if (!type || !*type) {
		say(string("[") + conceptName + "] GetType() is empty");
		return false;
	}
	if (!name || !*name) {
		say(string("[") + conceptName + "] mod '" + type + "' has an empty GetName()");
		ok = false;
	}
	if (ok) say(string(type) + " name=" + name);
	return ok;
}


using namespace std;

namespace {
	struct Token {
		string text; // 去掉引号后的内容
		bool quoted = false; // token以引号开头："--x"这样整个包起来的不算key
		size_t begin = 0, end = 0; // 在原串里的范围(Remove原样保留其余参数用)
	};

	// 按空白切分；"..."或'...'里的空白不切(引号本身去掉)，可以出现在token中间(--path="C:/a b/x")。
	vector<Token> Tokenize(const string& args) {
		vector<Token> tokens;
		size_t i = 0;
		while (i < args.size()) {
			while (i < args.size() && isspace(static_cast<unsigned char>(args[i]))) i++;
			if (i >= args.size()) break;
			Token token;
			token.begin = i;
			while (i < args.size() && !isspace(static_cast<unsigned char>(args[i]))) {
				if (args[i] == '"' || args[i] == '\'') {
					char quote = args[i++];
					if (i - 1 == token.begin) token.quoted = true; // 只有token以引号开头才算"被引号包着"：--path="a b"仍是option
					while (i < args.size() && args[i] != quote) token.text += args[i++];
					if (i < args.size()) i++; // 吃掉收尾的引号(没收尾就读到串尾)
				} else {
					token.text += args[i++];
				}
			}
			token.end = i;
			tokens.push_back(move(token));
		}
		return tokens;
	}

	// "--key"开头(至少一个字符的key)且没被引号包过的token才是option；单个"-"、"--"、"-5"都是普通值。
	bool IsOptionToken(const Token& token) {
		return !token.quoted && token.text.size() > 2 && token.text[0] == '-' && token.text[1] == '-';
	}

	string Lower(string text) {
		for (char& c : text) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
		return text;
	}
}

ModArgs::ModArgs(const string& args) {
	vector<Token> tokens = Tokenize(args);
	size_t i = 0;
	while (i < tokens.size() && !IsOptionToken(tokens[i])) positionals.push_back(tokens[i++].text);
	while (i < tokens.size()) {
		Option option;
		string body = tokens[i].text.substr(2);
		size_t equal = body.find('=');
		i++;
		if (equal != string::npos) {
			option.key = body.substr(0, equal);
			option.value = body.substr(equal + 1);
			option.hasValue = true;
		} else {
			option.key = body;
			// 值可以有多个token(没引号的路径里有空格)：一直吃到下一个--key，用单个空格拼起来。
			while (i < tokens.size() && !IsOptionToken(tokens[i])) {
				if (option.hasValue) option.value += ' ';
				option.value += tokens[i].text;
				option.hasValue = true;
				i++;
			}
		}
		if (!option.key.empty()) options.push_back(move(option));
	}
}

const ModArgs::Option* ModArgs::Find(const string& key) const {
	for (auto it = options.rbegin(); it != options.rend(); ++it) {
		if (it->key == key) return &*it;
	}
	return nullptr;
}

bool ModArgs::Has(const string& key) const {
	return Find(key) != nullptr;
}

string ModArgs::GetString(const string& key, const string& def) const {
	const Option* option = Find(key);
	return option ? option->value : def;
}

int ModArgs::GetInt(const string& key, int def) const {
	const Option* option = Find(key);
	if (!option || !option->hasValue) return def;
	const char* begin = option->value.c_str();
	char* end = nullptr;
	long value = strtol(begin, &end, 10);
	if (end == begin || *end != '\0') return def;
	return static_cast<int>(value);
}

int ModArgs::GetInt(const string& key, int def, int minValue, int maxValue) const {
	return max(minValue, min(maxValue, GetInt(key, def)));
}

double ModArgs::GetDouble(const string& key, double def) const {
	const Option* option = Find(key);
	if (!option || !option->hasValue) return def;
	const char* begin = option->value.c_str();
	char* end = nullptr;
	double value = strtod(begin, &end);
	if (end == begin || *end != '\0' || !isfinite(value)) return def;
	return value;
}

float ModArgs::GetFloat(const string& key, float def) const {
	return static_cast<float>(GetDouble(key, def));
}

float ModArgs::GetFloat(const string& key, float def, float minValue, float maxValue) const {
	return max(minValue, min(maxValue, GetFloat(key, def)));
}

bool ModArgs::GetBool(const string& key, bool def) const {
	const Option* option = Find(key);
	if (!option) return def;
	if (!option->hasValue) return true;
	string value = Lower(option->value);
	return !(value == "false" || value == "0" || value == "no" || value == "off");
}

vector<string> ModArgs::GetList(const string& key) const {
	vector<string> items;
	const Option* option = Find(key);
	if (!option || !option->hasValue) return items;
	const string& value = option->value;
	size_t begin = 0;
	while (begin <= value.size()) {
		size_t end = value.find(',', begin);
		if (end == string::npos) end = value.size();
		size_t first = value.find_first_not_of(" \t", begin);
		if (first != string::npos && first < end) {
			size_t last = value.find_last_not_of(" \t", end - 1);
			items.push_back(value.substr(first, last - first + 1));
		}
		begin = end + 1;
	}
	return items;
}

vector<string> ModArgs::Keys() const {
	vector<string> keys;
	for (const Option& option : options) {
		if (find(keys.begin(), keys.end(), option.key) == keys.end()) keys.push_back(option.key);
	}
	return keys;
}

string ModArgs::Remove(const string& args, const string& key, bool& found, string& value) {
	found = false;
	value.clear();
	vector<Token> tokens = Tokenize(args);
	string rest;
	size_t i = 0;
	auto append = [&rest, &args](const Token& token) {
		if (!rest.empty()) rest += ' ';
		rest += args.substr(token.begin, token.end - token.begin); // 原样(含引号)
	};
	while (i < tokens.size()) {
		const Token& token = tokens[i];
		bool match = false;
		if (IsOptionToken(token)) {
			string body = token.text.substr(2);
			size_t equal = body.find('=');
			string name = equal == string::npos ? body : body.substr(0, equal);
			if (name == key) {
				match = true;
				found = true;
				value.clear();
				i++;
				if (equal != string::npos) value = body.substr(equal + 1);
				else {
					bool first = true;
					while (i < tokens.size() && !IsOptionToken(tokens[i])) {
						if (!first) value += ' ';
						value += tokens[i].text;
						first = false;
						i++;
					}
				}
			}
		}
		if (!match) { append(token); i++; }
	}
	return found ? rest : args;
}


using namespace std;

namespace {
	const vector<ModConceptDescriptor> kModConceptDescriptors = {
		{ "Terrains",      "GetModTerrains",      "RegisterModTerrains",      "FinishModTerrains" },
		{ "Roadnets",      "GetModRoadnets",      "RegisterModRoadnets",      "FinishModRoadnets" },
		{ "Zones",         "GetModZones",         "RegisterModZones",         "FinishModZones" },
		{ "Greens",        "GetModGreens",        "RegisterModGreens",        "FinishModGreens" },
		{ "Buildings",     "GetModBuildings",     "RegisterModBuildings",     "FinishModBuildings" },
		{ "Components",    "GetModComponents",    "RegisterModComponents",    "FinishModComponents" },
		{ "Rooms",         "GetModRooms",         "RegisterModRooms",         "FinishModRooms" },
		{ "Names",         "GetModNames",         "RegisterModNames",         "FinishModNames" },
		{ "Schedulers",    "GetModSchedulers",    "RegisterModSchedulers",    "FinishModSchedulers" },
		{ "Jobs",          "GetModJobs",          "RegisterModJobs",          "FinishModJobs" },
		{ "Organizations", "GetModOrganizations", "RegisterModOrganizations", "FinishModOrganizations" },
		{ "Scripts",       "GetModScripts",       "RegisterModScripts",       "FinishModScripts" },
		{ "Products",      "GetModProducts",      "RegisterModProducts",      "FinishModProducts" },
		{ "Storages",      "GetModStorages",      "RegisterModStorages",      "FinishModStorages" },
		{ "Manufactures",  "GetModManufactures",  "RegisterModManufactures",  "FinishModManufactures" },
		{ "Vehicles",      "GetModVehicles",      "RegisterModVehicles",      "FinishModVehicles" },
		{ "Stations",      "GetModStations",      "RegisterModStations",      "FinishModStations" },
		{ "Routes",        "GetModRoutes",        "RegisterModRoutes",        "FinishModRoutes" },
		{ "Assets",        "GetModAssets",        "RegisterModAssets",        "FinishModAssets" },
		{ "Puzzles",       "GetModPuzzles",       "RegisterModPuzzles",       "FinishModPuzzles" },
		{ "Apps",          "GetModApps",          "RegisterModApps",          "FinishModApps" },
		{ "Weapons",       "GetModWeapons",       "RegisterModWeapons",       "FinishModWeapons" },
		{ "Parties",       "GetModParties",       "RegisterModParties",       "FinishModParties" },
		{ "Services",      "GetModServices",      "RegisterModServices",      "FinishModServices" },
	};
}

const vector<ModConceptDescriptor>& GetModConceptDescriptors() {
	return kModConceptDescriptors;
}

const ModConceptDescriptor* FindModConceptDescriptor(const string& conceptKey) {
	for (const ModConceptDescriptor& descriptor : kModConceptDescriptors) {
		if (conceptKey == descriptor.conceptKey) return &descriptor;
	}
	return nullptr;
}

string ModConceptJsonKey(const string& conceptKey) {
	string singular;
	if (conceptKey.size() > 3 && conceptKey.compare(conceptKey.size() - 3, 3, "ies") == 0) {
		singular = conceptKey.substr(0, conceptKey.size() - 3) + "y";
	}
	else {
		singular = conceptKey.empty() ? conceptKey : conceptKey.substr(0, conceptKey.size() - 1);
	}
	for (char& c : singular) {
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	}
	return singular + "_mods";
}

namespace {
	// 只读文件的PE解析，给ProbeModDll用。全程只是读字节：不LoadLibrary，dll里的代码(DllMain、全局构造)一行都不执行。
	// 只认64位(x64的PE32+)：32位dll本来也加载不进64位进程。字段偏移见微软的PE格式文档。
	class PeReader {
	public:
		explicit PeReader(const string& path) : file(Utf8ToPath(path), ios::binary) {}

		bool Open() {
			if (!file) return false;
			uint16_t mz = 0, machine = 0, sectionCount = 0, optionalSize = 0, magic = 0;
			uint32_t peOffset = 0, signature = 0, directoryCount = 0;
			if (!ReadFile(0, &mz, 2) || mz != 0x5A4D) return false; // "MZ"
			if (!ReadFile(0x3C, &peOffset, 4) || !ReadFile(peOffset, &signature, 4) || signature != 0x00004550) return false; // "PE\0\0"
			if (!ReadFile(peOffset + 4, &machine, 2) || !ReadFile(peOffset + 6, &sectionCount, 2) ||
				!ReadFile(peOffset + 20, &optionalSize, 2)) return false;
			const uint64_t optional = static_cast<uint64_t>(peOffset) + 24;
			if (!ReadFile(optional, &magic, 2) || machine != 0x8664 || magic != 0x20B) return false;
			if (!ReadFile(optional + 108, &directoryCount, 4)) return false;
			directoryCount = min<uint32_t>(directoryCount, 16);
			for (uint32_t i = 0; i < directoryCount; i++) {
				uint32_t entry[2] = { 0, 0 }; // RVA, Size
				if (!ReadFile(optional + 112 + i * 8ull, entry, 8)) return false;
				directories.push_back({ entry[0], entry[1] });
			}
			if (sectionCount > 96) return false; // PE规定的上限
			for (uint16_t i = 0; i < sectionCount; i++) {
				uint32_t header[10] = {}; // Name(8字节), VirtualSize, VirtualAddress, SizeOfRawData, PointerToRawData, ...
				if (!ReadFile(optional + optionalSize + i * 40ull, header, 40)) return false;
				sections.push_back({ header[3], header[4], header[5] });
			}
			return true;
		}

		// 数据目录(0=导出表，1=导入表)的RVA，没有返回0。
		uint32_t Directory(size_t index) const {
			return index < directories.size() && directories[index].second > 0 ? directories[index].first : 0;
		}

		// 按RVA读：先换算成文件偏移(落在哪个节的原始数据里)。
		bool Read(uint32_t rva, void* out, size_t size) {
			for (const Section& section : sections) {
				if (rva < section.virtualAddress) continue;
				const uint64_t delta = static_cast<uint64_t>(rva) - section.virtualAddress;
				if (delta + size > section.rawSize) continue;
				return ReadFile(section.rawOffset + delta, out, size);
			}
			return false;
		}

		// 读一个以0结尾的字符串(符号名/dll名)，最长255字节，更长的截断。
		bool ReadString(uint32_t rva, string& out) {
			out.clear();
			for (const Section& section : sections) {
				if (rva < section.virtualAddress) continue;
				const uint64_t delta = static_cast<uint64_t>(rva) - section.virtualAddress;
				if (delta >= section.rawSize) continue;
				char buffer[256] = {};
				const size_t size = static_cast<size_t>(min<uint64_t>(sizeof(buffer) - 1, section.rawSize - delta));
				if (!ReadFile(section.rawOffset + delta, buffer, size)) return false;
				out.assign(buffer, strnlen(buffer, size));
				return true;
			}
			return false;
		}

	private:
		struct Section { uint32_t virtualAddress, rawSize, rawOffset; };

		bool ReadFile(uint64_t offset, void* out, size_t size) {
			file.clear();
			file.seekg(static_cast<streamoff>(offset), ios::beg);
			file.read(static_cast<char*>(out), static_cast<streamsize>(size));
			return file.gcount() == static_cast<streamsize>(size);
		}

		ifstream file;
		vector<pair<uint32_t, uint32_t>> directories;
		vector<Section> sections;
	};

	// 调试版CRT的dll：名字是Release版后面加个d(msvcp140d.dll/vcruntime140d.dll/vcruntime140_1d.dll/ucrtbased.dll)。
	bool IsDebugRuntime(string name) {
		for (char& c : name) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
		if (name.size() < 6 || name.compare(name.size() - 5, 5, "d.dll") != 0) return false;
		for (const char* prefix : { "msvcp", "vcruntime", "ucrtbase", "concrt" }) {
			if (name.compare(0, strlen(prefix), prefix) == 0) return true;
		}
		return false;
	}
}

ModDllProbe ProbeModDll(const string& path) {
	ModDllProbe probe;
	PeReader pe(path);
	if (!pe.Open()) return probe;
	probe.readable = true;

	// ---- 导出表：有没有任何一个GetMod<Concepts> ----
	// 导出名字表按名字升序排(链接器保证，加载器靠它二分查找)，我们的符号都以"GetMod"开头：二分找到第一个>= "GetMod"的名字，
	// 再往后看以它开头的那几个。这样导出几万个符号的无关大dll也只读十几次文件。
	if (const uint32_t exportRva = pe.Directory(0)) {
		uint32_t directory[10] = {}; // ..., NumberOfNames在+24, AddressOfNames在+32
		if (pe.Read(exportRva, directory, 40)) {
			const uint32_t nameCount = directory[6], namesRva = directory[8];
			auto nameAt = [&](uint32_t index, string& out) {
				uint32_t nameRva = 0;
				return pe.Read(namesRva + index * 4, &nameRva, 4) && pe.ReadString(nameRva, out);
			};
			const string prefix = "GetMod";
			uint32_t low = 0, high = nameCount;
			string name;
			bool ok = true;
			while (ok && low < high) {
				const uint32_t middle = low + (high - low) / 2;
				ok = nameAt(middle, name);
				if (ok && name < prefix) low = middle + 1;
				else high = middle;
			}
			for (uint32_t index = low; ok && index < nameCount && !probe.isMod; index++) {
				if (!nameAt(index, name) || name.compare(0, prefix.size(), prefix) != 0) break;
				for (const ModConceptDescriptor& descriptor : kModConceptDescriptors) {
					if (name == descriptor.getModSymbol) { probe.isMod = true; break; }
				}
			}
		}
	}

	// ---- 导入表：有没有调试版CRT ----
	if (const uint32_t importRva = pe.Directory(1)) {
		for (uint32_t i = 0; i < 4096; i++) {
			uint32_t descriptor[5] = {}; // 每条20字节，Name(dll名的RVA)在+12；全0结束
			if (!pe.Read(importRva + i * 20, descriptor, 20) || descriptor[3] == 0) break;
			string name;
			if (pe.ReadString(descriptor[3], name) && IsDebugRuntime(name)) { probe.isDebug = true; break; }
		}
	}
	return probe;
}
