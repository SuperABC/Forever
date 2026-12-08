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
	rent = 2000;
}
