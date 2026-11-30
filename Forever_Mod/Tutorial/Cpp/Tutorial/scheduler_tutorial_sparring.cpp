#include "scheduler_tutorial_sparring.h"

using namespace std;

int TutorialSparringScheduler::count = 0;

TutorialSparringScheduler::TutorialSparringScheduler() : id(count++) {
}

const char* TutorialSparringScheduler::GetName() {
	name = "TutorialSparringScheduler" + to_string(id);
	return name.data();
}

void TutorialSparringScheduler::SetProperty() {
	// 只有陪练自己的反应(打倒后在停车场复活)，见Forever_Mod/Tutorial/Resource/tut_sparring.script。
	milestoneNames = { "tut_sparring" };
}
