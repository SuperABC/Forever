#include "room_balcony.h"

using namespace std;

int BalconyRoom::count = 0;

BalconyRoom::BalconyRoom() : id(count++) {
}

const char* BalconyRoom::GetName() {
	name = "BalconyRoom" + to_string(id);
	return name.data();
}

void BalconyRoom::SetProperty() {
	// 先留成空房间：不设任何功能属性、不配门、不摆家具。
}
