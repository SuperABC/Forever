# app.h / app.cpp

## 职责

`App`：手机里的一个App实例，**薄包装类**，持有`AppMod*`+`AppFactory*`，方法(`Init`/`Loop`/`Back`/`Refresh`/`Exit`)直接转发给mod。

## 关键设计

- 照抄`Core/player/puzzle.h`的写法：构造时`factory->CreateApp(id)`拿到mod，析构时`factory->DestroyApp(mod)`，保证跨DLL的`new`/`delete`成对。
- 由`Phone::AppEntry`独占持有，多个App实例互不干扰；**画布共享**，所有App用`Phone`持有的同一块`Canvas`，`App`只是转发，不持有画布所有权。
- 禁止默认构造。

## 依赖关系

- 依赖：`player/app_mod.h`、`player/app_factory.h`。
- 被谁依赖：`Core/player/phone.h`；具体App在`Source/Basic/player/app_*.h/.cpp`。

## Core内置App(2026-11-28)
手机厂家自带的App(短信`app_sms`见`sms.md`，导航`app_navigation`见`navigation.md`，桌面上依次排在最前面)不经过AppFactory、不受`config.json`的`app_mods`控制，任何配置下都在桌面上。
- `App(AppMod* builtin)`：包一个Core自己new出来的AppMod，`factory`为空，析构时直接`delete`(同一个dll，安全)。工厂创建的仍走`factory->DestroyApp`。
- `BuiltinApps::GetIds()/IsBuiltin(id)/Create(id)`：`Phone::BuildAppList`先放内置App再放工厂App，`LaunchApp`按id选构造方式。mod注册了同名id时内置优先，打一条警告。
- 内置App的源文件也在ModHost/ModWeb里编(它们编`phone.cpp`)，所以内置App只能依赖Dependence(canvas/json/handle)，不能直接用Core的域类——数据都经请求st拿。
