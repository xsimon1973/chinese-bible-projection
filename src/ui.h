#pragma once

#include <string>
#include <vector>
#include <windows.h>

#include "bible_data.h"
#include "render.h"
#include "settings.h"

enum NavAction {
    NAV_NEXT_LINE = 1,
    NAV_PREV_LINE,
    NAV_NEXT_SCREEN,
    NAV_PREV_SCREEN,
    NAV_BEGIN,
    NAV_END
};

struct AppContext {
    BibleLibrary library;
    int versionIndex = 0;
    AppSettings settings;
    std::wstring iniPath;
    HINSTANCE hInst = nullptr;
    HWND hwndMain = nullptr;
    HWND hwndLive = nullptr;
    HFONT uiFont = nullptr;
    UINT uiDpi = 96;  // 主窗口所在显示器的 DPI（96=100%），用于主界面控件缩放

    const BibleDatabase& db() const {
        return library.dbs().at(static_cast<size_t>(versionIndex));
    }

    std::vector<Verse> queryVerses;
    std::wstring queryTitle;
    int startLine = 0;
    ProjectionLayout previewLayout;
    ProjectionLayout liveLayout;

    std::vector<std::wstring> history;
    bool blank = false;
    bool live = false;
    bool suppressNotify = false;
    int selectedBookId = -1;
    RECT previewRect = {0, 0, 0, 0};
};

int runApp(HINSTANCE hInst);
