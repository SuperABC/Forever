#include "path.h"


std::string PathToUtf8(const std::filesystem::path& path) {
#if defined(__cpp_char8_t)
	const std::u8string text = path.u8string();
	return std::string(text.begin(), text.end());
#else
	return path.u8string();
#endif
}

std::filesystem::path Utf8ToPath(const std::string& text) {
#if defined(__cpp_char8_t)
	return std::filesystem::path(std::u8string(text.begin(), text.end()));
#else
	return std::filesystem::u8path(text);
#endif
}
