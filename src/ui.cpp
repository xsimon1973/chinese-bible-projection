#include "ui.h"

#include <algorithm>
#include <commdlg.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <windows.h>
#include <gdiplus.h>

#include "dpi.h"
#include "monitor_select.h"
#include "utf8.h"

namespace {

using namespace Gdiplus;

enum {
    IDW_KEY = 1001, IDW_QUERY, IDW_BOOKLIST, IDW_HISTORY,
    IDW_BLANK, IDW_LIVE, IDW_MONITOR,
    IDW_PREV_LINE, IDW_NEXT_LINE, IDW_PREV_SCREEN, IDW_NEXT_SCREEN,
    IDW_BEGIN, IDW_END, IDW_SETTINGS, IDW_HELP, IDW_STATUS, IDW_HINT,
    IDW_VERSION, IDW_VLABEL, IDW_BOOKLABEL, IDW_HISTLABEL, IDW_PREVIEWLABEL
};

enum {
    IDS_VFONTBTN = 2001, IDS_NFONTBTN, IDS_TFONTBTN, IDS_BGCOLORBTN,
    IDS_VCOLORBTN, IDS_NCOLORBTN, IDS_TCOLORBTN,
    IDS_TOPPCT, IDS_BOTTOMPCT, IDS_NEWLINES, IDS_TITLEATTOP, IDS_TITLEATBOTTOM,
    IDS_TITLEALWAYS, IDS_MONITOR, IDS_PREVIEW, IDS_OK, IDS_CANCEL
};

constexpr UINT kMsgMonitorsChanged = WM_APP + 1;

struct SettingsDlgState {
    AppContext* ctx = nullptr;
    AppSettings tmp;
    HWND hVFont = nullptr, hNFont = nullptr, hTFont = nullptr;
    HWND hBg = nullptr, hVColor = nullptr, hNColor = nullptr, hTColor = nullptr;
    HWND hTop = nullptr, hBottom = nullptr, hMonitor = nullptr;
    HWND hNewLines = nullptr, hTopTitle = nullptr, hBottomTitle = nullptr, hAlwaysTop = nullptr;
    RECT previewRect = {0, 0, 0, 0};
    COLORREF custColors[16] = {0};
    std::vector<Verse> sampleVerses;
    UINT dpi = 96;
};

struct AutoSuppress {
    AppContext* ctx;
    bool prev;
    explicit AutoSuppress(AppContext* c) : ctx(c), prev(c->suppressNotify) { c->suppressNotify = true; }
    ~AutoSuppress() { ctx->suppressNotify = prev; }
};

LRESULT CALLBACK MainWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK LiveWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK SettingsWndProc(HWND, UINT, WPARAM, LPARAM);

std::wstring exeDir() {
    wchar_t buf[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    wchar_t* p = wcsrchr(buf, L'\\');
    if (p) *p = L'\0';
    return buf;
}

HWND addCtrl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style,
             int x, int y, int width, int height, int id, HFONT font) {
    HWND h = CreateWindowExW(0, cls, text, WS_VISIBLE | WS_CHILD | style,
                             x, y, width, height, parent, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)),
                             GetModuleHandleW(nullptr), nullptr);
    if (h && font) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return h;
}

