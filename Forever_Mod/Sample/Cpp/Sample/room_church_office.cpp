#include "room_church_office.h"

using namespace std;

int ChurchOfficeRoom::count = 0;

ChurchOfficeRoom::ChurchOfficeRoom() : id(count++) {
}

const char* ChurchOfficeRoom::GetName() {
	name = "ChurchOfficeRoom" + to_string(id);
	return name.data();
}
