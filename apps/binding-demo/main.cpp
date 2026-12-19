// MVVM 绑定验证程序：View-Model 与 XML 之间的双向绑定。
//
// 界面在 apps/binding-demo/layout.xml：
//   两个滑条都绑 exposure（TwoWay），拖任意一个另一个跟着动 —— 证明
//   变更通知 / 双向回写 / 防回环 三件事同时成立。
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "meta/meta.h"
#include "ui/element.h"

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <string>

// ---------------- ViewModel ----------------
// 不继承 Element：纯粹的“数据 + 变更通知”，这正是 WPF 里 INotifyPropertyChanged 的角色。
class SettingsViewModel : public wp::Object {
public:
    SettingsViewModel() {
        // 派生属性：任一输入变化就重算 summary（只读展示用）
        SubscribeChanged([this](const std::string& name) {
            if (name == "exposure" || name == "hdr" || name == "format" || name == "interval" || name == "threshold" ||
                name == "note") {
                UpdateSummary();
            }
        });
        UpdateSummary();
    }

    wp::f32 exposure = 0.0f;
    bool hdr = true;
    wp::i32 format = 0;
    wp::i32 interval = 20;
    wp::i32 threshold = 80;
    std::string note = "可输入任意文本";
    std::string status = "拖滑条 / 勾选 / 切分段 / 改文本框后回车，摘要应同步";
    std::string summary;

    WP_OBJECT_BODY(SettingsViewModel)

private:
    void UpdateSummary() {
        char buf[256];
        std::snprintf(buf, sizeof(buf), "ViewModel: exposure=%.2f  hdr=%s  format=%d  interval=%d  threshold=%d  note=%s",
                      static_cast<double>(exposure), hdr ? "开" : "关", static_cast<int>(format),
                      static_cast<int>(interval), static_cast<int>(threshold), note.c_str());
        summary = buf;
        OnPropertyChanged("summary");
    }
};

WP_TYPE_BEGIN(SettingsViewModel, "SettingsViewModel", wp::Object)
    WP_PROP(ti, SettingsViewModel, "exposure", exposure, wp::Value::From(0.0f), wp::Prop_None);
    WP_PROP(ti, SettingsViewModel, "hdr", hdr, wp::Value::From(true), wp::Prop_None);
    WP_PROP(ti, SettingsViewModel, "format", format, wp::Value::From(wp::i32{ 0 }), wp::Prop_None);
    WP_PROP(ti, SettingsViewModel, "interval", interval, wp::Value::From(wp::i32{ 20 }), wp::Prop_None);
    WP_PROP(ti, SettingsViewModel, "threshold", threshold, wp::Value::From(wp::i32{ 80 }), wp::Prop_None);
    WP_PROP(ti, SettingsViewModel, "note", note, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, SettingsViewModel, "status", status, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, SettingsViewModel, "summary", summary, wp::Value::From(std::string()), wp::Prop_None);
WP_TYPE_END()

#include "binding_demo_layout_xml.h" // 布局编译期内嵌（CMake 生成），不依赖外部文件


int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)SettingsViewModel::StaticType(); // 确保属性元数据已建立

    SettingsViewModel vm;

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = bindingdemo::kLayoutXml; // 编译期内嵌，双击即跑

    options.onLayoutLoaded = [&vm](wp::Element* root) {
        // 挂数据上下文：整棵子树的绑定在这里解析并首次同步
        // （热重载重建界面后也会再调一次，所以这里必须是幂等的）
        root->SetDataContext(&vm);
    };

    return wp::RunApp(options);
}