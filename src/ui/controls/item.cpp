#include "ui/controls/item.h"

namespace wp {

// Item 不参与布局与绘制，所以只有类型元信息（供 XML 标签解析和属性表使用）。
WP_TYPE_BEGIN(Item, "Item", Element)
    WP_PROP(ti, Item, "text", text, wp::Value::From(std::string()), wp::Prop_AffectsRender);
    WP_PROP(ti, Item, "icon", icon, wp::Value::From(std::string()), wp::Prop_AffectsRender);
WP_TYPE_END()

}  // namespace wp
