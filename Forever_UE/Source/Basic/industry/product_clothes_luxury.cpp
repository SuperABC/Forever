#include "product_clothes_luxury.h"

using namespace std;

int LuxuryClothesProduct::count = 0;

LuxuryClothesProduct::LuxuryClothesProduct() : id(count++) {
}

const char* LuxuryClothesProduct::GetName() {
	name = "LuxuryClothesProduct" + to_string(id);
	return name.data();
}

void LuxuryClothesProduct::SetProperty() {
	categories = { "clothes_luxury", "textile", "solid" }; // 具体品名/大类/物态三级标签
	batchSize = 1.f; // 没有原料、没有工坊生产，城里只能进口
	retailPrice = 150000; // 零售1500元>进口750元>出口500元(廉价服装的5倍)
	importPrice = 75000;
	exportPrice = 50000;
	serviceType = "clothing";
	serviceQuality = 0.6f; // 廉价服装0.3
}
