#include "settings.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <algorithm>
#include <map>
#include <string>

#include "utf8.h"

namespace {

// 兼容旧版（GBK/ANSI）配置文件：非法 UTF-8 字节序列按系统代码页转码
std::string normalizeValue(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()),
                                nullptr, 0);
    if (n > 0) return s;
    int m = MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (m <= 0) return s;
    std::wstring w(static_cast<size_t>(m), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), &w[0], m);
    return wideToUtf8(w);
}

std::map<std::string, std::string> readIniMap(const std::wstring& path) {
    std::map<std::string, std::string> m;
    std::ifstream f(path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '[' || line[0] == ';' || line[0] == '#') continue;
        size_t p = line.find('=');
        if (p == std::string::npos) continue;
        m[trimAscii(line.substr(0, p))] = normalizeValue(trimAscii(line.substr(p + 1)));
    }
    return m;
}

std::wstring getW(const std::map<std::string, std::string>& m, const char* key,
                  const std::wstring& def) {
    auto it = m.find(key);
    return it == m.end() ? def : utf8ToWide(it->second);
}

int getI(const std::map<std::string, std::string>& m, const char* key, int def) {
    auto it = m.find(key);
    return it == m.end() ? def : std::atoi(it->second.c_str());
}

COLORREF parseColor(const std::string& s, COLORREF def) {
    unsigned int r = 0, g = 0, b = 0;
    if (std::sscanf(s.c_str(), "#%02x%02x%02x", &r, &g, &b) == 3) return RGB(r, g, b);
    return def;
}

std::string formatColor(COLORREF c) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
    return buf;
}

}  // namespace

std::wstring AppSettings::defaultIniPath() {
    wchar_t dir[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, dir, MAX_PATH);
    wchar_t* slash = wcsrchr(dir, L'\\');
    if (slash) *slash = L'\0';
    return std::wstring(dir) + L"\\settings.ini";
}

void AppSettings::load(const std::wstring& path) {
    auto m = readIniMap(path);
    verseFontName = getW(m, "VerseFont", verseFontName);
    numberFontName = getW(m, "NumberFont", numberFontName);
    titleFontName = getW(m, "TitleFont", titleFontName);
    verseFontPt = getI(m, "VerseFontPt", verseFontPt);
    numberFontPt = getI(m, "NumberFontPt", numberFontPt);
    titleFontPt = getI(m, "TitleFontPt", titleFontPt);
    verseBold = getI(m, "VerseBold", verseBold ? 1 : 0) != 0;
    numberBold = getI(m, "NumberBold", numberBold ? 1 : 0) != 0;
    titleBold = getI(m, "TitleBold", titleBold ? 1 : 0) != 0;

    bgColor = parseColor(m.count("BgColor") ? m["BgColor"] : formatColor(bgColor), bgColor);
    verseColor = parseColor(m.count("VerseColor") ? m["VerseColor"] : formatColor(verseColor), verseColor);
    numberColor = parseColor(m.count("NumberColor") ? m["NumberColor"] : formatColor(numberColor), numberColor);
    titleColor = parseColor(m.count("TitleColor") ? m["TitleColor"] : formatColor(titleColor), titleColor);

    topPercent = getI(m, "TopPercent", topPercent);
    bottomPercent = getI(m, "BottomPercent", bottomPercent);
    newLineEachVerse = getI(m, "NewLineEachVerse", newLineEachVerse ? 1 : 0) != 0;
    printTitleAtTop = getI(m, "PrintTitleAtTop", printTitleAtTop ? 1 : 0) != 0;
    printTitleAtBottom = getI(m, "PrintTitleAtBottom", printTitleAtBottom ? 1 : 0) != 0;
    printTitleAtTopAlways = getI(m, "PrintTitleAtTopAlways", printTitleAtTopAlways ? 1 : 0) != 0;
    // 投影屏仅选择扩展屏（非主屏）：0=自动，1..=第 n 个扩展屏
    projectionScreen = std::clamp(getI(m, "ProjectionScreen", projectionScreen), 0, 16);
    versionCode = getW(m, "Version", versionCode);
}

void AppSettings::save(const std::wstring& path) const {
    char num[32];
    std::ofstream f(path.c_str(), std::ios::binary | std::ios::trunc);
    if (!f) return;
    f << "[Settings]\r\n";
    f << "VerseFont=" << wideToUtf8(verseFontName) << "\r\n";
    f << "NumberFont=" << wideToUtf8(numberFontName) << "\r\n";
    f << "TitleFont=" << wideToUtf8(titleFontName) << "\r\n";
    auto writeInt = [&](const char* key, int v) {
        std::snprintf(num, sizeof(num), "%d", v);
        f << key << "=" << num << "\r\n";
    };
    writeInt("VerseFontPt", verseFontPt);
    writeInt("NumberFontPt", numberFontPt);
    writeInt("TitleFontPt", titleFontPt);
    writeInt("VerseBold", verseBold ? 1 : 0);
    writeInt("NumberBold", numberBold ? 1 : 0);
    writeInt("TitleBold", titleBold ? 1 : 0);
    f << "BgColor=" << formatColor(bgColor) << "\r\n";
    f << "VerseColor=" << formatColor(verseColor) << "\r\n";
    f << "NumberColor=" << formatColor(numberColor) << "\r\n";
    f << "TitleColor=" << formatColor(titleColor) << "\r\n";
    writeInt("TopPercent", topPercent);
    writeInt("BottomPercent", bottomPercent);
    writeInt("NewLineEachVerse", newLineEachVerse ? 1 : 0);
    writeInt("PrintTitleAtTop", printTitleAtTop ? 1 : 0);
    writeInt("PrintTitleAtBottom", printTitleAtBottom ? 1 : 0);
    writeInt("PrintTitleAtTopAlways", printTitleAtTopAlways ? 1 : 0);
    writeInt("ProjectionScreen", projectionScreen);
    f << "Version=" << wideToUtf8(versionCode) << "\r\n";
}
