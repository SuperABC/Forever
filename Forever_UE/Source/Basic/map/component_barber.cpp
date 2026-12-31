#include "component_barber.h"

using namespace std;

int BarberComponent::count = 0;

BarberComponent::BarberComponent() : id(count++) {
}

const char* BarberComponent::GetName() {
	name = "BarberComponent" + to_string(id);
	return name.data();
}
