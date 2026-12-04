#pragma once

#include <string>

std::wstring widen(const std::string& text);
std::string narrow(const std::wstring& text);
