# Changelog

## v0.2.0

First public release.

**Framework**
- Meta object layer: `TypeInfo` / `PropertyMeta` / `Value`, `WP_PROP`, explicit-assignment tracking
- Element & layout: Measure/Arrange, Grid, VStack/HStack, WrapPanel, ScrollViewer, Splitter, ModalOverlay
- Win32 platform: `Application` (Run / ShutdownMode / `BeginInvoke`), `Window` (ShowDialog / Owner / DataContext)
- Paint: Direct2D backend behind a `Painter` interface; DirectWrite text with hit testing; `DrawShadow`
- XML markup: hand-rolled minixml + loader + hot reload (mtime polling, partial rebuild preserving state)
- Theme system: 19 semantic tokens, 4 built-in palettes, external theme file hot reload
- Binding: `{Binding ...}` (multi-level path / Converter / UpdateSourceTrigger / command / error flow)
- Controls: buttons, checkbox, radio, combo box, sliders, text, list box, editable DataGrid,
  DatePicker, LogView, Tooltip, ContextMenu, ImageView, RoiImageBox; chart family
  (LineChart with reference lines, BarChart, Gauge, StatCard, StatusLight, ProgressRing)
- `TextBlock` `textWrapping` / `textTrimming` (nowrap / ellipsis)

**Demos**: 16 sample apps (see README). All accept `--theme=<name>`.

## Unreleased

**New**
- `PointCloudView` control: orbit camera + software projection & z-buffer rasterization into a BGRA buffer
  (single `DrawBitmap` per frame), optional per-point colors, left-drag rotate / right-drag pan / wheel zoom
- `pointcloud_demo`: synthetic point cloud (helix + wave surface, 160k points) demo for `PointCloudView`
- `VirtualListView`: variable-height virtualized list (WPF ItemsControl + VirtualizingPanel analogue).
  Data-source callbacks (`itemCount` / `itemAt`), XML item templates + `itemTemplateSelector`, measured height
  table, anchor-based scroll preservation (`NotifyItemsChanged(prependedCount)`), viewport ± `cacheItems`
  realize / recycle, dragging scrollbar, `ScrollIntoView` / `ScrollToTop` / `ScrollToBottom` (bottom stick)
- `TextBox` multiline mode: `multiline`, `readOnly`, `password` (masked + no copy), auto-wrap, `maxHeight`
  with internal scrolling, `onSubmit` (Ctrl+Enter), per-line caret movement (up/down/Home/End), multiline
  selection rendering, IME caret tracking
- `Expander` container (header arrow, `expanded` binding, `onToggle`, content collapse) and `ToggleButton`
- `Border` container: rounded background + stroke, clips child content to rounded rect via
  `Painter::PushRoundedClip` (D2D layer). Text inside layers switches to GRAYSCALE antialias
  (ClearType glyphs are silently dropped inside a D2D layer — fixed and documented in painter.cpp)
- Frameless window support on `wp::Window`: `Frameless`, `ResizeBorder`, `CornerRadius`, `BeginDragMove()`,
  `Minimize()`, `Maximize()`, `Restore()`, `IsMaximizedWindow()`, `WM_NCCALCSIZE`/`WM_NCHITTEST` handling,
  XML attribute `dragWindow` for custom title bars; `AppOptions::frameless` / `cornerRadius`
- Image decoding via WIC: `DecodeImageFile`, `DecodeImageBase64` (data URL aware), `ClipboardGetImage`
  (CF_DIB / CF_DIBV5 with alpha fix); `ImageView` gains `stretch` modes (none/uniform/uniformToFill/fill)
  plus rounded corners
- `Tooltip`: auto-wrap to a max width (360 DIP), multi-line top alignment; `ContextMenu` structural
  upgrade: separators, disabled items, checked items
- `TextLayout` line metrics (`LineCount` / `LineTop` / `LineHeight`) and `PosOfIndex` (code point → x/y/line)
  in the DirectWrite engine, backing multiline caret & virtualization needs
- `chatkit_demo`: end-to-end demo wiring the above (frameless title bar, 3000-item variable-height list with
  template selector, sender append + Ctrl+Enter, in-item Expander height write-back, WIC image, tooltip, menu)
