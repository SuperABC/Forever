#include "storage_bookstore.h"

using namespace std;

int BookstoreStorage::count = 0;

BookstoreStorage::BookstoreStorage() : id(count++) {
}

const char* BookstoreStorage::GetName() {
	name = "BookstoreStorage" + to_string(id);
	return name.data();
}

void BookstoreStorage::SetProperty() {
	categories = { "book" };
	capacity = 200.f; // 每间店的库存上限，每天只补卖掉的部分
	canTake = false; // 货只能被市民买走，物流不能搬出去
	canPut = true;
	serviceTypeDemand = { { "book", 1.f } };
}
