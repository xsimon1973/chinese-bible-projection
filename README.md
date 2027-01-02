# 中文圣经投影（C++ 重构版）

一个面向教堂/团契现场投影的 Windows 桌面小工具：输入经文索引，**实时预览**，一键投到**扩展屏**，主屏可以继续输入和翻页，投影窗不抢焦点。

本项目是经典软件 **FreeWorship（中文圣经投影）** 的纯 C++ 重写版：不依赖 .NET，不依赖任何第三方库，单个 exe + 经文数据库即可运行。

[![Platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-0078D6)](#)
[![Language](https://img.shields.io/badge/language-C%2B%2B17-00599C)](#)
[![Dependencies](https://img.shields.io/badge/dependencies-none-brightgreen)](#)
[![License](https://img.shields.io/badge/license-MIT-blue)](#license)

![界面截图](docs/screenshot.png)

## 功能特性

- **实时预览**：在顶部输入框键入经文索引（如 `约翰福音 3:16-21`），下方预览区立即显示排版结果，无需回车。
- **逐行 / 逐屏投影**：按行滚动，长经文自动换行；中文逐字断行、英文按词断行。
- **扩展屏投影**：投影画面**只输出到 Windows「扩展」显示模式下的扩展屏**（非主屏）；支持多块扩展屏选择，支持热插拔/切换显示模式后自动重新定位。
- **不抢焦点**：投影窗使用 `WS_EX_NOACTIVATE`，操作时焦点始终留在主屏，主屏可继续输入、翻页。
- **黑屏**：一键切换黑屏，适合祷告或切换内容的间隙。
- **多版本圣经**：内置 6 个公有领域译本（和合本、世界中文圣经、和合本新标点、KJV、WEB、ASV），顶部下拉框即时切换，并记住上次选择。
- **书卷 / 历史记录**：左侧书卷列表单击切换，历史记录单击回看。
- **丰富的设置**：字体、字号、粗体、颜色、上下边距、每节换行、标题显示方式，设置窗内实时预览。
- **零依赖**：纯 Win32 + GDI+，自实现只读 SQLite3 B-Tree 解析器，直接读取 `.db` 经文库。
- **适配各种分辨率与缩放**：Per-Monitor V2 DPI 感知，投影画面按扩展屏真实物理像素渲染；按屏幕高度等比缩放，1080p / 2K / 4K 投影仪或电视、1024x768 等老投影仪都能正常排版。主屏与投影屏的 Windows 缩放比例不同（例如笔记本 150% + 投影仪 100%）时，投影窗口不会再被系统拉伸或裁切。主屏预览会跟随目标扩展屏的宽高比（16:9 / 16:10 / 4:3 等）。

## 下载

到 [Releases](../../releases) 下载 `chinese-bible-projection-win64.zip`，解压后直接运行 `中文圣经投影.exe`（压缩包内已包含 `cuvs.db` 与 `versions/extra.db`，exe 已静态链接运行库，无需安装 MSYS2 或 .NET）。

> 需要 Windows 10/11 64 位。首次运行会在程序目录生成 `settings.ini` 保存个人设置。

## 使用说明

### 经文索引格式

```
<书名> <章>:<起始节>-<结束节>
<书名> <章> <起始节> <结束节>
```

- 书名支持：中文全名、中文简称、中文拼音全名、拼音简称、英文全名、英文简称。
- 全角数字、全角冒号、破折号会自动转成半角。
- 示例：`约翰福音 3:16-21`、`约 3 16 21`、`john 3:16-21`、`yhfy 3:16-21`。

### 快捷键

| 按键 | 功能 | 按键 | 功能 |
|---|---|---|---|
| `F5` / `↓` / `空格` | 下一行 | `F6` / `↑` / `退格` | 上一行 |
| `F7` / `PageDown` | 下一屏 | `F8` / `PageUp` | 上一屏 |
| `F9` / `End` | 跳到末尾 | `F10` / `Home` | 跳到开头 |
| `B` | 黑屏切换 | `L` | 投影开关 |
| `F1` | 帮助 | `Esc` | 关闭投影 |

焦点在输入框、按钮或下拉框时，翻页/黑屏/投影快捷键同样生效；在输入框里打字不会误触发。

### 投影到扩展屏

1. 用 HDMI / VGA / 无线投屏连接投影仪或第二块屏幕。
2. 按 `Win + P`，选择 **「扩展」**（不要选「复制」）。
3. 确认扩展屏显示的是独立桌面（可以把鼠标拖到另一块屏幕）。
4. 回到程序按 `L` 或勾选「投影」。

程序**不会**把投影画面显示到主屏；若未检测到扩展屏，按 `L` 会提示先切换到「扩展」模式。主窗左下角的「扩展屏:自动 / 扩展屏:N / 无扩展屏」按钮可在多块扩展屏之间循环切换，设置窗口里也可以指定具体屏幕。

> 若投影仪/电视画面四周被切掉一圈（老电视常见的过扫描 overscan），可在「设置」里适当增大「顶部留空」或「底部留空」比例；程序本身按扩展屏分辨率全屏输出，不会受主屏分辨率或缩放比例影响。

### 内置圣经版本

| 版本 | 语言 | 范围 | 授权 | 来源 |
|---|---|---|---|---|
| 和合本（CUVS，`cuvs.db`） | 中文 | 全本 66 卷 | 公有领域 | 原 FreeWorship 自带 |
| 世界中文圣经（WCB） | 中文 | 全本 66 卷 | 公有领域 | [eBible.org cmnswcb](https://ebible.org/details.php?id=cmnswcb) |
| 和合本·新标点（CUNPS） | 中文 | 全本 66 卷 | 公有领域 | [eBible.org cmn-cu89s](https://ebible.org/details.php?id=cmn-cu89s) |
| KJV（英王钦定本） | 英文 | 全本 66 卷 | 公有领域（英国以外） | [eBible.org eng-kjv](https://ebible.org/details.php?id=eng-kjv) |
| WEB（世界英语圣经） | 英文 | 全本 66 卷 | 公有领域 | [eBible.org eng-web](https://ebible.org/details.php?id=eng-web) |
| ASV（美国标准版 1901） | 英文 | 全本 66 卷 | 公有领域 | [eBible.org eng-asv](https://ebible.org/details.php?id=eng-asv) |

现代译本（新译本、思高本、现代中文译本、和合本修订版、NIV、ESV、NASB 等）受版权保护，**未随程序分发**。如果你合法拥有这些译本的文本，可按 [`versions/README.txt`](versions/README.txt) 的格式自行制作 `.db` 文件放入 `versions/` 目录，程序启动时会自动加载。

## 编译

### 环境

- Windows 10/11 x64
- GCC / MinGW-w64（推荐 [w64devkit](https://github.com/skeeto/w64devkit)，解压即用）

### 方式一：命令行

把 `w64devkit\bin` 加入 `PATH`，然后在项目目录执行：

```bat
build.bat
```

或使用 `make`：

```sh
make
```

编译产物为项目根目录下的 `中文圣经投影.exe`。

### 方式二：VS Code

用 VS Code 打开项目目录，`Ctrl+Shift+B` 运行默认编译任务；`F5` 使用 GDB 调试。
`.vscode/` 中的编译器路径默认按 `C:/w64devkit/bin/` 配置，如安装位置不同请自行修改。

### 方式三：GitHub Actions

推送到 `main` 分支或提交 Pull Request 时自动编译并上传产物；推送 `v*` 标签时自动创建 Release 并附上可运行的压缩包。见 [`.github/workflows/build.yml`](.github/workflows/build.yml)。

## 目录结构

```
.
├── src/
│   ├── main.cpp            程序入口（WinMain）
│   ├── ui.h / ui.cpp       主窗口、预览/投影绘制、设置窗口、交互逻辑
│   ├── render.h / render.cpp  经文排版（中英文断行、行/屏滚动计算）
│   ├── bible_data.h / .cpp 书卷匹配、经文索引解析、多版本管理
│   ├── sqlite_reader.h / .cpp  自实现只读 SQLite3 B-Tree 读取器
│   ├── settings.h / .cpp   settings.ini 读写（UTF-8）
│   ├── dpi.h / dpi.cpp     Per-Monitor V2 DPI 感知与 DPI 查询（适配多屏不同缩放比例）
│   ├── monitor_select.h    扩展屏（非主屏）选择逻辑
│   └── utf8.h              UTF-8 / UTF-16 转换与全角规范化
├── versions/
│   ├── extra.db            额外圣经译本数据库（WCB / CUNPS / KJV / WEB / ASV）
│   └── README.txt          版本数据库格式说明
├── cuvs.db                 和合本经文数据库（原 FreeWorship 自带）
├── docs/screenshot.png     界面截图
├── .github/workflows/      GitHub Actions 自动编译与发布
├── .vscode/                VS Code 编译 / 调试配置
├── Makefile / build.bat    编译脚本
└── LICENSE                 MIT
```

## 数据文件说明

- `cuvs.db`：SQLite 3 数据库，`book` 表 66 卷（中英文名、简称、拼音），`verse` 表 31100 节和合本文本。
- `versions/extra.db`：结构相同，额外带 `version` 表（`code, name, license, lang`），`verse.version` 区分译本。
- 程序使用自实现的只读 SQLite 解析器，**不依赖 SQLite 动态库**，也不需要安装任何运行库。

## 版权与数据来源

- **程序代码**：MIT License，见 [LICENSE](LICENSE)。
- **经文数据**：均为公有领域文本，来源 [eBible.org](https://ebible.org/)；各版本授权与来源详见上表及 [`versions/README.txt`](versions/README.txt)。`World English Bible` 是 eBible.org 的商标；KJV 在英国受王室版权保护，其他地区为公有领域。
- **原版软件**：本项目的界面布局与交互设计参考了 **FreeWorship（中文圣经投影）**（作者：小埋子，网站：www.xiaomaizi.net）。原版为 .NET WinForms 程序，本项目为从零开始的 C++ 重写，不包含原版程序代码。

## 致谢

- 感谢 FreeWorship 原作者提供的优秀投影工具与使用习惯参考。
- 感谢 [eBible.org](https://ebible.org/) 提供开放授权的圣经文本。
- 感谢 [w64devkit](https://github.com/skeeto/w64devkit) 提供便携的 Windows C++ 编译环境。

## 免责声明

本软件为免费开源软件，按「现状」提供，不附带任何明示或暗示的担保。经文文本请以正式出版的圣经为准。