std::wstring colorHex(COLORREF c) {
    wchar_t buf[16];
    swprintf(buf, 16, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
    return buf;
}

std::vector<MonitorInfo> enumMonitors() {
    std::vector<MonitorInfo> out;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hm, HDC, LPRECT, LPARAM lp) -> BOOL {
        auto* vec = reinterpret_cast<std::vector<MonitorInfo>*>(lp);
        MONITORINFO mi = {0};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(hm, &mi)) {
            MonitorInfo info;
            info.rc = mi.rcMonitor;
            info.primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
            vec->push_back(info);
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    if (out.empty()) {
        MonitorInfo m;
        m.rc = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        m.primary = true;
        out.push_back(m);
    }
    return out;
}

// 扩展屏 = 非主屏显示器。Windows「扩展」显示模式下，主屏与扩展屏显示不同桌面；
// 「复制」模式或单屏时不存在扩展屏，此时不应把投影画面显示到主屏。
std::vector<MonitorInfo> extensionMonitors() {
    std::vector<MonitorInfo> ext;
    for (const auto& m : enumMonitors()) {
        if (!m.primary) ext.push_back(m);
    }
    return ext;
}

// 返回当前选中的扩展屏矩形。没有扩展屏时返回空矩形并置 ok=false（绝不回退到主屏）。
RECT targetLiveRect(const AppSettings& s, bool* ok = nullptr) {
    return selectExtensionMonitorRect(enumMonitors(), s.projectionScreen, ok);
}

std::wstring extMonitorName(int index, const MonitorInfo& m) {
    wchar_t buf[96];
    swprintf(buf, 96, L"扩展屏 %d（%dx%d）", index,
             static_cast<int>(m.rc.right - m.rc.left),
             static_cast<int>(m.rc.bottom - m.rc.top));
    return buf;
}

void showNoExtensionHint(HWND owner) {
    MessageBoxW(owner,
                L"未检测到扩展屏，无法投影。\n\n"
                L"本程序只通过 Windows 的「扩展」显示模式把画面输出到扩展屏，不会显示在主屏上。\n"
                L"请按以下步骤操作：\n"
                L"1. 连接投影仪或第二台显示器，并确认已通电、信号线已接好；\n"
                L"2. 按 Win+P，选择「扩展」；\n"
                L"3. 确认扩展屏显示的是独立桌面（不是主屏的复制画面）；\n"
                L"4. 再按 L 或勾选「投影」。",
                L"未检测到扩展屏", MB_OK | MB_ICONINFORMATION);
}

// 主屏预览按目标扩展屏的实际宽高比显示（例如 4:3 投影仪、16:10 电视、21:9 带鱼屏），
// 没有扩展屏时按 16:9 显示。
double previewAspect(const AppContext& ctx) {
    RECT lr = targetLiveRect(ctx.settings);
    int lw = lr.right - lr.left, lh = lr.bottom - lr.top;
    if (lw > 20 && lh > 20) return static_cast<double>(lw) / static_cast<double>(lh);
    return 16.0 / 9.0;
}

void previewCanvas(const RECT& area, double aspect, int& px, int& py, int& pw, int& ph) {
    int rw = static_cast<int>(std::max(0L, area.right - area.left));
    int rh = static_cast<int>(std::max(0L, area.bottom - area.top));
    if (aspect < 0.5 || aspect > 5.0) aspect = 16.0 / 9.0;
    pw = rw;
    ph = static_cast<int>(rw / aspect + 0.5);
    if (ph > rh) {
        ph = rh;
        pw = static_cast<int>(rh * aspect + 0.5);
    }
    px = area.left + (rw - pw) / 2;
    py = area.top + (rh - ph) / 2;
}

void setStatus(AppContext& ctx, const std::wstring& text) {
    HWND st = GetDlgItem(ctx.hwndMain, IDW_STATUS);
    if (st) SetWindowTextW(st, text.c_str());
}

// 翻页以当前实际输出的画面为准：投影中且扩展屏可用时用扩展屏排版，否则用主屏预览排版
const ProjectionLayout& activeLayout(const AppContext& ctx) {
    if (ctx.live && ctx.liveLayout.valid) return ctx.liveLayout;
    return ctx.previewLayout;
}

void refreshStatus(AppContext& ctx) {
    const ProjectionLayout& L = activeLayout(ctx);
    int total = static_cast<int>(L.lines.size());
    int vis = visibleLineCount(L);
    int cur = total == 0 ? 0 : ctx.startLine + 1;
    wchar_t buf[256];
    swprintf(buf, 256, L"第 %d/%d 行（每屏 %d 行）· 共 %d 节 · F5/↓下一行  F6/↑上一行  B黑屏  L投影",
             cur, total, vis, static_cast<int>(ctx.queryVerses.size()));
    setStatus(ctx, buf);
}

void invalidateViews(AppContext& ctx) {
    if (ctx.hwndMain) InvalidateRect(ctx.hwndMain, &ctx.previewRect, FALSE);
    if (ctx.hwndLive) InvalidateRect(ctx.hwndLive, nullptr, FALSE);
}

void buildLayouts(AppContext& ctx) {
    int px, py, pw, ph;
    previewCanvas(ctx.previewRect, previewAspect(ctx), px, py, pw, ph);
    if (pw > 20 && ph > 20) {
        Bitmap bmp(pw, ph, PixelFormat32bppARGB);
        Graphics g(&bmp);
        ctx.previewLayout = buildLayout(g, pw, ph, ctx.settings, ctx.queryVerses,
                                        ctx.queryTitle, ctx.startLine == 0);
    }
    // 投影排版以投影窗实际客户区（物理像素）为准；仅在投影中才需要构建，未投影时按目标扩展屏分辨率排版
    int lw = 0, lh = 0;
    if (ctx.live || ctx.hwndLive) {
        if (ctx.hwndLive) {
            RECT cr = {0, 0, 0, 0};
            GetClientRect(ctx.hwndLive, &cr);
            lw = cr.right - cr.left;
            lh = cr.bottom - cr.top;
        } else {
            RECT lr = targetLiveRect(ctx.settings);
            lw = lr.right - lr.left;
            lh = lr.bottom - lr.top;
        }
    }
    if (lw > 20 && lh > 20) {
        Bitmap bmp(lw, lh, PixelFormat32bppARGB);
        Graphics g(&bmp);
        ctx.liveLayout = buildLayout(g, lw, lh, ctx.settings, ctx.queryVerses,
                                     ctx.queryTitle, ctx.startLine == 0);
    } else {
        ctx.liveLayout = ProjectionLayout{};
    }
    const ProjectionLayout& ref = activeLayout(ctx);
    ctx.startLine = std::clamp(ctx.startLine, 0, maxStartLine(ref));
    refreshStatus(ctx);
    invalidateViews(ctx);
}

void paintCanvas(HWND hwnd, int x, int y, int w, int h,
                 const ProjectionLayout& layout, const AppSettings& settings,
                 int startLine, bool blank) {
    if (w <= 0 || h <= 0) return;
    HDC hdc = GetDC(hwnd);
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP old = static_cast<HBITMAP>(SelectObject(mem, bmp));
    {
        Graphics g(mem);
        drawLayout(g, layout, settings, startLine, blank, w, h);
    }
    BitBlt(hdc, x, y, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(hwnd, hdc);
}

void addHistory(AppContext& ctx, const std::wstring& entry) {
    auto it = std::find(ctx.history.begin(), ctx.history.end(), entry);
    if (it != ctx.history.end()) ctx.history.erase(it);
    ctx.history.push_back(entry);
    if (ctx.history.size() > 50) ctx.history.erase(ctx.history.begin());
    HWND hList = GetDlgItem(ctx.hwndMain, IDW_HISTORY);
    if (hList) {
        AutoSuppress sup(&ctx);
        SendMessageW(hList, LB_RESETCONTENT, 0, 0);
        for (const auto& s : ctx.history) {
            SendMessageW(hList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
        }
        SendMessageW(hList, LB_SETCURSEL, static_cast<WPARAM>(ctx.history.size() - 1), 0);
    }
}

std::vector<const Book*> currentBookMatches(AppContext& ctx) {
    wchar_t buf[512];
    GetWindowTextW(GetDlgItem(ctx.hwndMain, IDW_KEY), buf, 512);
    std::string s = normalizeInput(wideToUtf8(buf));
    std::string kw;
    for (char ch : s) { if (ch >= '0' && ch <= '9') break; kw += ch; }
    return ctx.db().matchBooks(trimAscii(kw));
}

void updateBookList(AppContext& ctx, const std::wstring& input) {
    HWND hList = GetDlgItem(ctx.hwndMain, IDW_BOOKLIST);
    if (!hList) return;
    AutoSuppress sup(&ctx);
    SendMessageW(hList, LB_RESETCONTENT, 0, 0);
    std::string s = normalizeInput(wideToUtf8(input));
    std::string kw;
    for (char ch : s) { if (ch >= '0' && ch <= '9') break; kw += ch; }
    auto matches = ctx.db().matchBooks(trimAscii(kw));
    for (const Book* b : matches) {
        std::wstring line = utf8ToWide(b->clong) + L" (" + utf8ToWide(b->cshort) + L")";
        SendMessageW(hList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
    if (!matches.empty()) SendMessageW(hList, LB_SETCURSEL, 0, 0);
}

bool updateQuery(AppContext& ctx, const std::wstring& input, bool recordHistory,
                 bool showErrors, int forcedBookId = -1) {
    RefRange r;
    std::string err;
    if (!ctx.db().parseReference(wideToUtf8(input), r, &err)) {
        if (showErrors) MessageBoxW(ctx.hwndMain, utf8ToWide(err).c_str(), L"经文索引", MB_OK | MB_ICONWARNING);
        else setStatus(ctx, L"输入中… 例如：约翰福音 3:16-21（输入完整即实时预览）");
        return false;
    }
    if (forcedBookId > 0 && ctx.db().findBook(forcedBookId)) {
        r.bookId = forcedBookId;
        int maxCh = ctx.db().chapterCount(r.bookId);
        if (r.chapter > maxCh) r.chapter = 1;
        int maxV = ctx.db().verseCount(r.bookId, r.chapter);
        if (maxV == 0) { r.chapter = 1; maxV = ctx.db().verseCount(r.bookId, 1); }
        r.startVerse = std::min(r.startVerse, maxV);
        r.endVerse = std::clamp(r.endVerse, r.startVerse, maxV);
    }
    auto verses = ctx.db().getVerses(r.bookId, r.chapter, r.startVerse, r.endVerse);
    if (verses.empty()) {
        if (showErrors) MessageBoxW(ctx.hwndMain, L"找不到该范围的经文", L"经文索引", MB_OK | MB_ICONWARNING);
        return false;
    }
    ctx.queryVerses = std::move(verses);
    ctx.queryTitle = utf8ToWide(ctx.db().titleOf(r.bookId, r.chapter, r.startVerse, r.endVerse));
    ctx.startLine = 0;
    buildLayouts(ctx);
    if (recordHistory) addHistory(ctx, ctx.queryTitle);
    return true;
}

void resetVersionCombo(AppContext& ctx, int index) {
    HWND combo = GetDlgItem(ctx.hwndMain, IDW_VERSION);
    if (!combo) return;
    AutoSuppress sup(&ctx);
    SendMessageW(combo, CB_SETCURSEL, static_cast<WPARAM>(index), 0);
}

// 切换圣经版本：保持当前经文范围；若新版本没有这段经文（例如仅含新约的版本）则回退并提示
bool switchVersion(AppContext& ctx, int newIndex) {
    int count = static_cast<int>(ctx.library.versions().size());
    if (newIndex < 0 || newIndex >= count || newIndex == ctx.versionIndex) return false;
    int oldIndex = ctx.versionIndex;
    const std::wstring targetName = ctx.library.versions()[static_cast<size_t>(newIndex)].name;
    ctx.versionIndex = newIndex;

    if (!ctx.queryTitle.empty()) {
        RefRange r;
        std::string err;
        if (!ctx.db().parseReference(wideToUtf8(ctx.queryTitle), r, &err)) {
            ctx.versionIndex = oldIndex;
            resetVersionCombo(ctx, oldIndex);
            std::wstring msg = L"「" + targetName + L"」无法显示当前经文：\r\n" + utf8ToWide(err) +
                               L"\r\n已保持原版本。";
            MessageBoxW(ctx.hwndMain, msg.c_str(), L"切换版本", MB_OK | MB_ICONINFORMATION);
            return false;
        }
        auto verses = ctx.db().getVerses(r.bookId, r.chapter, r.startVerse, r.endVerse);
        if (verses.empty()) {
            ctx.versionIndex = oldIndex;
            resetVersionCombo(ctx, oldIndex);
            std::wstring msg = L"「" + targetName + L"」中没有这段经文，已保持原版本。";
            MessageBoxW(ctx.hwndMain, msg.c_str(), L"切换版本", MB_OK | MB_ICONINFORMATION);
            return false;
        }
        ctx.queryVerses = std::move(verses);
        ctx.queryTitle = utf8ToWide(ctx.db().titleOf(r.bookId, r.chapter, r.startVerse, r.endVerse));
        ctx.startLine = 0;
        buildLayouts(ctx);
    } else {
        buildLayouts(ctx);
    }

    ctx.settings.versionCode = utf8ToWide(ctx.library.versions()[static_cast<size_t>(newIndex)].code);
    ctx.settings.save(ctx.iniPath);
    resetVersionCombo(ctx, newIndex);
    SetFocus(ctx.hwndMain);
    return true;
}

void navigate(AppContext& ctx, int action) {
    const ProjectionLayout& L = activeLayout(ctx);
    int vis = visibleLineCount(L);
    int mx = maxStartLine(L);
    int s = ctx.startLine;
    switch (action) {
        case NAV_NEXT_LINE: ++s; break;
        case NAV_PREV_LINE: --s; break;
        case NAV_NEXT_SCREEN: s += vis; break;
        case NAV_PREV_SCREEN: s -= vis; break;
        case NAV_BEGIN: s = 0; break;
        case NAV_END: s = mx; break;
    }
    s = std::clamp(s, 0, mx);
    if (s != ctx.startLine) {
        ctx.startLine = s;
        refreshStatus(ctx);
        invalidateViews(ctx);
    }
}

void handleNavKey(AppContext& ctx, WPARAM key) {
    switch (key) {
        case VK_F5: case VK_DOWN: case VK_SPACE: navigate(ctx, NAV_NEXT_LINE); break;
        case VK_F6: case VK_UP: case VK_BACK: navigate(ctx, NAV_PREV_LINE); break;
        case VK_F7: case VK_NEXT: navigate(ctx, NAV_NEXT_SCREEN); break;
        case VK_F8: case VK_PRIOR: navigate(ctx, NAV_PREV_SCREEN); break;
        case VK_F9: case VK_END: navigate(ctx, NAV_END); break;
        case VK_F10: case VK_HOME: navigate(ctx, NAV_BEGIN); break;
    }
}

void toggleLive(AppContext& ctx, bool on);

void setBlank(AppContext& ctx, bool on) {
    ctx.blank = on;
    CheckDlgButton(ctx.hwndMain, IDW_BLANK, on ? BST_CHECKED : BST_UNCHECKED);
    invalidateViews(ctx);
}

std::wstring monitorButtonText(const AppSettings& s, const std::vector<MonitorInfo>& ext) {
    if (ext.empty()) return L"无扩展屏";
    int n = static_cast<int>(ext.size());
    if (n == 1) return L"扩展屏:1";
    if (s.projectionScreen >= 1 && s.projectionScreen <= n) {
        wchar_t buf[32];
        swprintf(buf, 32, L"扩展屏:%d", s.projectionScreen);
        return buf;
    }
    return L"扩展屏:自动";
}

void updateMonitorButton(AppContext& ctx) {
    HWND btn = GetDlgItem(ctx.hwndMain, IDW_MONITOR);
    if (!btn) return;
    auto ext = extensionMonitors();
    SetWindowTextW(btn, monitorButtonText(ctx.settings, ext).c_str());
}

// 在选中的扩展屏上创建/移动投影窗。没有扩展屏时返回 false，绝不在主屏显示投影。
bool placeLiveWindow(AppContext& ctx) {
    bool ok = false;
    RECT r = targetLiveRect(ctx.settings, &ok);
    if (!ok) return false;
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return false;
    if (!ctx.hwndLive) {
        ctx.hwndLive = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                       L"FreeWorshipLive", L"中文圣经投影",
                                       WS_POPUP | WS_VISIBLE, r.left, r.top, w, h,
                                       nullptr, nullptr, ctx.hInst, &ctx);
        if (!ctx.hwndLive) return false;
    }
    SetWindowPos(ctx.hwndLive, HWND_TOPMOST, r.left, r.top, w, h,
                 SWP_SHOWWINDOW | SWP_NOACTIVATE);
    ShowWindow(ctx.hwndLive, SW_SHOWNOACTIVATE);
    return true;
}

void stopLiveWindow(AppContext& ctx) {
    if (ctx.hwndLive) {
        DestroyWindow(ctx.hwndLive);
        ctx.hwndLive = nullptr;
    }
}

void toggleLive(AppContext& ctx, bool on) {
    if (on) {
        if (!placeLiveWindow(ctx)) {
            stopLiveWindow(ctx);
            ctx.live = false;
            CheckDlgButton(ctx.hwndMain, IDW_LIVE, BST_UNCHECKED);
            updateMonitorButton(ctx);
            buildLayouts(ctx);
            setStatus(ctx, L"未检测到扩展屏：请按 Win+P 选择「扩展」显示模式后再投影");
            showNoExtensionHint(ctx.hwndMain);
            return;
        }
    } else {
        stopLiveWindow(ctx);
    }
    ctx.live = on;
    CheckDlgButton(ctx.hwndMain, IDW_LIVE, on ? BST_CHECKED : BST_UNCHECKED);
    if (on) SetForegroundWindow(ctx.hwndMain);  // 投影窗在扩展屏上，不抢主屏焦点
    buildLayouts(ctx);
}

// 显示模式切换（Win+P）、显示器插拔或分辨率变化后重新同步投影窗
void refreshMonitorState(AppContext& ctx) {
    auto ext = extensionMonitors();
    int n = static_cast<int>(ext.size());
    if (ctx.settings.projectionScreen > n) {
        ctx.settings.projectionScreen = 0;
        ctx.settings.save(ctx.iniPath);
    }
    updateMonitorButton(ctx);
    if (ctx.live) {
        if (!placeLiveWindow(ctx)) {
            stopLiveWindow(ctx);
            ctx.live = false;
            CheckDlgButton(ctx.hwndMain, IDW_LIVE, BST_UNCHECKED);
            buildLayouts(ctx);
            setStatus(ctx, L"扩展屏已断开：投影已停止。请按 Win+P 选择「扩展」后重新开启投影");
            return;
        }
    }
    buildLayouts(ctx);
}

struct FontChoice {
    std::wstring name;
    int pt;
    bool bold;
};

bool chooseFontDlg(HWND owner, FontChoice& fc, UINT dpi) {
    LOGFONTW lf = {0};
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfHeight = -MulDiv(fc.pt, static_cast<int>(dpi), 72);
    lf.lfWeight = fc.bold ? FW_BOLD : FW_NORMAL;
    wcsncpy(lf.lfFaceName, fc.name.c_str(), LF_FACESIZE - 1);
    CHOOSEFONTW cf = {0};
    cf.lStructSize = sizeof(cf);
    cf.hwndOwner = owner;
    cf.lpLogFont = &lf;
    cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT;
    if (!ChooseFontW(&cf)) return false;
    fc.name = lf.lfFaceName;
    fc.pt = std::clamp(cf.iPointSize / 10, 8, 200);
    fc.bold = (lf.lfWeight >= FW_BOLD);
    return true;
}

bool chooseColorDlg(HWND owner, COLORREF& color, COLORREF cust[16]) {
    CHOOSECOLORW cc = {0};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner;
    cc.rgbResult = color;
    cc.lpCustColors = cust;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!ChooseColorW(&cc)) return false;
    color = cc.rgbResult;
    return true;
}

void refreshSettingsLabels(SettingsDlgState* st) {
    wchar_t buf[256];
    swprintf(buf, 256, L"%ls  %dpt", st->tmp.verseFontName.c_str(), st->tmp.verseFontPt);
    SetWindowTextW(st->hVFont, buf);
    swprintf(buf, 256, L"%ls  %dpt", st->tmp.numberFontName.c_str(), st->tmp.numberFontPt);
    SetWindowTextW(st->hNFont, buf);
    swprintf(buf, 256, L"%ls  %dpt", st->tmp.titleFontName.c_str(), st->tmp.titleFontPt);
    SetWindowTextW(st->hTFont, buf);
    SetWindowTextW(st->hBg, colorHex(st->tmp.bgColor).c_str());
    SetWindowTextW(st->hVColor, colorHex(st->tmp.verseColor).c_str());
    SetWindowTextW(st->hNColor, colorHex(st->tmp.numberColor).c_str());
    SetWindowTextW(st->hTColor, colorHex(st->tmp.titleColor).c_str());
}

void paintSettings(HWND hwnd, SettingsDlgState* st) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);

    // 颜色色块：绘制在颜色按钮左侧
    struct Swatch { HWND btn; COLORREF color; };
    Swatch swatches[] = {
        {st->hVColor, st->tmp.verseColor},
        {st->hNColor, st->tmp.numberColor},
        {st->hTColor, st->tmp.titleColor},
        {st->hBg, st->tmp.bgColor},
    };
    for (const auto& sw : swatches) {
        RECT r;
        GetWindowRect(sw.btn, &r);
        POINT pt{r.left, r.top};
        ScreenToClient(hwnd, &pt);
        int sx = MulDiv(88, static_cast<int>(st->dpi), 96);
        int sw2 = MulDiv(16, static_cast<int>(st->dpi), 96);
        int sy = MulDiv(5, static_cast<int>(st->dpi), 96);
        RECT box{pt.x + sx, pt.y + sy, pt.x + sx + sw2, pt.y + sy + sw2};
        HBRUSH br = CreateSolidBrush(sw.color);
        FillRect(hdc, &box, br);
        DeleteObject(br);
        FrameRect(hdc, &box, reinterpret_cast<HBRUSH>(GetStockObject(GRAY_BRUSH)));
    }

    // 实时预览
    const RECT& pr = st->previewRect;
    int pw = pr.right - pr.left, ph = pr.bottom - pr.top;
    if (pw > 20 && ph > 20) {
        Bitmap bmp(pw, ph, PixelFormat32bppARGB);
        Graphics g(&bmp);
        ProjectionLayout L = buildLayout(g, pw, ph, st->tmp, st->sampleVerses, L"约翰福音 3:16-18", true);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP hb = CreateCompatibleBitmap(hdc, pw, ph);
        HBITMAP old = static_cast<HBITMAP>(SelectObject(mem, hb));
        {
            Graphics g2(mem);
            drawLayout(g2, L, st->tmp, 0, false);
        }
        BitBlt(hdc, pr.left, pr.top, pw, ph, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(hb);
        DeleteDC(mem);
        RECT frame = pr;
        FrameRect(hdc, &frame, reinterpret_cast<HBRUSH>(GetStockObject(GRAY_BRUSH)));
    }
    EndPaint(hwnd, &ps);
}

void openSettings(AppContext& ctx) {
    auto* st = new SettingsDlgState();
    st->ctx = &ctx;
    st->tmp = ctx.settings;
    st->sampleVerses = ctx.db().getVerses(43, 3, 16, 18);
    st->dpi = ctx.uiDpi > 0 ? ctx.uiDpi : 96;
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"FreeWorshipSettings", L"设置",
                               WS_POPUP | WS_VISIBLE | WS_CAPTION | WS_SYSMENU,
                               CW_USEDEFAULT, CW_USEDEFAULT,
                               MulDiv(620, static_cast<int>(st->dpi), 96),
                               MulDiv(500, static_cast<int>(st->dpi), 96),
                               ctx.hwndMain, nullptr, ctx.hInst, st);
    if (!dlg) { delete st; return; }
    EnableWindow(ctx.hwndMain, FALSE);
    MSG msg;
    while (IsWindow(dlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(ctx.hwndMain, TRUE);
    SetForegroundWindow(ctx.hwndMain);
    refreshMonitorState(ctx);
}

void showHelp(HWND owner, const AppContext& ctx) {
    std::wstring help =
        L"欢迎大家使用 FreeWorship 圣经投影软件（C++ 重构版）\r\n"
        L"有任何建议或疑问，请与我联系：\r\n"
        L"邮箱：anderson916@gmail.com\r\n"
        L"网站：www.xiaomaizi.net\r\n\r\n"
        L"【使用帮助】\r\n"
        L"在顶部文本框输入经文索引，输入完整即实时预览；按回车或点「显示」加入历史。\r\n"
        L"格式：<书名> <章>:<起始节>-<结束节>  或  <书名> <章> <起始节> <结束节>\r\n"
        L"书名支持：中文全名、中文简称、中文拼音、拼音简称、英文名、英文简写。\r\n"
        L"例如：约翰福音 3:16-21、john 3 16 21、yhfy 3:16-21\r\n\r\n"
        L"书卷列表单击即切换该书卷；历史记录单击即回看。\r\n"
        L"窗口顶部「版本」下拉框可切换圣经译本，切换后保持当前经文范围。\r\n"
        L"投影只输出到 Windows「扩展」显示模式下的扩展屏（非主屏），主屏可继续输入和翻页，不会抢焦点。\r\n"
        L"若按 L 没有画面，请按 Win+P 选择「扩展」，确认扩展屏显示独立桌面后再投影。\r\n\r\n"
        L"【已加载的圣经版本】\r\n";
    for (const auto& v : ctx.library.versions()) {
        help += L"  " + v.name + L"：" + v.license + L"\r\n";
    }
    help +=
        L"  将符合格式的 .db 文件放入程序目录的 versions 文件夹可自动加载（详见其中 README.txt）。\r\n\r\n"
        L"【快捷键】\r\n"
        L"  F5 / ↓ / 空格   下一行          F6 / ↑ / 退格   上一行\r\n"
        L"  F7 / PageDown   下一屏          F8 / PageUp     上一屏\r\n"
        L"  F9 / End        末尾            F10 / Home      开始\r\n"
        L"  B              黑屏切换         L              投影开关\r\n"
        L"  F1             帮助             Esc            关闭投影";
    MessageBoxW(owner, help.c_str(), L"使用帮助", MB_OK | MB_ICONINFORMATION);
}

// 全局快捷键：焦点在输入框/列表/下拉框时不拦截文字与方向键，其余情况统一处理
bool handleShortcutKey(AppContext& ctx, HWND focus, WPARAM key) {
    if (key == VK_F1) { showHelp(ctx.hwndMain, ctx); return true; }
    if (key >= VK_F5 && key <= VK_F10) { handleNavKey(ctx, key); return true; }
    if (key == VK_ESCAPE && ctx.live) { toggleLive(ctx, false); return true; }

    wchar_t cls[64] = {0};
    if (focus) GetClassNameW(focus, cls, 64);
    bool typing = (wcscmp(cls, L"Edit") == 0 || wcscmp(cls, L"ListBox") == 0 ||
                   wcscmp(cls, L"ComboBox") == 0 || wcscmp(cls, L"ComboLBox") == 0);
    if (typing) return false;

    if (key == VK_DOWN || key == VK_UP || key == VK_NEXT || key == VK_PRIOR ||
        key == VK_HOME || key == VK_END || key == VK_SPACE || key == VK_BACK) {
        handleNavKey(ctx, key);
        return true;
    }
    if (key == L'B' || key == L'b') { setBlank(ctx, !ctx.blank); return true; }
    if (key == L'L' || key == L'l') { toggleLive(ctx, !ctx.live); return true; }
    return false;
}

// 按当前主窗口 DPI 重新创建界面字体，并应用到全部子控件
void applyUiFont(AppContext& ctx) {
    if (ctx.uiFont) {
        DeleteObject(ctx.uiFont);
        ctx.uiFont = nullptr;
    }
    int dpi = static_cast<int>(ctx.uiDpi > 0 ? ctx.uiDpi : 96);
    ctx.uiFont = CreateFontW(MulDiv(16, dpi, 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                             OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"微软雅黑");
    if (!ctx.hwndMain || !ctx.uiFont) return;
    SendMessageW(ctx.hwndMain, WM_SETFONT, reinterpret_cast<WPARAM>(ctx.uiFont), TRUE);
    EnumChildWindows(ctx.hwndMain, [](HWND child, LPARAM lp) -> BOOL {
        SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(lp), TRUE);
        return TRUE;
    }, reinterpret_cast<LPARAM>(ctx.uiFont));
}

// 主窗口控件布局：所有尺寸按 uiDpi/96 缩放，适配 100% / 125% / 150% / 200% 等系统缩放
void layoutMainControls(AppContext& ctx, int W, int H) {
    HWND hwnd = ctx.hwndMain;
    if (!hwnd) return;
    const int dpi = static_cast<int>(ctx.uiDpi > 0 ? ctx.uiDpi : 96);
    auto S = [dpi](int v) { return MulDiv(v, dpi, 96); };

    int ctrlY = H - S(118);
    int listTop = S(90);
    int listH = std::max(S(80), ctrlY - S(14) - listTop);
    int showX = W - S(92);
    int comboW = S(200);
    int comboX = showX - S(12) - comboW;
    int labelX = comboX - S(44);

    MoveWindow(GetDlgItem(hwnd, IDW_HINT), S(12), S(8), std::max(S(200), W - S(24)), S(20), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_KEY), S(12), S(32), std::max(S(160), labelX - S(24)), S(28), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_VLABEL), labelX, S(36), S(40), S(22), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_VERSION), comboX, S(32), comboW, S(220), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_QUERY), showX, S(32), S(80), S(28), TRUE);

    MoveWindow(GetDlgItem(hwnd, IDW_BOOKLABEL), S(12), S(68), S(180), S(20), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_HISTLABEL), S(242), S(68), S(200), S(20), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_PREVIEWLABEL), S(422), S(68), S(100), S(20), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_BOOKLIST), S(12), listTop, S(220), listH, TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_HISTORY), S(242), listTop, S(170), listH, TRUE);
    ctx.previewRect = {S(422), listTop, W - S(12), ctrlY - S(14)};

    MoveWindow(GetDlgItem(hwnd, IDW_BLANK), S(12), ctrlY, S(86), S(24), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_LIVE), S(106), ctrlY, S(86), S(24), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_MONITOR), S(200), ctrlY, S(116), S(24), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_STATUS), S(324), ctrlY, std::max(S(80), W - S(336)), S(24), TRUE);

    int navY = H - S(82);
    int n = 6, gap = S(8);
    int bw = std::max(S(80), (W - S(24) - gap * (n - 1)) / n);
    int ids[n] = {IDW_PREV_LINE, IDW_NEXT_LINE, IDW_PREV_SCREEN,
                  IDW_NEXT_SCREEN, IDW_BEGIN, IDW_END};
    for (int i = 0; i < n; ++i) {
        MoveWindow(GetDlgItem(hwnd, ids[i]), S(12) + i * (bw + gap), navY, bw, S(30), TRUE);
    }
    MoveWindow(GetDlgItem(hwnd, IDW_SETTINGS), S(12), H - S(46), S(96), S(30), TRUE);
    MoveWindow(GetDlgItem(hwnd, IDW_HELP), S(116), H - S(46), S(96), S(30), TRUE);
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppContext* ctx = reinterpret_cast<AppContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CREATE) {
        ctx = reinterpret_cast<AppContext*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
        ctx->hwndMain = hwnd;
        ctx->uiDpi = windowDpi(hwnd);
        applyUiFont(*ctx);

        addCtrl(hwnd, L"STATIC", L"输入经文索引即实时预览 · F5/↓/空格 下一行  F6/↑ 上一行  F7/PgDn 下一屏  F8/PgUp 上一屏  B 黑屏  L 投影(仅扩展屏)",
                SS_LEFT, 12, 8, 1100, 20, IDW_HINT, ctx->uiFont);
        addCtrl(hwnd, L"EDIT", L"约翰福音 3:16-21", WS_BORDER | ES_AUTOHSCROLL,
                12, 32, 500, 28, IDW_KEY, ctx->uiFont);
        addCtrl(hwnd, L"STATIC", L"版本:", SS_LEFT, 760, 36, 40, 22, IDW_VLABEL, ctx->uiFont);
        HWND hVer = addCtrl(hwnd, L"COMBOBOX", L"", WS_BORDER | CBS_DROPDOWNLIST | WS_VSCROLL,
                            804, 32, 200, 220, IDW_VERSION, ctx->uiFont);
        for (const auto& v : ctx->library.versions()) {
            SendMessageW(hVer, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(v.name.c_str()));
        }
        SendMessageW(hVer, CB_SETCURSEL, static_cast<WPARAM>(ctx->versionIndex), 0);
        addCtrl(hwnd, L"BUTTON", L"显示", BS_PUSHBUTTON | BS_DEFPUSHBUTTON,
                520, 32, 76, 28, IDW_QUERY, ctx->uiFont);

        addCtrl(hwnd, L"STATIC", L"书卷（单击切换）", SS_LEFT, 12, 68, 180, 20, IDW_BOOKLABEL, ctx->uiFont);
        addCtrl(hwnd, L"STATIC", L"历史记录（单击回看）", SS_LEFT, 242, 68, 200, 20, IDW_HISTLABEL, ctx->uiFont);
        addCtrl(hwnd, L"STATIC", L"预览", SS_LEFT, 422, 68, 100, 20, IDW_PREVIEWLABEL, ctx->uiFont);
        addCtrl(hwnd, L"LISTBOX", nullptr, WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_HASSTRINGS,
                12, 90, 220, 300, IDW_BOOKLIST, ctx->uiFont);
        addCtrl(hwnd, L"LISTBOX", nullptr, WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_HASSTRINGS,
                242, 90, 170, 300, IDW_HISTORY, ctx->uiFont);

        addCtrl(hwnd, L"BUTTON", L"黑屏(B)", BS_AUTOCHECKBOX, 12, 620, 86, 24, IDW_BLANK, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"投影(L)", BS_AUTOCHECKBOX, 106, 620, 86, 24, IDW_LIVE, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"扩展屏:自动", BS_PUSHBUTTON, 200, 620, 116, 24, IDW_MONITOR, ctx->uiFont);
        addCtrl(hwnd, L"STATIC", L"", SS_LEFT, 324, 620, 770, 24, IDW_STATUS, ctx->uiFont);

        addCtrl(hwnd, L"BUTTON", L"上一行(F6)", BS_PUSHBUTTON, 12, 650, 120, 30, IDW_PREV_LINE, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"下一行(F5)", BS_PUSHBUTTON, 140, 650, 120, 30, IDW_NEXT_LINE, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"上一屏(F8)", BS_PUSHBUTTON, 268, 650, 120, 30, IDW_PREV_SCREEN, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"下一屏(F7)", BS_PUSHBUTTON, 396, 650, 120, 30, IDW_NEXT_SCREEN, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"开始(F10)", BS_PUSHBUTTON, 524, 650, 120, 30, IDW_BEGIN, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"末尾(F9)", BS_PUSHBUTTON, 652, 650, 120, 30, IDW_END, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"设置...", BS_PUSHBUTTON, 12, 688, 96, 30, IDW_SETTINGS, ctx->uiFont);
        addCtrl(hwnd, L"BUTTON", L"帮助(F1)", BS_PUSHBUTTON, 116, 688, 96, 30, IDW_HELP, ctx->uiFont);

        AutoSuppress sup(ctx);
        updateBookList(*ctx, L"");
        addHistory(*ctx, L"约翰福音 3:16-21");
        updateMonitorButton(*ctx);
        updateQuery(*ctx, L"约翰福音 3:16-21", false, false);
        return 0;
    }
    if (!ctx) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
        case WM_SIZE: {
            int W = LOWORD(lParam), H = HIWORD(lParam);
            layoutMainControls(*ctx, W, H);
            buildLayouts(*ctx);
            // 控件位置变化后重绘整个客户区，避免原位置残留旧像素
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_DPICHANGED: {
            // 主窗口被拖到不同缩放比例的显示器：更新字体并按建议矩形重新布局
            ctx->uiDpi = HIWORD(wParam);
            applyUiFont(*ctx);
            const RECT* pr = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(hwnd, nullptr, pr->left, pr->top, pr->right - pr->left, pr->bottom - pr->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            RECT rc = {0, 0, 0, 0};
            GetClientRect(hwnd, &rc);
            layoutMainControls(*ctx, rc.right, rc.bottom);
            buildLayouts(*ctx);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_COMMAND: {
            if (ctx->suppressNotify) return 0;
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            auto currentInput = [&]() -> std::wstring {
                wchar_t buf[512];
                GetWindowTextW(GetDlgItem(hwnd, IDW_KEY), buf, 512);
                return buf;
            };
            switch (id) {
                case IDW_QUERY:
                    updateQuery(*ctx, currentInput(), true, true, ctx->selectedBookId);
                    return 0;
                case IDW_VERSION:
                    if (code == CBN_SELCHANGE) {
                        int sel = static_cast<int>(SendMessageW(GetDlgItem(hwnd, IDW_VERSION), CB_GETCURSEL, 0, 0));
                        switchVersion(*ctx, sel);
                    }
                    return 0;
                case IDW_PREV_LINE: navigate(*ctx, NAV_PREV_LINE); return 0;
                case IDW_NEXT_LINE: navigate(*ctx, NAV_NEXT_LINE); return 0;
                case IDW_PREV_SCREEN: navigate(*ctx, NAV_PREV_SCREEN); return 0;
                case IDW_NEXT_SCREEN: navigate(*ctx, NAV_NEXT_SCREEN); return 0;
                case IDW_BEGIN: navigate(*ctx, NAV_BEGIN); return 0;
                case IDW_END: navigate(*ctx, NAV_END); return 0;
                case IDW_BLANK:
                    if (code == BN_CLICKED) setBlank(*ctx, IsDlgButtonChecked(hwnd, IDW_BLANK) == BST_CHECKED);
                    return 0;
                case IDW_LIVE:
                    if (code == BN_CLICKED) toggleLive(*ctx, IsDlgButtonChecked(hwnd, IDW_LIVE) == BST_CHECKED);
                    return 0;
                case IDW_MONITOR: {
                    auto ext = extensionMonitors();
                    if (ext.empty()) {
                        showNoExtensionHint(hwnd);
                        return 0;
                    }
                    int n = static_cast<int>(ext.size());
                    if (n > 1) {
                        int cur = std::clamp(ctx->settings.projectionScreen, 0, n);
                        ctx->settings.projectionScreen = (cur + 1) % (n + 1);
                        ctx->settings.save(ctx->iniPath);
                    }
                    refreshMonitorState(*ctx);
                    return 0;
                }
                case IDW_SETTINGS: openSettings(*ctx); return 0;
                case IDW_HELP: showHelp(hwnd, *ctx); return 0;
                case IDW_KEY:
                    if (code == EN_CHANGE) {
                        ctx->selectedBookId = -1;
                        std::wstring text = currentInput();
                        updateBookList(*ctx, text);
                        updateQuery(*ctx, text, false, false);
                    }
                    return 0;
                case IDW_BOOKLIST:
                    if (code == LBN_SELCHANGE || code == LBN_DBLCLK) {
                        HWND lb = reinterpret_cast<HWND>(lParam);
                        int sel = static_cast<int>(SendMessageW(lb, LB_GETCURSEL, 0, 0));
                        auto books = currentBookMatches(*ctx);
                        if (sel >= 0 && sel < static_cast<int>(books.size())) {
                            const Book* b = books[sel];
                            ctx->selectedBookId = b->id;
                            std::wstring old = currentInput();
                            std::wstring rest;
                            for (const wchar_t* p = old.c_str(); *p; ++p) {
                                if (*p >= L'0' && *p <= L'9') { rest = p; break; }
                            }
                            if (rest.empty()) rest = L"1";
                            std::wstring text = utf8ToWide(b->clong) + L" " + rest;
                            {
                                AutoSuppress sup(ctx);
                                SetWindowTextW(GetDlgItem(hwnd, IDW_KEY), text.c_str());
                                updateBookList(*ctx, text);
                            }
                            if (code == LBN_DBLCLK) {
                                AutoSuppress sup(ctx);
                                int maxV = ctx->db().verseCount(b->id, 1);
                                if (maxV > 0) {
                                    ctx->queryVerses = ctx->db().getVerses(b->id, 1, 1, maxV);
                                    ctx->queryTitle = utf8ToWide(ctx->db().titleOf(b->id, 1, 1, maxV));
                                    ctx->startLine = 0;
                                    addHistory(*ctx, ctx->queryTitle);
                                }
                            }
                            updateQuery(*ctx, text, code == LBN_DBLCLK, true, b->id);
                        }
                    }
                    return 0;
                case IDW_HISTORY:
                    if (code == LBN_SELCHANGE || code == LBN_DBLCLK) {
                        HWND lb = reinterpret_cast<HWND>(lParam);
                        int sel = static_cast<int>(SendMessageW(lb, LB_GETCURSEL, 0, 0));
                        if (sel >= 0 && sel < static_cast<int>(ctx->history.size())) {
                            AutoSuppress sup(ctx);
                            SetWindowTextW(GetDlgItem(hwnd, IDW_KEY), ctx->history[sel].c_str());
                            ctx->selectedBookId = -1;
                            updateBookList(*ctx, ctx->history[sel]);
                            updateQuery(*ctx, ctx->history[sel], false, true);
                        }
                    }
                    return 0;
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (handleShortcutKey(*ctx, GetFocus(), wParam)) return 0;
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            // 背景在 WM_PAINT 中统一填充，控件移动/缩放后不会残留旧像素
            RECT client;
            GetClientRect(hwnd, &client);
            FillRect(ps.hdc, &client, GetSysColorBrush(COLOR_WINDOW));
            int px, py, pw, ph;
            previewCanvas(ctx->previewRect, previewAspect(*ctx), px, py, pw, ph);
            if (pw > 20 && ph > 20) {
                RECT frame{px - 1, py - 1, px + pw + 1, py + ph + 1};
                FrameRect(ps.hdc, &frame, reinterpret_cast<HBRUSH>(GetStockObject(GRAY_BRUSH)));
                paintCanvas(hwnd, px, py, pw, ph, ctx->previewLayout,
                            ctx->settings, ctx->startLine, ctx->blank);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
            // 显示模式切换（Win+P）、显示器插拔或分辨率变化：延后到消息循环中统一处理
            PostMessageW(hwnd, kMsgMonitorsChanged, 0, 0);
            return 0;
        case kMsgMonitorsChanged:
            refreshMonitorState(*ctx);
            return 0;
        case WM_CLOSE:
            toggleLive(*ctx, false);
            ctx->settings.save(ctx->iniPath);
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (ctx->uiFont) DeleteObject(ctx->uiFont);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK LiveWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppContext* ctx = reinterpret_cast<AppContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CREATE) {
        ctx = reinterpret_cast<AppContext*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ctx));
        return 0;
    }
    if (!ctx) return DefWindowProcW(hwnd, msg, wParam, lParam);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_SIZE:
            // 投影窗尺寸变化（分辨率切换、DPI 变化等）：按新的客户区尺寸重新排版
            buildLayouts(*ctx);
            return 0;
        case WM_DPICHANGED: {
            // 扩展屏缩放比例变化：始终铺满目标扩展屏，不采用系统建议的小矩形。
            // 注意这里只移动已有窗口，不能在窗口创建过程中再次调用 placeLiveWindow（可能递归创建）。
            bool ok = false;
            RECT r = targetLiveRect(ctx->settings, &ok);
            if (ok) {
                SetWindowPos(hwnd, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top,
                             SWP_SHOWWINDOW | SWP_NOACTIVATE);
            }
            buildLayouts(*ctx);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            paintCanvas(hwnd, 0, 0, rc.right, rc.bottom, ctx->liveLayout,
                        ctx->settings, ctx->startLine, ctx->blank);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_KEYDOWN: {
            if (wParam == VK_ESCAPE) { toggleLive(*ctx, false); return 0; }
            if (wParam == L'B' || wParam == L'b') { setBlank(*ctx, !ctx->blank); return 0; }
            if (wParam == L'L' || wParam == L'l') { toggleLive(*ctx, false); return 0; }
            handleNavKey(*ctx, wParam);
            return 0;
        }
        case WM_CLOSE:
            toggleLive(*ctx, false);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsDlgState* st = reinterpret_cast<SettingsDlgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CREATE) {
        st = reinterpret_cast<SettingsDlgState*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        HFONT font = st->ctx->uiFont;
        const int dpi = static_cast<int>(st->dpi > 0 ? st->dpi : 96);
        auto S = [dpi](int v) { return MulDiv(v, dpi, 96); };
        int x = S(16), y = S(14), row = S(28);

        addCtrl(hwnd, L"STATIC", L"经文字体:", SS_LEFT, x, y, S(90), S(22), 0, font);
        st->hVFont = addCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, x + S(96), y, S(260), S(24), IDS_VFONTBTN, font);
        y += row;
        addCtrl(hwnd, L"STATIC", L"经文编号字体:", SS_LEFT, x, y, S(90), S(22), 0, font);
        st->hNFont = addCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, x + S(96), y, S(260), S(24), IDS_NFONTBTN, font);
        y += row;
        addCtrl(hwnd, L"STATIC", L"标题字体:", SS_LEFT, x, y, S(90), S(22), 0, font);
        st->hTFont = addCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, x + S(96), y, S(260), S(24), IDS_TFONTBTN, font);
        y += row + S(4);
        addCtrl(hwnd, L"STATIC", L"经文颜色:", SS_LEFT, x, y, S(84), S(22), 0, font);
        st->hVColor = addCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, x + S(90), y, S(110), S(24), IDS_VCOLORBTN, font);
        addCtrl(hwnd, L"STATIC", L"编号颜色:", SS_LEFT, x + S(210), y, S(84), S(22), 0, font);
        st->hNColor = addCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, x + S(300), y, S(110), S(24), IDS_NCOLORBTN, font);
        y += row;
        addCtrl(hwnd, L"STATIC", L"标题颜色:", SS_LEFT, x, y, S(84), S(22), 0, font);
        st->hTColor = addCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, x + S(90), y, S(110), S(24), IDS_TCOLORBTN, font);
        addCtrl(hwnd, L"STATIC", L"背景颜色:", SS_LEFT, x + S(210), y, S(84), S(22), 0, font);
        st->hBg = addCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, x + S(300), y, S(110), S(24), IDS_BGCOLORBTN, font);
        y += row + S(6);
        addCtrl(hwnd, L"STATIC", L"顶部留空:(0-100)", SS_LEFT, x, y, S(140), S(22), 0, font);
        st->hTop = addCtrl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | ES_NUMBER,
                           x + S(146), y, S(56), S(24), IDS_TOPPCT, font);
        addCtrl(hwnd, L"STATIC", L"底部留空:(0-100)", SS_LEFT, x + S(210), y, S(140), S(22), 0, font);
        st->hBottom = addCtrl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | ES_NUMBER,
                              x + S(356), y, S(56), S(24), IDS_BOTTOMPCT, font);
        y += row + S(4);
        st->hNewLines = addCtrl(hwnd, L"BUTTON", L"每节经文换行输出", BS_AUTOCHECKBOX, x, y, S(220), S(22), IDS_NEWLINES, font);
        y += row;
        st->hTopTitle = addCtrl(hwnd, L"BUTTON", L"顶部打印标题", BS_AUTOCHECKBOX, x, y, S(130), S(22), IDS_TITLEATTOP, font);
        st->hBottomTitle = addCtrl(hwnd, L"BUTTON", L"底部打印标题", BS_AUTOCHECKBOX, x + S(145), y, S(130), S(22), IDS_TITLEATBOTTOM, font);
        y += row;
        st->hAlwaysTop = addCtrl(hwnd, L"BUTTON", L"总是顶部打印标题", BS_AUTOCHECKBOX, x, y, S(220), S(22), IDS_TITLEALWAYS, font);
        y += row;
        addCtrl(hwnd, L"STATIC", L"投影屏幕:", SS_LEFT, x, y, S(80), S(22), 0, font);
        st->hMonitor = addCtrl(hwnd, L"COMBOBOX", L"", WS_BORDER | CBS_DROPDOWNLIST | WS_VSCROLL,
                               x + S(84), y, S(240), S(120), IDS_MONITOR, font);
        {
            auto ext = extensionMonitors();
            if (ext.empty()) {
                SendMessageW(st->hMonitor, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(L"未检测到扩展屏（请按 Win+P 选择「扩展」）"));
                SendMessageW(st->hMonitor, CB_SETCURSEL, 0, 0);
                EnableWindow(st->hMonitor, FALSE);
                st->tmp.projectionScreen = 0;
            } else {
                SendMessageW(st->hMonitor, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(L"自动（第一个扩展屏）"));
                for (int i = 0; i < static_cast<int>(ext.size()); ++i) {
                    std::wstring name = extMonitorName(i + 1, ext[i]);
                    SendMessageW(st->hMonitor, CB_ADDSTRING, 0,
                                 reinterpret_cast<LPARAM>(name.c_str()));
                }
                int sel = std::clamp(st->tmp.projectionScreen, 0, static_cast<int>(ext.size()));
                SendMessageW(st->hMonitor, CB_SETCURSEL, sel, 0);
                st->tmp.projectionScreen = sel;
            }
        }
        addCtrl(hwnd, L"STATIC", L"仅输出到扩展屏（非主屏）；无扩展屏时请按 Win+P 选择「扩展」",
                SS_LEFT, x, y + S(26), S(350), S(20), 0, font);

        addCtrl(hwnd, L"STATIC", L"实时预览", SS_LEFT, S(390), S(14), S(120), S(22), 0, font);
        st->previewRect = {S(390), S(40), S(604), S(195)};
        y += row + S(44);
        addCtrl(hwnd, L"BUTTON", L"确定", BS_PUSHBUTTON | BS_DEFPUSHBUTTON, x + S(70), y, S(96), S(28), IDS_OK, font);
        addCtrl(hwnd, L"BUTTON", L"取消", BS_PUSHBUTTON, x + S(190), y, S(96), S(28), IDS_CANCEL, font);

        wchar_t buf[32];
        swprintf(buf, 32, L"%d", st->tmp.topPercent);
        SetWindowTextW(st->hTop, buf);
        swprintf(buf, 32, L"%d", st->tmp.bottomPercent);
        SetWindowTextW(st->hBottom, buf);
        CheckDlgButton(hwnd, IDS_NEWLINES, st->tmp.newLineEachVerse);
        CheckDlgButton(hwnd, IDS_TITLEATTOP, st->tmp.printTitleAtTop);
        CheckDlgButton(hwnd, IDS_TITLEATBOTTOM, st->tmp.printTitleAtBottom);
        CheckDlgButton(hwnd, IDS_TITLEALWAYS, st->tmp.printTitleAtTopAlways);
        refreshSettingsLabels(st);
        return 0;
    }
    if (!st) return DefWindowProcW(hwnd, msg, wParam, lParam);
    switch (msg) {
        case WM_PAINT:
            paintSettings(hwnd, st);
            return 0;
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            auto repaint = [&]() { InvalidateRect(hwnd, nullptr, FALSE); };
            switch (id) {
                case IDS_VFONTBTN: {
                    FontChoice fc{st->tmp.verseFontName, st->tmp.verseFontPt, st->tmp.verseBold};
                    if (chooseFontDlg(hwnd, fc, st->dpi)) {
                        st->tmp.verseFontName = fc.name; st->tmp.verseFontPt = fc.pt; st->tmp.verseBold = fc.bold;
                        refreshSettingsLabels(st); repaint();
                    }
                    return 0;
                }
                case IDS_NFONTBTN: {
                    FontChoice fc{st->tmp.numberFontName, st->tmp.numberFontPt, st->tmp.numberBold};
                    if (chooseFontDlg(hwnd, fc, st->dpi)) {
                        st->tmp.numberFontName = fc.name; st->tmp.numberFontPt = fc.pt; st->tmp.numberBold = fc.bold;
                        refreshSettingsLabels(st); repaint();
                    }
                    return 0;
                }
                case IDS_TFONTBTN: {
                    FontChoice fc{st->tmp.titleFontName, st->tmp.titleFontPt, st->tmp.titleBold};
                    if (chooseFontDlg(hwnd, fc, st->dpi)) {
                        st->tmp.titleFontName = fc.name; st->tmp.titleFontPt = fc.pt; st->tmp.titleBold = fc.bold;
                        refreshSettingsLabels(st); repaint();
                    }
                    return 0;
                }
                case IDS_VCOLORBTN:
                    if (chooseColorDlg(hwnd, st->tmp.verseColor, st->custColors)) { refreshSettingsLabels(st); repaint(); }
                    return 0;
                case IDS_NCOLORBTN:
                    if (chooseColorDlg(hwnd, st->tmp.numberColor, st->custColors)) { refreshSettingsLabels(st); repaint(); }
                    return 0;
                case IDS_TCOLORBTN:
                    if (chooseColorDlg(hwnd, st->tmp.titleColor, st->custColors)) { refreshSettingsLabels(st); repaint(); }
                    return 0;
                case IDS_BGCOLORBTN:
                    if (chooseColorDlg(hwnd, st->tmp.bgColor, st->custColors)) { refreshSettingsLabels(st); repaint(); }
                    return 0;
                case IDS_TOPPCT: case IDS_BOTTOMPCT:
                    if (code == EN_CHANGE) repaint();
                    return 0;
                case IDS_NEWLINES: case IDS_TITLEATTOP: case IDS_TITLEATBOTTOM: case IDS_TITLEALWAYS:
                    if (code == BN_CLICKED) repaint();
                    return 0;
                case IDS_MONITOR:
                    if (code == CBN_SELCHANGE) {
                        auto ext = extensionMonitors();
                        int sel = static_cast<int>(SendMessageW(st->hMonitor, CB_GETCURSEL, 0, 0));
                        if (!ext.empty()) st->tmp.projectionScreen = std::clamp(sel, 0, static_cast<int>(ext.size()));
                    }
                    return 0;
                case IDS_OK: {
                    wchar_t buf[32];
                    GetWindowTextW(st->hTop, buf, 32);
                    int top = _wtoi(buf);
                    GetWindowTextW(st->hBottom, buf, 32);
                    int bottom = _wtoi(buf);
                    if (top < 0 || top > 100 || bottom < 0 || bottom > 100 || top + bottom >= 100) {
                        MessageBoxW(hwnd, L"顶部留空比例或底部留空比例设置错误，请重新输入！", L"设置", MB_OK | MB_ICONWARNING);
                        return 0;
                    }
                    if (st->tmp.verseColor == st->tmp.bgColor) {
                        MessageBoxW(hwnd, L"经文字体颜色设置与背景色相同，会导致经文不显示，请重新设置字体颜色！", L"设置", MB_OK | MB_ICONWARNING);
                        return 0;
                    }
                    if (st->tmp.numberColor == st->tmp.bgColor) {
                        MessageBoxW(hwnd, L"经文编号字体颜色设置与背景色相同，会导致经文编号不显示，请重新设置字体颜色！", L"设置", MB_OK | MB_ICONWARNING);
                        return 0;
                    }
                    if (st->tmp.titleColor == st->tmp.bgColor) {
                        MessageBoxW(hwnd, L"标题字体颜色设置与背景色相同，会导致标题不显示，请重新设置字体颜色！", L"设置", MB_OK | MB_ICONWARNING);
                        return 0;
                    }
                    st->tmp.topPercent = top;
                    st->tmp.bottomPercent = bottom;
                    st->tmp.newLineEachVerse = IsDlgButtonChecked(hwnd, IDS_NEWLINES) == BST_CHECKED;
                    st->tmp.printTitleAtTop = IsDlgButtonChecked(hwnd, IDS_TITLEATTOP) == BST_CHECKED;
                    st->tmp.printTitleAtBottom = IsDlgButtonChecked(hwnd, IDS_TITLEATBOTTOM) == BST_CHECKED;
                    st->tmp.printTitleAtTopAlways = IsDlgButtonChecked(hwnd, IDS_TITLEALWAYS) == BST_CHECKED;
                    {
                        auto ext = extensionMonitors();
                        int sel = static_cast<int>(SendMessageW(st->hMonitor, CB_GETCURSEL, 0, 0));
                        st->tmp.projectionScreen = ext.empty()
                            ? 0
                            : std::clamp(sel, 0, static_cast<int>(ext.size()));
                    }
                    st->ctx->settings = st->tmp;
                    st->ctx->settings.save(st->ctx->iniPath);
                    DestroyWindow(hwnd);
                    return 0;
                }
                case IDS_CANCEL:
                    DestroyWindow(hwnd);
                    return 0;
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_NCDESTROY:
            delete st;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int runApp(HINSTANCE hInst) {
    // 必须在创建任何窗口前启用：Per-Monitor V2，投影窗在任意缩放比例的显示器上都按物理像素输出
    enablePerMonitorDpiAwareness();
    GdiplusStartupInput gdiStart;
    ULONG_PTR gdiToken = 0;
    if (GdiplusStartup(&gdiToken, &gdiStart, nullptr) != Ok) {
        MessageBoxW(nullptr, L"GDI+ 初始化失败", L"错误", MB_OK | MB_ICONERROR);
        return 1;
    }

    AppContext ctx;
    ctx.hInst = hInst;
    ctx.iniPath = AppSettings::defaultIniPath();
    ctx.settings.load(ctx.iniPath);
    std::string err;
    if (!ctx.library.loadAll(exeDir(), &err)) {
        MessageBoxW(nullptr, utf8ToWide(err).c_str(), L"无法加载经文数据库", MB_OK | MB_ICONERROR);
        GdiplusShutdown(gdiToken);
        return 1;
    }
    int savedVersion = ctx.library.indexOfCode(wideToUtf8(ctx.settings.versionCode));
    ctx.versionIndex = savedVersion >= 0 ? savedVersion : 0;
    ctx.settings.versionCode = utf8ToWide(ctx.library.versions()[static_cast<size_t>(ctx.versionIndex)].code);

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"FreeWorshipMain";
    RegisterClassW(&wc);

    WNDCLASSW wcl = {0};
    wcl.lpfnWndProc = LiveWndProc;
    wcl.hInstance = hInst;
    wcl.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcl.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wcl.lpszClassName = L"FreeWorshipLive";
    RegisterClassW(&wcl);

    WNDCLASSW wcs = {0};
    wcs.lpfnWndProc = SettingsWndProc;
    wcs.hInstance = hInst;
    wcs.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wcs.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wcs.lpszClassName = L"FreeWorshipSettings";
    RegisterClassW(&wcs);

    // 主窗口初始尺寸按主屏 DPI 缩放，并限制在主屏工作区内（避免 150%/200% 缩放下超出屏幕）
    UINT initDpi = primaryDpi();
    int initW = MulDiv(1120, static_cast<int>(initDpi), 96);
    int initH = MulDiv(780, static_cast<int>(initDpi), 96);
    RECT workArea = {0, 0, 0, 0};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0)) {
        int waW = workArea.right - workArea.left;
        int waH = workArea.bottom - workArea.top;
        if (waW > 0) initW = std::min(initW, waW);
        if (waH > 0) initH = std::min(initH, waH);
    }
    HWND hwnd = CreateWindowExW(0, L"FreeWorshipMain", L"FreeWorship - 中文圣经投影 (C++)",
                                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                initW, initH, nullptr, nullptr, hInst, &ctx);
    if (!hwnd) {
        GdiplusShutdown(gdiToken);
        return 1;
    }
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        // 焦点在子控件（输入框、按钮、下拉框等）时也响应翻页/黑屏/投影等快捷键
        if (msg.message == WM_KEYDOWN && msg.hwnd != ctx.hwndMain && IsChild(ctx.hwndMain, msg.hwnd)) {
            if (handleShortcutKey(ctx, msg.hwnd, msg.wParam)) continue;
        }
        if (IsDialogMessageW(ctx.hwndMain, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    GdiplusShutdown(gdiToken);
    return static_cast<int>(msg.wParam);
}
