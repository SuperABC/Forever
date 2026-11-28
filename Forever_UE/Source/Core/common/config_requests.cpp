// 资源文件类请求(不依赖任何域，读Config的resource_paths)，见request_implement.md。
#include "common/request_implement.h"

#include "common/config.h"

#include <vector>


using namespace std;

namespace {
	// GET resource path {name} -> {path}：按文件名(含扩展名)在resource_paths里找真实路径。
	RequestStatus GetResourcePath(const RequestContext&, const JsonValue& params, JsonValue& response) {
		const string name = params["name"].AsString();
		if (name.empty()) return Fail(response, RequestStatus::BadRequest, "name is required");
		const string path = Config::GetResourceFilePath(name);
		if (path.empty()) return Fail(response, RequestStatus::NotFound, "resource not found: " + name);
		response["path"] = path;
		return RequestStatus::Ok;
	}

	// GET resource files {folder, extensions?} -> {files}：每个resource_paths根目录下的<folder>(不递归)里扩展名匹配的文件，
	// 现场扫磁盘，UTF-8文件名排好序；extensions省略=不限。扫到的顺手登记进文件名索引(缓存预热，不改游戏状态)，见config.md。
	RequestStatus GetResourceFiles(const RequestContext&, const JsonValue& params, JsonValue& response) {
		vector<string> extensions;
		if (params["extensions"].IsArray()) {
			for (unsigned int i = 0; i < params["extensions"].size(); i++) extensions.push_back(params["extensions"][i].AsString());
		}
		JsonValue files(DATA_ARRAY);
		for (const string& name : Config::ListResourceFiles(params["folder"].AsString(), extensions)) files.append(JsonValue(name));
		response["files"] = files;
		return RequestStatus::Ok;
	}
}

void RegisterConfigRequests(RequestRoutes& routes) {
	routes.Get("resource path", &GetResourcePath);
	routes.Get("resource files", &GetResourceFiles);
}
