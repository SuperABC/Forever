#include "room_burger_factory.h"

using namespace std;

int BurgerFactoryRoom::count = 0;

BurgerFactoryRoom::BurgerFactoryRoom() : id(count++) {
}

const char* BurgerFactoryRoom::GetName() {
	name = "BurgerFactoryRoom" + to_string(id);
	return name.data();
}

void BurgerFactoryRoom::SetProperty() {
	isManufacture = true;
	manufactureTypes = { "manufacture_burger" };
	isWorkspace = true;
	workspaceCapacity = 10;
	rent = 5000; // 每日房租50元(工厂，2026-12-11从20元改)
}
