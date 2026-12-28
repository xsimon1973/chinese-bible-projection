#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <windows.h>

inline std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
    return out;
}

inline std::string wideToUtf8(const std::wstring& s) {
    if (s.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                                nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                                   &out[0], n, nullptr, nullptr);
    return out;
}

inline std::string trimAscii(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && static_cast<unsigned char>(s[a]) <= ' ') ++a;
    while (b > a && static_cast<unsigned char>(s[b - 1]) <= ' ') --b;
    return s.substr(a, b - a);
}

inline std::string lowerAscii(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// 全角数字/标点转半角，便于解析用户输入
inline std::string normalizeInput(const std::string& s) {
    std::string out;
    out.reserve(s.size() * 3);
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (i + 2 < s.size()) {
            unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
            unsigned char c2 = static_cast<unsigned char>(s[i + 2]);
            // 全角空格 U+3000
            if (c == 0xE3 && c1 == 0x80 && c2 == 0x80) { out += ' '; i += 3; continue; }
            // 全角数字/冒号/连字符/句点 U+FF10-U+FF19, U+FF1A, U+FF0D, U+FF0E
            if (c == 0xEF && c1 == 0xBC) {
                if (c2 >= 0x90 && c2 <= 0x99) { out += static_cast<char>('0' + (c2 - 0x90)); i += 3; continue; }
                if (c2 == 0x9A) { out += ':'; i += 3; continue; }
                if (c2 == 0x8D) { out += '-'; i += 3; continue; }
                if (c2 == 0x8E) { out += '.'; i += 3; continue; }
            }
            // 中文破折号/连字符 U+2013-U+2016
            if (c == 0xE2 && c1 == 0x80 && (c2 == 0x93 || c2 == 0x94 || c2 == 0x95 || c2 == 0x96)) {
                out += '-'; i += 3; continue;
            }
            if (c == 0xE2 && c1 == 0x80 && c2 == 0xA6) { out += '-'; i += 3; continue; }  // ——
        }
        out += s[i++];
    }
    return out;
}
