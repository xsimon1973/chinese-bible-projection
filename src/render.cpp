#include "render.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "utf8.h"

namespace {

using namespace Gdiplus;

const int kBaseHeight = 1080;

float fontSizePx(int pt, int height) {
    double scale = static_cast<double>(height) / kBaseHeight;
    return static_cast<float>(std::max(4.0, pt * (96.0 / 72.0) * scale));
}

Color gdiColor(COLORREF c) {
    return Color(255, GetRValue(c), GetGValue(c), GetBValue(c));
}

float measureText(Graphics& g, Font& font, const std::wstring& text, const StringFormat& sf) {
    if (text.empty()) return 0.0f;
    RectF box;
    g.MeasureString(text.c_str(), static_cast<int>(text.size()), &font,
                    RectF(0, 0, 100000, 100000), &sf, &box);
    return box.Width;
}

// 中文逐字、英文按词切分，便于自然换行
std::vector<std::wstring> tokenize(const std::wstring& s) {
    std::vector<std::wstring> out;
    size_t i = 0;
    while (i < s.size()) {
        wchar_t c = s[i];
        if (c == L'\r' || c == L'\n') { ++i; continue; }
        if (iswalnum(c) || c == L'\'' || c == L'-') {
            size_t j = i;
            while (j < s.size() && (iswalnum(s[j]) || s[j] == L'\'' || s[j] == L'-')) ++j;
            out.push_back(s.substr(i, j - i));
            i = j;
        } else if (c == L' ') {
            size_t j = i;
            while (j < s.size() && s[j] == L' ') ++j;
            out.push_back(s.substr(i, j - i));
            i = j;
        } else {
            out.push_back(std::wstring(1, c));
            ++i;
        }
    }
    return out;
}

class LineBuilder {
public:
    LineBuilder(Graphics& g, Font& numFont, Font& verseFont,
                float marginX, float indentX, float wrapRight,
                const StringFormat& sf)
        : g_(g), numFont_(numFont), verseFont_(verseFont),
          marginX_(marginX), wrapStartX_(indentX), wrapRight_(wrapRight), sf_(sf),
          x_(marginX) {}

    void setWrapStart(float x) { wrapStartX_ = x; }
    void setX(float x) { x_ = x; atLineStart_ = (x <= marginX_ + 0.01f); }
    float x() const { return x_; }

    void breakLine() {
        lines_.push_back(cur_);
        cur_.runs.clear();
        x_ = wrapStartX_;
        atLineStart_ = true;
    }

    void append(const std::wstring& s, bool isNumber) {
        Font& font = isNumber ? numFont_ : verseFont_;
        for (const auto& tok : tokenize(s)) {
            float tw = measureText(g_, font, tok, sf_);
            if (tok == L" " && atLineStart_) continue;
            if (!atLineStart_ && x_ + tw > wrapRight_) {
                breakLine();
                if (tok == L" ") continue;
                tw = measureText(g_, font, tok, sf_);
            }
            if (x_ + tw > wrapRight_ && tok.size() > 1) {
                // 超长单词逐字放入
                for (wchar_t ch : tok) {
                    std::wstring one(1, ch);
                    float cw = measureText(g_, font, one, sf_);
                    if (!atLineStart_ && x_ + cw > wrapRight_) breakLine();
                    pushChar(one, isNumber, font, cw);
                }
            } else {
                pushChar(tok, isNumber, font, tw);
            }
        }
    }

    std::vector<LayoutLine> take() {
        if (!cur_.runs.empty()) lines_.push_back(cur_);
        return lines_;
    }

private:
    void pushChar(const std::wstring& s, bool isNumber, Font& font, float w) {
        if (!cur_.runs.empty() && cur_.runs.back().isNumber == isNumber &&
            std::fabs(cur_.runs.back().x + measureText(g_, font, cur_.runs.back().text, sf_) - x_) < 0.8f) {
            cur_.runs.back().text += s;
        } else {
            LayoutRun r;
            r.text = s;
            r.isNumber = isNumber;
            r.x = x_;
            cur_.runs.push_back(std::move(r));
        }
        x_ += w;
        atLineStart_ = false;
    }

    Graphics& g_;
    Font& numFont_;
    Font& verseFont_;
    float marginX_, wrapStartX_, wrapRight_;
    const StringFormat& sf_;
    float x_;
    bool atLineStart_ = true;
    std::vector<LayoutLine> lines_;
    LayoutLine cur_;
};

}  // namespace

