#pragma once

#include <filesystem>
#include <string>


// 文件路径 <-> UTF-8字符串，见path.md。
std::string PathToUtf8(const std::filesystem::path& path);
std::filesystem::path Utf8ToPath(const std::string& text);
