#pragma once

#include "player/app_mod.h"

#include <string>
#include <vector>


// Core内置App(手机厂家自带的，不经过AppFactory、不受config.json的app_mods控制，任何配置下桌面上都有)。
// 目前只有短信app(app_sms)。Phone::BuildAppList/LaunchApp先查这里再查工厂，同名id内置优先。见app.md。
namespace BuiltinApps {
	// 内置App的id，桌面图标顺序(排在工厂App前面)。
	const std::vector<std::string>& GetIds();
	bool IsBuiltin(const std::string& id);
	// 新建一个实例，id不是内置的返回nullptr。所有权交给调用方(包成App(AppMod*)，析构时delete)。
	AppMod* Create(const std::string& id);
}
