// 复选框：点击整行切换
#pragma once

#include "ui/element.h"

#include <string>

namespace wp {

class CheckBox : public Element {
public:
    std::string caption;
    bool checked = false;
    Color checkedFill = theme::Tok(ThemeToken::Accent);

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(CheckBox)

protected:
    Size MeasureOverride(Size available) override;
};

} // namespace wp
