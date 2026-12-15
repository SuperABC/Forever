#include "manufacture_farm.h"

using namespace std;

int FarmManufacture::count = 0;

FarmManufacture::FarmManufacture() : id(count++) {
}

const char* FarmManufacture::GetName() {
	name = "FarmManufacture" + to_string(id);
	return name.data();
}

void FarmManufacture::SetTargets() {
	targets["product_wheat"] = 40; // 每天40批(每批10份)=400份小麦，无原料(2026-12-11从20翻倍：城里从进口变成出口)
	outputFluctuation = 3.f; // 每天产能按指数随机波动，最多约3倍
}
