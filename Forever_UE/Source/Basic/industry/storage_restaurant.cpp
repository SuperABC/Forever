#include "storage_restaurant.h"

using namespace std;

int RestaurantStorage::count = 0;

RestaurantStorage::RestaurantStorage() : id(count++) {
}

const char* RestaurantStorage::GetName() {
	name = "RestaurantStorage" + to_string(id);
	return name.data();
}

void RestaurantStorage::SetProperty() {
	categories = { "food" };
	capacity = 100.f; // 单个餐厅房间的容量(2026-12-15从10调到100：10份每天都卖光，卖多少由库存决定，需求的变化传不到上游)
	canTake = false; // 餐厅仓库的货只能被市民买走，物流不能搬出去(餐厅之间不会互搬)
	canPut = true;
	serviceTypeDemand = { { "food", 1.f } };
}
