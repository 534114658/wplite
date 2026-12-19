// 顶层内容宿主：填背景，子元素铺满客户区。
//
// 对应 XML 里的 <Window> 根标签（标签名保持不变），但 C++ 类名叫 RootView——
// 因为 `wp::Window` 这个名字留给了 OS 窗口对象（platform/win32/window.h），
// 与 C# WPF 的 Window 语义对齐（那里 Window 既是内容容器又是 OS 窗口）。
#pragma once

#include "ui/element.h"

#include <string>

namespace wp {

class RootView : public Element {
public:
    std::string title = "WpfLite";
    Color background = theme::Tok(ThemeToken::WindowBg);

    void Render(Painter& p) override;
    WP_OBJECT_BODY(RootView)

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;
};

} // namespace wp
