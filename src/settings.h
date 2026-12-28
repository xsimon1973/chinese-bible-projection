#pragma once

#include <string>
#include <windows.h>

struct AppSettings {
    std::wstring verseFontName = L"微软雅黑";
    std::wstring numberFontName = L"微软雅黑";
    std::wstring titleFontName = L"微软雅黑";
    int verseFontPt = 40;
    int numberFontPt = 22;
    int titleFontPt = 32;
    bool verseBold = false;
    bool numberBold = false;
    bool titleBold = true;

    COLORREF bgColor = RGB(0, 0, 0);
    COLORREF verseColor = RGB(255, 255, 255);
    COLORREF numberColor = RGB(255, 215, 130);
    COLORREF titleColor = RGB(160, 210, 255);

    int topPercent = 0;
    int bottomPercent = 15;
    bool newLineEachVerse = false;
    bool printTitleAtTop = true;
    bool printTitleAtBottom = false;
    bool printTitleAtTopAlways = false;

    // 投影屏选择：0=自动（第一个扩展屏），1..=第 n 个扩展屏（仅非主屏）
    int projectionScreen = 0;

    // 上次使用的圣经版本代码（CUVS / WCB / ...）
    std::wstring versionCode = L"CUVS";

    void load(const std::wstring& iniPath);
    void save(const std::wstring& iniPath) const;
    static std::wstring defaultIniPath();
};
