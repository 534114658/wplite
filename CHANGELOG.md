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
