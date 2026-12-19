// 导航 + 滚动验证程序：ListBox 选中态 / ScrollViewer 裁剪与滚轮。
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "meta/meta.h"
#include "ui/element.h"

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <string>

class NavViewModel : public wp::Object {
public:
    NavViewModel() {
        SubscribeChanged([this](const std::string& name) {
            if (name == "page") UpdateSummary();
        });
        UpdateSummary();
    }

    wp::i32 page = 0;
    std::string status = "点左栏条目 / 滚轮滚参数栏 / F2 切主题";
    std::string summary;

    WP_OBJECT_BODY(NavViewModel)

private:
    void UpdateSummary() {
        static const char* kPages[] = { "测速", "Canny 抓边", "灰度化", "抓顶点",
                                        "抓圆", "Pin 测量", "形状匹配", "关于" };
        const int n = static_cast<int>(sizeof(kPages) / sizeof(kPages[0]));
        const int i = static_cast<int>(page);
        char buf[128];
        std::snprintf(buf, sizeof(buf), "ViewModel: page=%d (%s)", i, (i >= 0 && i < n) ? kPages[i] : "?");
        summary = buf;
        OnPropertyChanged("summary");
    }
};

WP_TYPE_BEGIN(NavViewModel, "NavViewModel", wp::Object)
    WP_PROP(ti, NavViewModel, "page", page, wp::Value::From(wp::i32{ 0 }), wp::Prop_None);
    WP_PROP(ti, NavViewModel, "status", status, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, NavViewModel, "summary", summary, wp::Value::From(std::string()), wp::Prop_None);
WP_TYPE_END()

namespace {

#include "nav_demo_layout_xml.h" // 布局编译期内嵌（CMake 生成），不依赖外部文件

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)NavViewModel::StaticType();
    NavViewModel vm;

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = navdemo::kLayoutXml; // 编译期内嵌，双击即跑
    options.onLayoutLoaded = [&vm](wp::Element* root) { root->SetDataContext(&vm); };

    return wp::RunApp(options);
}