// P8 验证：虚拟化列表 + Transition + 局部重建热重载。
//
// 验收点：
//   1. 1000 行 ListBox 滚动时只画可视区（日志里能看到"每帧画了多少行"）
//   2. Transition：给按钮/卡片加颜色过渡，改值时平滑插值而不是瞬变
//   3. 局部重建：改 layout.xml 里某个按钮的 text，其余控件的内部状态（选中项/滚动位置）保留
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "meta/meta.h"
#include "meta/observable_list.h"
#include "ui/controls/list_box.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

#include "perf_demo_layout_xml.h"

namespace {

wp::ObservableList g_rows;
int g_renderCount = 0;      // 最近一秒画了多少行（由 ListBox 里统计，见下）
LARGE_INTEGER g_freq{};
LARGE_INTEGER g_last{};
int g_frames = 0;

void FillRows(int n) {
    std::vector<std::string> v;
    v.reserve(static_cast<size_t>(n));
    char buf[96];
    for (int i = 0; i < n; ++i) {
        std::snprintf(buf, sizeof(buf), "第 %d 项 —— 一行比较长的文字用于观察滚动流畅度", i + 1);
        v.push_back(buf);
    }
    g_rows.Set(std::move(v));
}

class PerfVm : public wp::Object {
public:
    std::string status = "1000 行已加载";
    int rowCount = 1000;

    WP_OBJECT_BODY(PerfVm)
};

PerfVm g_vm;

}  // namespace

WP_TYPE_BEGIN(PerfVm, "PerfVm", Object)
    WP_PROP(ti, PerfVm, "status", status, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, PerfVm, "rowCount", rowCount, wp::Value::From(1000), wp::Prop_None);
WP_TYPE_END()

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)wp::ListBox::StaticType();
    QueryPerformanceFrequency(&g_freq);

    FillRows(1000);

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = perfdemo::kLayoutXml;

    options.onLayoutLoaded = [](wp::Element* root) {
        root->SetDataContext(&g_vm);

        if (auto* list = dynamic_cast<wp::ListBox*>(root->FindById("bigList"))) {
            list->SetItemsSource(&g_rows);
        }

        g_vm.RegisterCommand("Set1000", [root]() {
            FillRows(1000);
            g_vm.SetProperty("status", wp::Value::From(std::string("1000 行")));
        });
        g_vm.RegisterCommand("Set10000", [root]() {
            FillRows(10000);
            g_vm.SetProperty("status", wp::Value::From(std::string("10000 行")));
        });
        g_vm.RegisterCommand("Clear", [root]() {
            g_rows.Clear();
            g_vm.SetProperty("status", wp::Value::From(std::string("已清空")));
        });
    };

    return wp::RunApp(options);
}
