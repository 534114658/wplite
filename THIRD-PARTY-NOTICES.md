# 第三方声明 / THIRD-PARTY NOTICES

本项目（WpfLite）的**全部源码为原创实现**，未复制任何第三方项目的源代码。
下列条目分为三类：① 编译期依赖，② 与操作系统绑定的系统组件，③ 仅作架构参考的项目。

---

## ① 编译期第三方代码依赖

**无。**

本项目不链接、不包含任何第三方开源库源码或二进制：

- 没有 vcpkg / git submodule / 包管理器依赖
- XML 解析使用自研的 `src/markup/minixml.*`（约 300 行，覆盖本项目所需的 XML 子集）
- 构建只依赖 Windows SDK 提供的系统库（见下）

> 曾评估但最终**未采用**：
> - **pugixml**（MIT）—— 需求只需 XML 子集，自研可省掉一个依赖并自带行号错误定位
> - **Dear ImGui**（MIT）—— 本项目采用"保留模式元素树 + 即时模式绘制"，不需要 ImGui 的状态管理
> - **RTTR**（MIT）—— 元对象层只需约 60 行宏，引入完整 RTTR 会显著增加编译时间
> - **Skia**（BSD-3-Clause）—— Windows 上 Direct2D 已满足需求且无需分发二进制；`Painter` 接口已为其预留

## ② 系统组件（OS 提供，非"代码复用"）

| 组件 | 提供方 | 说明 |
|---|---|---|
| Direct2D / DirectWrite / DXGI | Microsoft Windows SDK | 通过公开 COM 接口调用，随 Windows 分发 |
| Win32 API（user32 / gdi32 / shell32） | Microsoft Windows SDK | 窗口、消息循环、DPI |
| Microsoft YaHei UI / Segoe UI | Microsoft Windows | 运行时按名称请求的系统字体，未打包字体文件 |

## ③ 架构参考（MIT 许可，仅参考设计，未复制代码）

以下项目用于**阅读架构与算法**，本项目以 C++ 重新实现其设计思想。
两者均为 MIT 许可，即便复制代码亦被允许（需保留版权声明）；本项目选择不复制，仅作说明。

### Avalonia — MIT
- 仓库：https://github.com/AvaloniaUI/Avalonia
- 版权：Copyright (c) .NET Foundation and Contributors
- 参考内容：属性系统（`AvaloniaProperty` / `PropertyStore` 的分级值存储）、
  布局契约（`Layoutable` 的 Measure/Arrange）、样式选择器、绑定路径表达式、Skia 后端结构
- 许可全文：https://github.com/AvaloniaUI/Avalonia/blob/master/licence.md

### .NET WPF — MIT
- 仓库：https://github.com/dotnet/wpf
- 版权：Copyright (c) .NET Foundation and Contributors
- 参考内容：依赖属性的值来源优先级链（11 级 `BaseValueSource`，本项目裁剪为 4 级）、
  `FrameworkElement` 的失效队列、`BindingExpression` 语义、`Geometry/Brush/Pen` 的对象模型
- 许可全文：https://github.com/dotnet/wpf/blob/main/LICENSE.TXT

---

## 本项目代码的使用

本仓库以 [MIT 许可](LICENSE) 发布。上面列出的第三方项目版权归各自作者所有。
本仓库代码由 AI 生成（AI-generated），详见 README 顶部的免责声明。
若未来引入任何第三方库，必须在此文件追加条目（名称、版本、许可、用途、许可全文链接）。
