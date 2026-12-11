#pragma once

#include "player/app_mod.h"
#include "player/app_factory.h"

#include <string>
#include <vector>


// App：手机里的一个App实例，薄包装类，持有Mod*+Factory*，方法直接转发——照抄
// Core/player/puzzle.h的写法(这里是Phone::AppEntry独占持有一个App，见Core/player/phone.h)。
class App {
public:
	/*
	* 禁止默认构造
	*/
	App() = delete;

	/*
	* 构造App实例
	* @factory: App工厂
	* @id: App类型标识
	*/
	App(AppFactory* factory, const std::string& id);

	/*
	* 构造Core内置App实例(不经过工厂、不受config的app_mods控制，比如短信app，见app.h)
	* @builtin: Core自己new出来的AppMod，App接管所有权，析构时直接delete(同一个dll，安全)
	*/
	explicit App(AppMod* builtin);

	/*
	* 析构App实例：工厂创建的走factory->DestroyApp(mod)，内置的直接delete
	*/
	~App();

	/*
	* App动态类型标识
	*/
	std::string GetType() const;

	/*
	* App实例唯一名称
	*/
	std::string GetName() const;

	/*
	* 给玩家看的名字(手机桌面图标下、任务列表里显示)，AppMod::GetDisplay
	*/
	std::string GetDisplay() const;

	// 这个App要不要上手机桌面(AppMod::showOnDesktop)。
	bool ShowOnDesktop() const;

	/*
	* 第一次打开这个App时调用一次
	* @canvas: 画布，不持有所有权
	* @request: 向Core发起查询的句柄
	*/
	void Init(Canvas* canvas, RequestHandle* request);

	/*
	* 前台运行时每帧调用一次
	* @canvas: 画布，不持有所有权
	* @ms: 距上一帧的毫秒数
	* @request: 向Core发起查询的句柄
	*/
	void Loop(Canvas* canvas, int ms, RequestHandle* request);

	/*
	* 收到"返回"操作时调用
	* @canvas: 画布，不持有所有权
	* @request: 向Core发起查询的句柄
	*/
	void Back(Canvas* canvas, RequestHandle* request);

	/*
	* 从后台切回前台时调用：不重新Init，只按已有状态重画一次
	* @canvas: 画布，不持有所有权
	* @request: 向Core发起查询的句柄
	*/
	void Refresh(Canvas* canvas, RequestHandle* request);

	/*
	* 在任务列表里被关掉时调用一次(之后实例被销毁)
	* @request: 向Core发起查询的句柄
	*/
	void Exit(RequestHandle* request);

private:
	// 工厂(内置App为nullptr)
	AppFactory* factory;

	// 模组对象
	AppMod* mod;
};


// Core内置App(手机厂家自带的，不经过AppFactory、不受config.json的app_mods控制，任何配置下桌面上都有)。
// 目前只有短信app(app_sms)。Phone::BuildAppList/LaunchApp先查这里再查工厂，同名id内置优先。见app.md。
namespace BuiltinApps {
	// 内置App的id，桌面图标顺序(排在工厂App前面)。
	const std::vector<std::string>& GetIds();
	bool IsBuiltin(const std::string& id);
	// 新建一个实例，id不是内置的返回nullptr。所有权交给调用方(包成App(AppMod*)，析构时delete)。
	AppMod* Create(const std::string& id);
}
