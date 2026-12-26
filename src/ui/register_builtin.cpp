#include "ui/register_builtin.h"

#include "core/base.h"
#include "core/base.h"
#include "ui/containers/border.h"
#include "ui/containers/expander.h"
#include "ui/containers/group_box.h"
#include "ui/containers/grid.h"
#include "ui/containers/hstack.h"
#include "ui/containers/modal_overlay.h"
#include "ui/containers/scroll_viewer.h"
#include "ui/containers/splitter.h"
#include "ui/containers/wrap_panel.h"
#include "ui/containers/vstack.h"
#include "ui/controls/button.h"
#include "ui/controls/toggle_button.h"
#include "meta/converter.h"
#include "ui/controls/chart.h"
#include "ui/controls/tooltip.h"
#include "ui/controls/virtual_list_view.h"
#include "ui/controls/check_box.h"
#include "ui/controls/combo_box.h"
#include "ui/controls/data_grid.h"
#include "ui/controls/date_picker.h"
#include "ui/controls/image_view.h"
#include "ui/controls/item.h"
#include "ui/controls/list_box.h"
#include "ui/controls/log_view.h"
#include "ui/controls/mesh_view.h"
#include "ui/controls/point_cloud_view.h"
#include "ui/controls/context_menu.h"
#include "ui/controls/roi_image_box.h"
#include "ui/controls/radio_group.h"
#include "ui/controls/separator.h"
#include "ui/controls/slider.h"
#include "ui/controls/text_block.h"
#include "ui/controls/text_box.h"
#include "ui/element.h"
#include "ui/root_view.h"

namespace wp {

void RegisterBuiltinTypes() {
    // Converter 是绑定管线的一部分，不是元素类型，但注册时机一样：
    // 必须在任何 XML 加载之前完成，否则第一个绑定就找不到转换器。
    RegisterBuiltinConverters();

    // 基类必须先于派生类注册（FindType 沿着父链查属性时依赖它）
    (void)Element::StaticType();
    (void)RootView::StaticType();
    (void)VStack::StaticType();
    (void)GroupBox::StaticType();
    (void)Grid::StaticType();
    (void)HStack::StaticType();
    (void)ScrollViewer::StaticType();
    (void)ModalOverlay::StaticType();
    (void)Splitter::StaticType();
    (void)WrapPanel::StaticType();
    (void)Border::StaticType();
    (void)Expander::StaticType();
    (void)TextBlock::StaticType();
    (void)TextBox::StaticType();
    (void)Separator::StaticType();
    (void)Slider::StaticType();
    (void)CheckBox::StaticType();
    (void)RadioGroup::StaticType();
    (void)ComboBox::StaticType();
    (void)ImageView::StaticType();
    (void)PointCloudView::StaticType();
    (void)MeshView::StaticType();
    (void)DataGrid::StaticType();
    (void)DatePicker::StaticType();
    // 图表控件族（P7）：在 DataGrid 之后，它们之间没有依赖关系，放哪都行
    (void)Tooltip::StaticType();
    RegisterChartTypes();
    (void)Item::StaticType();
    (void)ListBox::StaticType();
    (void)LogView::StaticType();
    (void)ContextMenu::StaticType();
    (void)RoiImageBox::StaticType();
    (void)Button::StaticType();
    (void)ToggleButton::StaticType();
    (void)VirtualListView::StaticType();

    LogInfo("[wp] 已注册 %zu 个元素类型", AllTypes().size());
}

} // namespace wp