ProjectionLayout buildLayout(Gdiplus::Graphics& g, int width, int height,
                             const AppSettings& settings,
                             const std::vector<Verse>& verses,
                             const std::wstring& title,
                             bool /*firstPage*/) {
    ProjectionLayout L;
    if (width <= 0 || height <= 0) return L;
    L.canvasW = width;
    L.canvasH = height;

    double scale = static_cast<double>(height) / kBaseHeight;
    L.titlePx = fontSizePx(settings.titleFontPt, height);
    L.numPx = fontSizePx(settings.numberFontPt, height);
    L.versePx = fontSizePx(settings.verseFontPt, height);
    L.marginX = static_cast<float>(width * 0.05);
    L.titleH = L.titlePx * 1.35f;
    L.lineH = std::max(L.versePx, L.numPx) * 1.30f;
    L.gap = 10.0f * static_cast<float>(scale);

    L.topY = static_cast<float>(height * std::clamp(settings.topPercent, 0, 100) / 100.0);
    L.bottomY = static_cast<float>(height * (100 - std::clamp(settings.bottomPercent, 0, 100)) / 100.0);
    if (L.bottomY - L.topY < 20.0f) L.bottomY = static_cast<float>(height);
    L.hasTopTitle = settings.printTitleAtTop || settings.printTitleAtTopAlways;
    L.hasBottomTitle = settings.printTitleAtBottom;
    L.contentTop = L.topY + (L.hasTopTitle ? L.titleH + L.gap : 0.0f);
    L.contentBottom = L.bottomY - (L.hasBottomTitle ? L.titleH + L.gap : 0.0f);
    L.title = title;

    Font numFont(settings.numberFontName.c_str(), L.numPx,
                 settings.numberBold ? FontStyleBold : FontStyleRegular, UnitPixel);
    Font verseFont(settings.verseFontName.c_str(), L.versePx,
                   settings.verseBold ? FontStyleBold : FontStyleRegular, UnitPixel);

    StringFormat sf;
    sf.SetAlignment(StringAlignmentNear);
    sf.SetLineAlignment(StringAlignmentNear);
    sf.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
    sf.SetTrimming(StringTrimmingNone);

    float numW = L.numPx * 1.7f;
    float indentX = L.marginX + numW;
    float wrapRight = static_cast<float>(width) - L.marginX;

    LineBuilder builder(g, numFont, verseFont, L.marginX, indentX, wrapRight, sf);
    if (settings.newLineEachVerse) builder.setWrapStart(indentX);
    else builder.setWrapStart(L.marginX);

    for (size_t i = 0; i < verses.size(); ++i) {
        const Verse& v = verses[i];
        std::wstring num = std::to_wstring(v.verse) + L" ";
        std::wstring text = utf8ToWide(v.content);
        if (!text.empty() && text.back() == L'\n') text.pop_back();
        if (!text.empty() && text.back() == L'\r') text.pop_back();

        if (settings.newLineEachVerse) {
            builder.setX(L.marginX);
            builder.append(num, true);
            builder.setX(indentX);
            builder.append(text, false);
            if (i + 1 < verses.size()) builder.breakLine();
        } else {
            builder.append(num, true);
            builder.append(text, false);
        }
    }
    L.lines = builder.take();
    L.valid = true;
    return L;
}

void drawLayout(Gdiplus::Graphics& g, const ProjectionLayout& L,
                const AppSettings& settings, int startLine, bool blank,
                int fillW, int fillH) {
    using namespace Gdiplus;
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

    int bgW = fillW > 0 ? fillW : L.canvasW;
    int bgH = fillH > 0 ? fillH : L.canvasH;
    SolidBrush bg(gdiColor(settings.bgColor));
    g.FillRectangle(&bg, 0, 0, bgW, bgH);
    if (blank || !L.valid || L.lines.empty()) return;

    Font titleFont(settings.titleFontName.c_str(), L.titlePx,
                   settings.titleBold ? FontStyleBold : FontStyleRegular, UnitPixel);
    Font numFont(settings.numberFontName.c_str(), L.numPx,
                 settings.numberBold ? FontStyleBold : FontStyleRegular, UnitPixel);
    Font verseFont(settings.verseFontName.c_str(), L.versePx,
                   settings.verseBold ? FontStyleBold : FontStyleRegular, UnitPixel);

    SolidBrush titleBrush(gdiColor(settings.titleColor));
    SolidBrush numBrush(gdiColor(settings.numberColor));
    SolidBrush verseBrush(gdiColor(settings.verseColor));

    StringFormat sfTop;
    sfTop.SetAlignment(StringAlignmentNear);
    sfTop.SetLineAlignment(StringAlignmentNear);
    sfTop.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
    sfTop.SetTrimming(StringTrimmingNone);

    StringFormat sfCenter;
    sfCenter.SetAlignment(StringAlignmentCenter);
    sfCenter.SetLineAlignment(StringAlignmentNear);
    sfCenter.SetFormatFlags(StringFormatFlagsNoWrap);

    float width = static_cast<float>(L.canvasW);
    if (L.hasTopTitle && !L.title.empty()) {
        g.DrawString(L.title.c_str(), static_cast<int>(L.title.size()), &titleFont,
                     RectF(0, L.topY, width, L.titleH + L.gap), &sfCenter, &titleBrush);
    }
    if (L.hasBottomTitle && !L.title.empty()) {
        g.DrawString(L.title.c_str(), static_cast<int>(L.title.size()), &titleFont,
                     RectF(0, L.bottomY - L.titleH, width, L.titleH + L.gap), &sfCenter, &titleBrush);
    }

    startLine = std::clamp(startLine, 0, static_cast<int>(L.lines.size()) - 1);
    int visible = visibleLineCount(L);
    int endLine = std::min(static_cast<int>(L.lines.size()), startLine + visible);
    for (int i = startLine; i < endLine; ++i) {
        float y = L.contentTop + (i - startLine) * L.lineH;
        if (y + L.lineH > L.contentBottom + 0.5f) break;
        for (const auto& run : L.lines[i].runs) {
            Font& font = run.isNumber ? numFont : verseFont;
            Brush& brush = run.isNumber ? numBrush : verseBrush;
            g.DrawString(run.text.c_str(), static_cast<int>(run.text.size()), &font,
                         RectF(run.x, y, width, L.lineH), &sfTop, &brush);
        }
    }
}

int visibleLineCount(const ProjectionLayout& L) {
    if (!L.valid || L.lineH <= 0) return 1;
    return std::max(1, static_cast<int>((L.contentBottom - L.contentTop) / L.lineH));
}

int maxStartLine(const ProjectionLayout& L) {
    return std::max(0, static_cast<int>(L.lines.size()) - visibleLineCount(L));
}
