#include "scheduler_tutorial_guide.h"

using namespace std;

int TutorialGuideScheduler::count = 0;

TutorialGuideScheduler::TutorialGuideScheduler() : id(count++) {
}

const char* TutorialGuideScheduler::GetName() {
	name = "TutorialGuideScheduler" + to_string(id);
	return name.data();
}

void TutorialGuideScheduler::SetProperty() {
	// 只有向导自己的反应(被玩家打伤/打死时指责，死后复活)，见Forever_Mod/Tutorial/Resource/tut_guide.script。
	milestoneNames = { "tut_guide" };
}
