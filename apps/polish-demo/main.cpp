// P9 验证：Tooltip + 模态遮罩。
#include "platform/win32/host.h"

#include "common/app_args.h"

#include "meta/meta.h"
#include "ui/containers/modal_overlay.h"
#include "ui/element.h"

#include <windows.h>

#include <string>

#include "polish_demo_layout_xml.h"

namespace {

class PolishVm : public wp::Object {
public:
    std::string status = "（未显示遮罩）";
    WP_OBJECT_BODY(PolishVm)
};

PolishVm g_vm;

}  // namespace

WP_TYPE_BEGIN(PolishVm, "PolishVm", Object)
    WP_PROP(ti, PolishVm, "status", status, wp::Value::From(std::string()), wp::Prop_None);
WP_TYPE_END()

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    if (!sawLayout) options.layoutSource = polishdemo::kLayoutXml;   // 没有 --layout= 才用内嵌布局
    // layout 写了 theme="ocean-blue"：主题文件相对于布局文件所在目录
    {
        std::string t = options.layoutPath;
        const size_t p = t.find_last_of("\\/");
        if (p != std::string::npos) t.resize(p + 1);
        options.themePath = t + "themes/ocean-blue.xml";
    }
    options.onLayoutLoaded = [](wp::Element* root) {
        root->SetDataContext(&g_vm);
        auto* overlay = dynamic_cast<wp::ModalOverlay*>(root->FindById("overlay"));

        g_vm.RegisterCommand("ShowModal", [overlay]() {
            if (!overlay) return;
            overlay->Show();
            g_vm.SetProperty("status", wp::Value::From(std::string("遮罩已显示（点空白处关闭）")));
        });
        if (overlay) {
            overlay->onDismissed = []() {
                g_vm.SetProperty("status", wp::Value::From(std::string("遮罩已关闭（点空白处）")));
            };
        }
        g_vm.RegisterCommand("HideModal", [overlay]() {
            if (!overlay) return;
            overlay->Hide();
            g_vm.SetProperty("status", wp::Value::From(std::string("遮罩已关闭")));
        });
    };

    return wp::RunApp(options);
}
