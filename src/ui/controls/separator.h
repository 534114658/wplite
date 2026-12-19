// 1px 分隔线
#pragma once

#include "ui/element.h"

namespace wp {

class Separator : public Element {
public:
    Color color = theme::Tok(ThemeToken::CardBorder);

    void Render(Painter& p) override;
    WP_OBJECT_BODY(Separator)

protected:
    Size MeasureOverride(Size available) override;
};

} // namespace wp
