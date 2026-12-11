#include "storage_shop.h"

using namespace std;

int ShopStorage::count = 0;

ShopStorage::ShopStorage() : id(count++) {
}

const char* ShopStorage::GetName() {
	name = "ShopStorage" + to_string(id);
	return name.data();
}

void ShopStorage::SetProperty() {
	categories = { "food" };
	capacity = 1000.f; // 单个超市仓库房间的容量(2026-12-11从30调到1000：一座城只有几间超市仓库，30份远不够最低档的日需求)
	canTake = false; // 商店仓库的货只能被市民买走，物流不能搬出去
	canPut = true;
	serviceTypeDemand = { { "food", 1.f } };
}
