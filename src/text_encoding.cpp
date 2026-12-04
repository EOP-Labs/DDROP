#include "text_encoding.hpp"

#include <windows.h>

std::wstring widen(const std::string& text) {
    if (text.empty())
    {
        return {};
    }
    UINT page = CP_UTF8;
    const int length = static_cast<int>(text.size());
    int size = MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, text.data(), length, nullptr, 0);
    if (!size)
    {
        page = CP_ACP;
        size = MultiByteToWideChar(page, 0, text.data(), length, nullptr, 0);
    }
    std::wstring result(size, L'\0');
    MultiByteToWideChar(page, 0, text.data(), length, result.data(), size);
    return result;
}

std::string narrow(const std::wstring& text) {
    if (text.empty())
    {
        return {};
    }
    const int length = static_cast<int>(text.size());
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(), size, nullptr, nullptr);
    return result;
}
