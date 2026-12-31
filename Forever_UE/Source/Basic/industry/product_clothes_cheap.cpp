#include "product_clothes_cheap.h"

using namespace std;

int CheapClothesProduct::count = 0;

CheapClothesProduct::CheapClothesProduct() : id(count++) {
}

const char* CheapClothesProduct::GetName() {
	name = "CheapClothesProduct" + to_string(id);
	return name.data();
}

void CheapClothesProduct::SetProperty() {
	categories = { "clothes_cheap", "textile", "solid" }; // 具体品名/大类/物态三级标签
	batchSize = 1.f; // 没有原料、没有工坊生产，城里只能进口
	retailPrice = 30000; // 零售300元>进口150元>出口100元
	importPrice = 15000;
	exportPrice = 10000;
	serviceType = "clothing";
	serviceQuality = 0.3f;
}
