#include "scheduler_sample.h"

using namespace std;

int SampleScheduler::count = 0;

SampleScheduler::SampleScheduler() : id(count++) {
}

const char* SampleScheduler::GetName() {
	name = "SampleScheduler" + to_string(id);
	return name.data();
}

void SampleScheduler::SetProperty() {
	// 只要所有市民共用的基础反应(受伤逃跑、开局分车等)，不加测试用的对话选项和复活，见Forever_UE/Resource/Story/citizen_common.script。
	milestoneNames = { "citizen_common" };
}

void SampleScheduler::SetCitizen(bool female, const Time& born) {
	(void)born;
	// 自制的人物模型在本mod自己的插件里(/Sample/Human)，带自己的骨架资产；骨骼名和层级同主程序的人物骨架，主程序核对一致后直接当角色用。
	avatar = female ? "/Sample/Human/Mesh/SKM_Human_Female.SKM_Human_Female" : "/Sample/Human/Mesh/SKM_Human_Male.SKM_Human_Male";
}
