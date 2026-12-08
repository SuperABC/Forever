#include "component_burger_factory.h"

using namespace std;

int BurgerFactoryComponent::count = 0;

BurgerFactoryComponent::BurgerFactoryComponent() : id(count++) {
}

const char* BurgerFactoryComponent::GetName() {
	name = "BurgerFactoryComponent" + to_string(id);
	return name.data();
}
