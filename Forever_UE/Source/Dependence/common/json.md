# json.h / json.cpp

## 职责

JsonCpp衍生的宽松JSON解析/输出器（`JsonValue`/`JsonReader`/`FastWriter`/`StyledWriter`等），是整个项目（Dependence/Core/Basic/
Mod）共用的JSON实现；`Core/common/config`、存档的JSON段、`RequestHandle`的请求/结果都用它。本文件按第三方衍生库对待，
不逐函数写文档。

## 关键设计

- **支持`//`和`/* */`注释**：选它而不是UE自带`Json`模块的原因见`Source/Core/common/config.md`——UE的`FJsonSerializer`是严格
  JSON，不支持注释，而`config.json`需要保留注释能力；同时纯C++、不依赖UE，Mod DLL也能用。
- **类型转换失败抛`DataException`**（`AsString`/`AsInt`/`AsUInt`/`AsDouble`/`AsBool`等）。`JsonReader::Parse`解析失败不抛异常，返回`false`，错误详情用`GetErrorMessages()`/`GetErrorStructures()`取；`operator>>`在解析失败时抛`DataException`。异常体系见`error.md`。
- `FastWriter`输出紧凑格式，`StyledWriter`输出带缩进的可读格式。
- **写出时转义字符串**：三个写出类(`FastWriter`、`StyledWriter`、`StyledStreamWriter`)写字符串值和键名都加引号并转义引号、反斜杠和控制字符(`\b \f \n \r \t`，其余控制字符写成`\u00XX`)，和`JsonReader::DecodeString`认的转义对称。mod参数这类任意文本带引号或反斜杠时，写出的`config.json`和存档manifest仍是合法JSON。
- **`JsonReader` 自己持有解析文本**：`Parse(const string&)`、`Parse(istream&)`、`Parse(const char*, const char*)`都先把文本拷进 reader 的 `document`，再由 `ParseDocument` 解析；错误里的 token 指针、`GetErrorMessages()` 和 `GetErrorStructures()` 都指这份成员文本，所以调用方的字符串/流/局部缓冲析构后仍能安全取错误行列号，解析后再改调用方的字符串也不影响。不要改回让 `begin` 指向调用方缓冲。

## 依赖关系

- 依赖：`error.h`、标准库。
- 被谁依赖：`handle.h`（include）、`Core/common/config.*`、`Core/common/save.*`、各domain里读写JSON的代码。
