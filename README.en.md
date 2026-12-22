[中文](README.md) | **English**

# WpfLite

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Platform-Windows-0078D6.svg)](#)
[![C++](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](#)

A **small C++ declarative UI framework**: layouts are described in XML, rendered with Direct2D and
text via DirectWrite. The layout is **compiled into the exe at build time** (double-click and run, no
external files); during development pass `--layout=` to point at an external XML and the UI updates the
moment you save. **The core library has zero third-party dependencies.**

> ⚠️ **AI-generated notice**: the code in this repository is AI-generated and has not been reviewed
> line by line by humans. It is provided "AS IS" under the MIT License, without warranty of any kind,
> express or implied, including but not limited to correctness, completeness, or fitness for a
> particular purpose. Use at your own risk. See [Disclaimer](#disclaimer).

![Parameter panel example](docs/screenshots/param-panel-dark.png)

---

## Overview

**What it is**: a small, vertically focused framework for three kinds of UI — **parameter panels**,
**data dashboards**, and **image annotation tools** (it can also back a 1:1 clone of a chat-client shell).
21 control files + 10 containers + 4 themes + data binding + overlay channel + cross-thread invoke +
a chart control family + a variable-height virtualized list.

**What it is not**: no visual designer, no custom render pipeline (uses Direct2D directly), no
cross-platform implementation (the `Painter` interface leaves the door open).

**Key trade-off**: layouts are compiled into the exe by default, because "the app requires an xml file
to start" is a deployment burden. Built-in layout = shipping state; `--layout=` = editing mode during
development.

---

## Features

| Module | Description |
|---|---|
| Meta object | `TypeInfo` / `PropertyMeta` / type-erased `Value` / `WP_PROP` macros / property invalidation routing (`src/meta/`) |
| Element & layout | Measure/Arrange passes, dirty-flag propagation, hit testing, `topLayer` overlay channel (`src/ui/element.*`) |
| Window & app | `wp::Window` (Show/ShowDialog/Close/Owner/DataContext) + `wp::Application` (Run/ShutdownMode) + `Application::BeginInvoke` for cross-thread UI updates; **frameless windows** (`Frameless` custom title bar, `dragWindow` drag region, `WM_NCHITTEST` edge resize, `Minimize`/`Maximize`/`Close`, Win11 corners) (`src/platform/win32/`) |
| Paint & text | `Painter` pure-virtual interface + Direct2D implementation; `ITextEngine` + DirectWrite implementation; `Painter::PushRoundedClip` (D2D layer rounded clip, text inside layers switches to GRAYSCALE); WIC image decode `DecodeImageFile` / `DecodeImageBase64` / `ClipboardGetImage` (`src/paint/`, `src/core/image_codec.*`) |
| XML & hot reload | Hand-rolled minixml (line-numbered errors) → DOM → object tree; mtime polling for hot reload (`src/markup/`) |
| Controls | `Button` / `ToggleButton` / `CheckBox` / `RadioGroup` / `ComboBox` / `TextBlock` / `TextBox` (multiline / read-only / `password` / Ctrl+Enter submit) / `Slider` / `ListBox` / `VirtualListView` (variable-height virtualization, item templates + template selector + semantic anchoring) / `DataGrid` (editable) / `DatePicker` / `LogView` / `Separator` / `ImageView` (`stretch` modes) / `RoiImageBox` / `PointCloudView` / `ContextMenu` (separators / disabled / checked) / `Tooltip` (auto wrap + max width); charts: `LineChart` (with SPC reference lines) / `BarChart` / `Gauge` / `StatCard` / `StatusLight` / `ProgressRing` (`src/ui/controls/`) |
| Containers | `VStack` / `HStack` / `WrapPanel` / `Grid` / `Border` (rounded stroke + rounded child clipping) / `Expander` / `GroupBox` / `ScrollViewer` / `Splitter` / `ModalOverlay` (`src/ui/containers/`) |
| Themes | 19 semantic tokens + 4 palettes (`macos-light` / `dark` / `csharp-default` / `vscode-dark`); press F2 to cycle |
| Data binding | `{Binding Path=x, Mode=TwoWay}`: multi-level paths / Converter / UpdateSourceTrigger / commands / error flow / collection binding (`ObservableList`) |

---

## Quick start

Requirements: **Visual Studio 2022** (Desktop development with C++) + **CMake ≥ 3.20**.
No vcpkg, no submodules, no network access needed.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Output goes to `build\bin\Release\` (`param_panel.exe` is ~230 KB, no third-party DLLs).

```powershell
.\build\bin\Release\param_panel.exe                            # built-in layout
.\build\bin\Release\param_panel.exe --layout=.\apps\param-panel\layout.xml   # hot reload
.\build\bin\Release\param_panel.exe --theme=vscode-dark        # pick a theme
```

**During development always use `--layout=<source path>`** rather than editing the copy under
`build/bin/Release/` — two copies inevitably drift apart.

Hot reload: save the XML, the UI refreshes within 0.2 s. Broken XML does not crash: the old UI stays
and the title bar shows `XML 错误: 第 N 行：原因` (XML error at line N: reason).

---

## Write a panel

Tag names map to the types registered by `RegisterBuiltinTypes()`; attribute names map to `WP_PROP`
(case-insensitive):

```xml
<Window title="My panel" width="560" height="420">
  <VStack padding="24" spacing="14">
    <GroupBox caption="Image">
      <Slider caption="Exposure" unit="EV" minimum="-3" maximum="3" step="0.1" value="0"/>
      <CheckBox caption="Enable denoise" checked="true"/>
      <ComboBox caption="Format" items="JPEG,PNG,TIFF" selectedIndex="0"/>
    </GroupBox>
  </VStack>
</Window>
```

Common attributes: `id` `width` `height` `visible`.

---

## Demo programs (18)

| Program | What it shows |
|---|---|
| `param_panel.exe` | Parameter panel: properties / layout / rendering / hot reload / theme switching |
| `binding_demo.exe` | MVVM two-way binding: slider / checkbox / segmented / text box |
| `nav_demo.exe` | Side navigation (ListBox) + scrollable parameter pane (ScrollViewer) |
| `multi_window_demo.exe` | Multi-window / modal dialogs: WPF-style `Window` + `Application` |
| `widget_ext_demo.exe` | Extra widgets: `LogView`, horizontal `ListBox`, text buttons, `TextBlock` alignment, text trimming |
| `file_dialog_demo.exe` | System dialogs + drag & drop + `StrokeRect` / `DrawBgra` overlays |
| `multiline_test.exe` | Typography regression: multiline `TextBlock`, `TextBox` width semantics, glyph/size visibility |
| `dashboard_demo.exe` | Dashboard widgets: stat cards / status lights / gauges / line chart (with reference lines) / bar chart |
| `perf_demo.exe` | Virtualized list: 1000 / 10000 rows, only the visible range is drawn (see `[perf]` log) |
| `theme_demo.exe` | Style system + external theme file hot reload + Transition |
| `reload_demo.exe` | Partial-rebuild hot reload: selection / scroll / text input survive an XML edit |
| `polish_demo.exe` | Tooltip + modal mask + card shadow (`DrawShadow` three levels) |
| `data_demo.exe` | Collection binding loop: editable `DataGrid` (double-click a cell → linked views update) |
| `grid_demo.exe` | Grid layout + row/column spans |
| `p5_demo.exe` | Binding depth: multi-level paths / Converter / commands / error flow |
| `invoke_demo.exe` | Cross-thread `Application::BeginInvoke`: background UI updates / long task keeps UI responsive / 100-task burst |
| `pointcloud_demo.exe` | Point cloud display: `PointCloudView` orbit camera / left-drag rotate / right-drag pan / wheel zoom / per-point colors (software projection + z-buffer raster) |
| `chatkit_demo.exe` | ChatKit feature check: frameless window with custom title bar, multiline / read-only / password TextBox, `Expander`, variable-height `VirtualListView` (3000 items, template selector, in-item Expander height write-back, anchoring), WIC image decode, rounded clipping, wrapped Tooltip, ContextMenu |

> All demos accept `--theme=<name>` (dark check: `dashboard_demo.exe --theme=vscode-dark`).
> The output directory contains **only exes, no xml** — layouts are compiled into the exe.

---

## Themes

One XML, four palettes (`--theme=`, press F2 at runtime, or `<Window theme="...">` in XML).
Colors come from semantic tokens; writing a literal color in XML opts out of theme following (explicit
wins).

| Light (macos-light) | Dark (dark) |
|---|---|
| ![](docs/screenshots/theme-macos-light.png) | ![](docs/screenshots/theme-dark.png) |

| Dropdown overlay | High DPI (150%) |
|---|---|
| ![](docs/screenshots/param-panel-dropdown.png) | ![](docs/screenshots/param-panel-150dpi.png) |

---

## Diagnostics

Logs go to `%TEMP%\wpflite.log` (layout-tree coordinate dump and hit-test records):

```powershell
Get-Content "$env:TEMP\wpflite.log" -Encoding UTF8
```

High-DPI check: `$env:WP_DESIGN_DPI = "144"` then start — rendered at 150% physical size (vector
re-rasterization, not bitmap stretching).

---

## Related repository

| Repository | Description |
|---|---|
| **wplite** (this repo) | Core UI framework. Zero third-party dependencies |
| **wplite_opencv** | Image / vision extension: `cv::Mat` ↔ BGRA, image IO, caliper/edge/circle measurement algorithms + `image_demo` / `vision_demo`. Depends on this repo + OpenCV |

---

## Layout

```
src/            framework source (core / meta / theme / paint / markup / ui / platform)
include/        public header wplite/wplite.h
apps/           18 demo programs (one directory each, with layout.xml)
cmake/          layout embedding script
tools/          helper scripts
docs/screenshots/  README screenshots
```

---

## License

This repository is released under the **MIT License** — see [LICENSE](LICENSE).
Third-party notices and design references: [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

## Disclaimer

The code in this repository is AI-generated and has not been reviewed line by line by humans.
It is provided "AS IS" under the MIT License, without warranty of any kind, express or implied.
You assume all risk for any consequences of using this project.
