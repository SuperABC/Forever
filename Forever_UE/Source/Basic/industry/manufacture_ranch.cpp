#include "manufacture_ranch.h"

using namespace std;

int RanchManufacture::count = 0;

RanchManufacture::RanchManufacture() : id(count++) {
}

const char* RanchManufacture::GetName() {
	name = "RanchManufacture" + to_string(id);
	return name.data();
}

void RanchManufacture::SetTargets() {
	targets["product_beef"] = 40; // 每天40批(每批10份)=400份牛肉，无原料(2026-12-11从20翻倍：城里从进口变成出口)
	outputFluctuation = 3.f; // 每天产能按指数随机波动，最多约3倍
}
