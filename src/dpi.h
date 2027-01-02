#pragma once

#include <windows.h>

// 启用 Per-Monitor V2 DPI 感知（动态加载 API，兼容 Windows 10 早期版本）。
// 关键作用：当主屏与投影仪/电视的缩放比例不同（如笔记本 150% + 1080p 投影 100%，
// 或 4K 电视 300%）时，系统不会再对投影窗口做位图拉伸，窗口坐标和绘制内容
// 都直接使用物理像素，4K / 2K / 1080p / 1024x768 都能按真实分辨率渲染。
void enablePerMonitorDpiAwareness();

// 窗口所在显示器的 DPI（96 = 100%）；失败时回退到系统 DPI。
UINT windowDpi(HWND hwnd);

// 主屏（系统）DPI，用于创建主窗口前计算初始窗口大小。
UINT primaryDpi();

// 指定显示器的 DPI；失败时回退 96。
UINT monitorDpi(HMONITOR hm);
