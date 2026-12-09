#include "storage_stall.h"

using namespace std;

int StallStorage::count = 0;

StallStorage::StallStorage() : id(count++) {
}

const char* StallStorage::GetName() {
	name = "StallStorage" + to_string(id);
	return name.data();
}

void StallStorage::SetProperty() {
	categories = { "food" };
	capacity = 5.f; // 单个摊位的容量，比餐厅(10)还小
	canTake = false; // 摊位的货只能被市民买走，物流不能搬出去(摊位之间不会互搬)
	canPut = true;
	serviceTypeDemand = { { "food", 1.f } };
}
