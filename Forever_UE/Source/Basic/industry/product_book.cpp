#include "product_book.h"

using namespace std;

int BookProduct::count = 0;

BookProduct::BookProduct() : id(count++) {
}

const char* BookProduct::GetName() {
	name = "BookProduct" + to_string(id);
	return name.data();
}

void BookProduct::SetProperty() {
	categories = { "book", "paper", "solid" }; // 具体品名/大类/物态三级标签
	batchSize = 1.f; // 没有原料、没有工坊生产，城里只能进口
	retailPrice = 8000; // 零售80元>进口40元>出口20元
	importPrice = 4000;
	exportPrice = 2000;
	serviceType = "book";
	serviceQuality = 0.3f;
}
