# path.h / path.cpp

## 职责

文件路径和UTF-8字符串互转：`PathToUtf8(path)`、`Utf8ToPath(text)`。

## 关键设计

- Windows上`std::filesystem::path::string()`给的是系统代码页(中文系统是GBK)，而脚本、mod、UE都按UTF-8传文件名。项目里路径约定统一是 UTF-8：进`std::filesystem::path`、用`ifstream`/`ofstream`、调`LoadLibraryW`前用`Utf8ToPath`，从文件系统转回字符串用`PathToUtf8`；`ProbeModDll`等只收`std::string path`的接口也把参数当UTF-8。这样中文目录和中文文件名在整个 Dependence/Core/Basic 文件边界都能用。
- 实现在cpp里(编进Dependence.lib)，按`__cpp_char8_t`区分C++17(`u8string`是`std::string`)和C++20(`u8string`是`std::u8string`)两种写法；UE模块是C++20，链接的是这份C++17编出来的实现，接口只用`std::string`和`std::filesystem::path`，两边一致。

## 依赖关系

- 依赖：`<filesystem>`、`<string>`。
- 被谁依赖：`Core/common/config.cpp`(配置、mod DLL、资源路径)、`Core/common/loader.cpp`、`Core/common/save.cpp`、`Core/story/script.cpp`、`Core/map/building.cpp`、`Dependence/common/mod.cpp`、`Basic/player/puzzle_common.h`、`Basic/map/roadnet_file.cpp`、`Basic/map/terrain_file.cpp`、CoreTest、ModHost(`host_core.cpp`)。
