// 产业类请求，见request_implement.md。
#include "common/request_implement.h"

#include "industry/industry.h"
#include "industry/product.h"


using namespace std;

namespace {
	// GET product info {type} -> {retail_price, import_price, export_price, service_type, service_quality}
	RequestStatus GetProductInfo(const RequestContext& context, const JsonValue& params, JsonValue& response) {
		REQUIRE_DOMAIN(context.industry, "industry", response);
		const string type = params["type"].AsString();
		Product* product = context.industry->FindProduct(type);
		if (!product) return Fail(response, RequestStatus::NotFound, "product not found: " + type);
		response["retail_price"] = static_cast<long long>(product->GetRetailPrice());
		response["import_price"] = static_cast<long long>(product->GetImportPrice());
		response["export_price"] = static_cast<long long>(product->GetExportPrice());
		response["service_type"] = product->GetServiceType();
		response["service_quality"] = static_cast<double>(product->GetServiceQuality());
		return RequestStatus::Ok;
	}
}

void RegisterIndustryRequests(RequestRoutes& routes) {
	routes.Get("product info", &GetProductInfo);
}
