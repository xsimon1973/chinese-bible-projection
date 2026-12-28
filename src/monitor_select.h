#pragma once

#include <algorithm>
#include <vector>
#include <windows.h>

struct MonitorInfo {
    RECT rc = {0, 0, 0, 0};
    bool primary = false;
};

// 从全部显示器中只挑选扩展屏（非主屏）。
// projectionScreen: 0=自动（第一个扩展屏），1..=第 n 个扩展屏；超出范围时回退到自动。
// 没有任何扩展屏时 ok=false 且返回空矩形——绝不回退到主屏。
inline RECT selectExtensionMonitorRect(const std::vector<MonitorInfo>& all,
                                       int projectionScreen, bool* ok = nullptr) {
    std::vector<const MonitorInfo*> ext;
    for (const auto& m : all) {
        if (!m.primary) ext.push_back(&m);
    }
    if (ext.empty()) {
        if (ok) *ok = false;
        RECT empty = {0, 0, 0, 0};
        return empty;
    }
    if (ok) *ok = true;
    int idx = 0;
    if (projectionScreen >= 1) {
        idx = std::min(projectionScreen - 1, static_cast<int>(ext.size()) - 1);
    }
    return ext[static_cast<size_t>(idx)]->rc;
}
