#include "storage_clothing_cheap.h"

using namespace std;

int CheapClothingStorage::count = 0;

CheapClothingStorage::CheapClothingStorage() : id(count++) {
}

const char* CheapClothingStorage::GetName() {
	name = "CheapClothingStorage" + to_string(id);
	return name.data();
}

void CheapClothingStorage::SetProperty() {
	categories = { "clothes_cheap" };
	capacity = 100.f; // 每间店的库存上限，每天只补卖掉的部分
	canTake = false; // 货只能被市民买走，物流不能搬出去
	canPut = true;
	productDemand = { { "product_clothes_cheap", 1.f } }; // 只补自己这一种衣服：按服务类型clothing补会进口最便宜的那种(2026-12-12)
}
