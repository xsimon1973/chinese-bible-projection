#pragma once

#include <string>
#include <vector>
#include <windows.h>
#include <gdiplus.h>

#include "bible_data.h"
#include "settings.h"

struct LayoutRun {
    std::wstring text;
    bool isNumber = false;
    float x = 0.0f;
};

struct LayoutLine {
    std::vector<LayoutRun> runs;
};

struct ProjectionLayout {
    std::vector<LayoutLine> lines;
    std::wstring title;
    float lineH = 0.0f;
    float titleH = 0.0f;
    float gap = 0.0f;
    float topY = 0.0f;
    float bottomY = 0.0f;
    float contentTop = 0.0f;
    float contentBottom = 0.0f;
    float marginX = 0.0f;
    float titlePx = 0.0f;
    float numPx = 0.0f;
    float versePx = 0.0f;
    bool hasTopTitle = false;
    bool hasBottomTitle = false;
    int canvasW = 0;
    int canvasH = 0;
    bool valid = false;
};

// 按照给定画布尺寸和设置，将经文排版为逻辑行（含自动换行）
ProjectionLayout buildLayout(Gdiplus::Graphics& g, int width, int height,
                             const AppSettings& settings,
                             const std::vector<Verse>& verses,
                             const std::wstring& title,
                             bool firstPage);

// 从 startLine 开始绘制到 contentBottom
void drawLayout(Gdiplus::Graphics& g, const ProjectionLayout& layout,
                const AppSettings& settings, int startLine, bool blank);

int visibleLineCount(const ProjectionLayout& layout);
int maxStartLine(const ProjectionLayout& layout);
