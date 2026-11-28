# path.h / path.cpp

## 职责

文件路径和UTF-8字符串互转：`PathToUtf8(path)`、`Utf8ToPath(text)`。

## 关键设计

- Windows上`std::filesystem::path::string()`给的是系统代码页(中文系统是GBK)，而脚本、mod、UE都按UTF-8传文件名，所以凡是要和它们对上的路径(资源文件名索引、mod读图片、音乐文件)都走这两个函数。
- 实现在cpp里(编进Dependence.lib)，按`__cpp_char8_t`区分C++17(`u8string`是`std::string`)和C++20(`u8string`是`std::u8string`)两种写法；UE模块是C++20，链接的是这份C++17编出来的实现，接口只用`std::string`和`std::filesystem::path`，两边一致。

## 依赖关系

- 依赖：`<filesystem>`、`<string>`。
- 被谁依赖：`Core/common/config.cpp`(资源文件名索引)、CoreTest、ModHost(`host_core.cpp`)。
