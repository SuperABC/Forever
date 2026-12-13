#include "dialog.h"


using namespace std;

Option::Option(std::string condition, std::string option,
	vector<Dialog*> dialogs, vector<const Change*> changes, bool record) :
	condition(move(condition)), option(move(option)), dialogs(move(dialogs)), changes(move(changes)), record(record) {

}

Option::~Option() {

}

const std::string& Option::GetCondition() const {
	return condition;
}

const std::string& Option::GetOption() const {
	return option;
}

vector<Dialog*> Option::GetDialogs() const {
	return dialogs;
}

vector<const Change*> Option::GetChanges() const {
	return changes;
}

bool Option::GetRecord() const {
	return record;
}

Section::Section(std::string speaker, std::string content, std::string label, std::string voice, float background, bool interrupt, bool record) :
	branch(false),
	speakerExpr(move(speaker)), contentExpr(move(content)), labelExpr(move(label)), voiceExpr(move(voice)),
	speaking(),
	background(background),
	interrupt(interrupt),
	record(record),
	ownerScript(nullptr) {

}

Section::Section(vector<Option> options) :
	branch(true),
	speakerExpr(), contentExpr(), labelExpr(), voiceExpr(),
	speaking(),
	options(move(options)),
	ownerScript(nullptr) {

}

Section::~Section() {

}

bool Section::IsBranch() const {
	return branch;
}

void Section::EvaluateText(const ScriptContext& context) {
	speaking = {
		ToString(EvaluateExpression(speakerExpr, context)),
		ToString(EvaluateExpression(contentExpr, context)),
		ToString(EvaluateExpression(labelExpr, context)),
		ToString(EvaluateExpression(voiceExpr, context))
	};
}

tuple<string, string, string, string> Section::GetSpeaking() const {
	return speaking;
}

vector<Option> Section::GetOptions() const {
	return options;
}

float Section::GetBackground() const {
	return background;
}

bool Section::GetInterrupt() const {
	return interrupt;
}

bool Section::GetRecord() const {
	return record;
}

void Section::SetOwnerScript(Script* script) {
	ownerScript = script;
}

Script* Section::GetOwnerScript() const {
	return ownerScript;
}

Dialog::Dialog() :
	condition() {

}

Dialog::~Dialog() {
	// 分支选项里嵌套的dialogs/changes本体由持有它们的这个Dialog释放(Option是值类型、会被拷贝，不能由Option释放)
	for (const Section& section : list) {
		if (!section.IsBranch()) continue;
		for (const Option& option : section.GetOptions()) {
			for (Dialog* nested : option.GetDialogs()) delete nested;
			for (const Change* nested : option.GetChanges()) delete nested;
		}
	}
}

void Dialog::AddDialog(std::string speaker, std::string content, std::string label, std::string voice, float background, bool interrupt, bool record) {
	list.emplace_back(move(speaker), move(content), move(label), move(voice), background, interrupt, record);
}

void Dialog::AddDialog(vector<Option> options) {
	list.emplace_back(move(options));
}

vector<Section> Dialog::GetDialogs() const {
	return list;
}

void Dialog::SetCondition(std::string condition) {
	this->condition = move(condition);
}

const std::string& Dialog::GetCondition() const {
	return condition;
}

void Dialog::SetRecord(bool record) {
	this->record = record;
}

bool Dialog::GetRecord() const {
	return record;
}
