**中文** | [English](README.en.md)

# WpfLite

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows-0078D6.svg)](#)
[![C++](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](#)

**小型 C++ 声明式 UI 框架**：界面用 XML 描述，Direct2D 渲染 + DirectWrite 中文文本。
布局默认在构建期**编译进 exe**（双击就能跑，不依赖外部文件）；开发期加 `--layout=` 指向外部 XML，
改一个数字存盘，界面立刻跟着变。**核心库零第三方依赖**。

> ⚠️ **AI 生成声明**：本仓库代码由 AI 生成（AI-generated），未经人工逐行审查。
> 按 MIT 许可「按现状」（AS IS）提供，不对正确性、完整性或特定适用性作任何明示或暗示的担保，
> 使用者应自行评估并承担使用风险。详见 [免责声明](#免责声明)。

![参数配置面板示例](docs/screenshots/param-panel-dark.png)

---

## 项目概述

**是什么**：面向垂直领域的小型框架，为三类界面服务 —— **参数配置面板**、**数据仪表盘**、**图像标注工具**（另可支撑 1:1 复刻的聊天客户端界面）。
21 个控件文件 + 10 个容器 + 4 套主题 + 数据绑定 + 浮层通道 + 跨线程 Invoke + 图表控件族 + 变高虚拟化列表。

**不是什么**：不做可视化设计器、不自研渲染管线（直接用 Direct2D）、不做跨平台（`Painter` 接口已留）。

**关键取舍**：布局默认编译进 exe，因为"程序必须依赖一个 xml 才能启动"是部署负担。
内置布局 = 出厂状态；`--layout=` = 开发期编辑模式。

---

## 特性概览

| 模块 | 说明 |
|---|---|
| 元对象 | `TypeInfo` / `PropertyMeta` / 类型擦除 `Value` / `WP_PROP` 宏 / 属性失效路由（`src/meta/`） |
| 元素与布局 | Measure/Arrange 两趟、脏标记传播、命中测试、`topLayer` 浮层通道（`src/ui/element.*`） |
| 窗口与应用 | `wp::Window`（Show/ShowDialog/Close/Owner/DataContext）+ `wp::Application`（Run/ShutdownMode）+ `Application::BeginInvoke` 跨线程刷 UI；**无边框窗口**（`Frameless` 自绘标题栏、`dragWindow` 拖动区、`WM_NCHITTEST` 边缘缩放、`Minimize`/`Maximize`/`Close`、Win11 圆角）（`src/platform/win32/`） |
| 绘制与文本 | `Painter` 纯虚接口 + Direct2D 实现；`ITextEngine` + DirectWrite 实现；`Painter::PushRoundedClip`（D2D 图层圆角裁剪，层内文本自动切 GRAYSCALE）；WIC 图像解码 `DecodeImageFile` / `DecodeImageBase64` / `ClipboardGetImage`（`src/paint/`、`src/core/image_codec.*`） |
| XML 与热重载 | 自研 minixml（带行号错误定位）+ DOM→对象树 + mtime 轮询热重载（`src/markup/`） |
| 控件 | `Button` / `ToggleButton` / `CheckBox` / `RadioGroup` / `ComboBox` / `TextBlock` / `TextBox`（多行 / 只读 / 密码 `password` / Ctrl+Enter 提交）/ `Slider` / `ListBox` / `VirtualListView`（变高虚拟化，项模板 + 模板选择器 + 语义锚定）/ `DataGrid`（可编辑）/ `DatePicker` / `LogView` / `Separator` / `ImageView`（`stretch` 模式）/ `RoiImageBox` / `PointCloudView` / `ContextMenu`（分隔线/禁用/勾选）/ `Tooltip`（自动换行 + 最大宽度）；图表族 `LineChart`（含 SPC 参考线）/ `BarChart` / `Gauge` / `StatCard` / `StatusLight` / `ProgressRing`（`src/ui/controls/`） |
| 容器 | `VStack` / `HStack` / `WrapPanel` / `Grid` / `Border`（圆角描边 + 子内容圆角裁切）/ `Expander`（可折叠）/ `GroupBox` / `ScrollViewer` / `Splitter` / `ModalOverlay`（`src/ui/containers/`） |
| 主题 | 19 个语义令牌 + 4 套配色（`macos-light` / `dark` / `csharp-default` / `vscode-dark`），F2 循环切换 |
| 数据绑定 | `{Binding Path=x, Mode=TwoWay}`：多级路径 / Converter / UpdateSourceTrigger / 命令 / 错误流 / 集合绑定（`ObservableList`） |

---

## 快速开始

前提：**Visual Studio 2022**（C++ 桌面开发工作负载）+ **CMake ≥ 3.20**。
不需要 vcpkg、不需要 submodule、不需要联网。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

产物在 `build\bin\Release\`（`param_panel.exe` 约 230KB，无第三方 DLL）。

```powershell
.\build\bin\Release\param_panel.exe                            # 内置布局
.\build\bin\Release\param_panel.exe --layout=.\apps\param-panel\layout.xml   # 热重载
.\build\bin\Release\param_panel.exe --theme=vscode-dark        # 指定主题
```

**开发期一律用 `--layout=<源目录路径>`**，不要改 `build/bin/Release/` 下的副本 ——
两份文件各自演化必然漂移。

热重载：改 XML 存盘，0.2 秒内界面刷新。改坏了不崩 —— 旧界面保留，标题栏显示
`XML 错误: 第 N 行：原因`。

---

## 写一个面板

标签名对应 `RegisterBuiltinTypes()` 注册的类型，属性名对应 `WP_PROP`（大小写不敏感）：

```xml
<Window title="我的面板" width="560" height="420">
  <VStack padding="24" spacing="14">
    <GroupBox caption="图像">
      <Slider caption="曝光补偿" unit="EV" minimum="-3" maximum="3" step="0.1" value="0"/>
      <CheckBox caption="启用降噪" checked="true"/>
      <ComboBox caption="输出格式" items="JPEG,PNG,TIFF" selectedIndex="0"/>
    </GroupBox>
  </VStack>
</Window>
```

通用属性：`id` `width` `height` `visible`。

---

## 示例程序（18 个）

| 程序 | 演示内容 |
|---|---|
| `param_panel.exe` | 参数面板：属性 / 布局 / 渲染 / 热重载 / 主题切换 |
| `binding_demo.exe` | MVVM 双向绑定：滑块 / 勾选 / 分段 / 文本框 |
| `nav_demo.exe` | 左栏导航（ListBox）+ 可滚动参数栏（ScrollViewer） |
| `multi_window_demo.exe` | 多窗口 / 模态对话框：WPF 语义的 `Window` + `Application` |
| `widget_ext_demo.exe` | 扩展控件：`LogView` / `ListBox` 横向 / 按钮态 / `TextBlock` 对齐 / 文本截断 |
| `file_dialog_demo.exe` | 系统对话框 + 拖放 + `StrokeRect` + `DrawBgra` 叠加层 |
| `multiline_test.exe` | 排版回归：多行 `TextBlock` / `TextBox` 宽度语义 / 字形与字号可见性对照 |
| `dashboard_demo.exe` | 仪表盘控件族：指标卡片 / 状态灯 / 环形仪表 / 折线图（含参考线）/ 柱状图 |
| `perf_demo.exe` | 虚拟化列表：1000 / 10000 行只画可视区（日志 `[perf]` 可查） |
| `theme_demo.exe` | 样式系统 + 外部主题文件热重载 + Transition 过渡 |
| `reload_demo.exe` | 局部重建热重载：改 XML 后选中项/滚动位置/输入内容都保留 |
| `polish_demo.exe` | Tooltip 悬停提示 + 模态遮罩 + 卡片投影（`DrawShadow` 三档对比） |
| `data_demo.exe` | 集合绑定闭环：可编辑 `DataGrid`（双击改单元格 → 同源表格/列表联动） |
| `grid_demo.exe` | Grid 行列布局 + 跨行跨列 |
| `p5_demo.exe` | 绑定完善：多级路径 / Converter / 命令 / 错误流 |
| `invoke_demo.exe` | 跨线程 `Application::BeginInvoke`：后台刷 UI / 长任务不卡界面 / 100 任务高频派发 |
| `pointcloud_demo.exe` | 点云显示：`PointCloudView` 轨道相机 / 左键旋转 / 右键平移 / 滚轮缩放 / 逐点颜色（软件投影 + z-buffer 光栅化） |
| `chatkit_demo.exe` | ChatKit 能力验证：无边框窗口自绘标题栏 + 多行/只读/密码输入框 + `Expander` + 变高虚拟化列表 `VirtualListView`（3000 条、项模板选择器、项内 Expander 撑高回写、锚定）+ WIC 图像解码 + 圆角裁切 + 长 Tooltip 换行 + 菜单 |

> 全部 demo 支持 `--theme=<名字>` 一键切主题（深色场景验证：`dashboard_demo.exe --theme=vscode-dark`）。
> 输出目录里**只有 exe，没有 xml** —— 布局已编译进 exe。

---

## 主题

同一套 XML，四套配色（`--theme=` 或运行时 F2 循环，或 XML 里 `<Window theme="...">`）。
控件配色来自语义令牌，XML 里写具体色值等于主动放弃跟随主题（写了就优先）。

| 浅色（macos-light） | 深色（dark） |
|---|---|
| ![](docs/screenshots/theme-macos-light.png) | ![](docs/screenshots/theme-dark.png) |

| 下拉浮层 | 高 DPI（150%） |
|---|---|
| ![](docs/screenshots/param-panel-dropdown.png) | ![](docs/screenshots/param-panel-150dpi.png) |

---

## 诊断

问题日志在 `%TEMP%\wpflite.log`（含布局树坐标 dump 与点击命中测试记录）：

```powershell
Get-Content "$env:TEMP\wpflite.log" -Encoding UTF8
```

高 DPI 验证：`$env:WP_DESIGN_DPI = "144"` 后启动，按 150% 物理尺寸渲染（矢量重栅格化，非位图拉伸）。

---

## 相关仓库

| 仓库 | 说明 |
|---|---|
| **wplite**（本仓库） | 核心 UI 框架。零第三方依赖 |
| **wplite_opencv** | 图像 / 视觉扩展：`cv::Mat` ↔ BGRA、图像 IO、卡尺/抓边/抓圆 等视觉测量算法 + `image_demo` / `vision_demo`。依赖本仓库 + OpenCV |

---

## 目录结构

```
src/            框架源码（core / meta / theme / paint / markup / ui / platform）
include/        公共头 wplite/wplite.h
apps/           18 个示例程序（每个一个目录，含 layout.xml）
cmake/          布局内嵌脚本
tools/          辅助脚本
docs/screenshots/  README 截图
```

---

## 第三方与许可

- 本仓库代码采用 **MIT 许可**，见 [LICENSE](LICENSE)。
- 第三方组件与架构参考见 [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)。

## 免责声明

本项目代码由 AI 生成（AI-generated），未经人工逐行审查。
本项目按 MIT 许可「按现状」（AS IS）提供，不对正确性、完整性或特定适用性作任何明示或暗示的担保。
使用本项目所产生的一切后果由使用者自行承担。
