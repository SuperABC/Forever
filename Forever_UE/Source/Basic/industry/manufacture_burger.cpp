#include "manufacture_burger.h"

using namespace std;

int BurgerManufacture::count = 0;

BurgerManufacture::BurgerManufacture() : id(count++) {
}

const char* BurgerManufacture::GetName() {
	name = "BurgerManufacture" + to_string(id);
	return name.data();
}

void BurgerManufacture::SetTargets() {
	targets["product_burger"] = 100; // 每天100批(每批5份)=500份汉堡，每批需要3小麦+2牛肉(配方见BurgerProduct)(2026-12-11从100翻倍到200，2026-12-12减半回100：汉堡厂和超市利润太高)
	outputFluctuation = 3.f; // 每天产能按指数随机波动，最多约3倍
}
