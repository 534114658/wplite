// P5 绑定完善验证：多级路径 / Converter / UpdateSourceTrigger / Command / 错误流。
//
// 五件事一次验完，每件都在界面上有可见证据：
//   1. 多级路径   `{Binding Path=Camera.Exposure}` —— 点「切换相机」换掉整个 Camera 对象，
//                 滑条要跟着新对象走（这是"中间段订阅"的验收）
//   2. Converter  `{Binding Path=ratio, Converter=Percent}` —— 0.5 显示成 "50%"
//   3. LostFocus  备注框输入时不回写，失焦才回写（底部状态文字可验证）
//   4. Command    `<Button command="Reset"/>` 调到 VM 注册的命令
//   5. 错误流     数值框输入越界值 → 边框变红 + 右侧提示，**模型不变**
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "meta/meta.h"
#include "ui/controls/button.h"
#include "ui/controls/text_block.h"
#include "ui/controls/text_box.h"
#include "ui/element.h"

#include <windows.h>

#include <cstdio>
#include <string>

#include "p5_demo_layout_xml.h"

// 多级路径的中间对象
class Camera : public wp::Object {
public:
    wp::f32 exposure = 0.0f;
    wp::f32 gain = 10.0f;
    std::string name = "Camera A";

    WP_OBJECT_BODY(Camera)
};

class P5ViewModel : public wp::Object {
public:
    // 多级路径的根段。指针属性：换掉它就等于换掉整条路径的前半截，
    // 绑定引擎必须把后半段（exposure/gain）的订阅迁到新对象上。
    Camera* camera = nullptr;

    // Converter 验证：0.5 → "50%"
    wp::f32 ratio = 0.5f;

    // LostFocus 验证
    std::string note = "输入后按 Tab 或点别处才回写";
    std::string status = "就绪";

    WP_OBJECT_BODY(P5ViewModel)
};

// 元对象定义。注意：必须在**命名空间外**、且类名可见（WP_TYPE_BEGIN 里直接写类名）。
WP_TYPE_BEGIN(Camera, "Camera", Object)
    WP_PROP(ti, Camera, "exposure", exposure, wp::Value::From(0.0f), wp::Prop_None);
    WP_PROP(ti, Camera, "gain", gain, wp::Value::From(10.0f), wp::Prop_None);
    WP_PROP(ti, Camera, "name", name, wp::Value::From(std::string()), wp::Prop_None);
WP_TYPE_END()

WP_TYPE_BEGIN(P5ViewModel, "P5ViewModel", Object)
    // 指针属性：绑定路径 Camera.Exposure 的第一段就是它。
    // 默认值给 Object* 的 nullptr（Value 支持 Kind::Object）
    WP_PROP(ti, P5ViewModel, "camera", camera, wp::Value::From(static_cast<wp::Object*>(nullptr)), wp::Prop_None);
    WP_PROP(ti, P5ViewModel, "ratio", ratio, wp::Value::From(0.5f), wp::Prop_None);
    WP_PROP(ti, P5ViewModel, "note", note, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, P5ViewModel, "status", status, wp::Value::From(std::string()), wp::Prop_None);
WP_TYPE_END()

Camera g_cameraA;
Camera g_cameraB;


// ---- 命令注册 ----
// 放在 StaticType 定义之后（WP_OBJECT_BODY 展开后才有 GetTypeInfo）
void RegisterCommands(P5ViewModel& vm) {
    // 重置命令：把相机参数恢复出厂值
    vm.RegisterCommand("Reset", [&vm]() {
        if (vm.camera) {
            // 必须走 SetProperty 而不是直接改成员：直接改不会 RaiseChanged，
            // 绑定就收不到通知（C++ 元对象没有 __setattr__，通知只在 setter 里发）。
            vm.camera->SetProperty("exposure", wp::Value::From(0.0f));
            vm.camera->SetProperty("gain", wp::Value::From(10.0f));
        }
        vm.SetProperty("ratio", wp::Value::From(0.5f));
        vm.SetProperty("note", wp::Value::From(std::string("（已重置）")));
        vm.SetProperty("status", wp::Value::From(std::string("命令 Reset 已执行：参数已恢复")));
    });

    // 切换相机命令：换掉整个 Camera 对象。
    // 这是多级路径最关键的验证 —— 换完之后滑条/数值框必须跟着新对象动。
    vm.RegisterCommand("SwitchCamera", [&vm]() {
        Camera* next = (vm.camera == &g_cameraA) ? &g_cameraB : &g_cameraA;
        // 关键：走 SetProperty 才会 RaiseChanged("camera")，
        // 绑定引擎才会重新解析路径后半段（exposure/gain）到新对象上。
        vm.SetProperty("camera", wp::Value::From(static_cast<wp::Object*>(next)));
        vm.SetProperty("status", wp::Value::From(std::string("已切换到 ") + next->name));
    });}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)P5ViewModel::StaticType();

    g_cameraA.name = "Camera A";
    g_cameraA.exposure = 0.0f;
    g_cameraA.gain = 10.0f;
    g_cameraB.name = "Camera B";
    g_cameraB.exposure = 1.5f;   // B 的初值不同：切换后界面必须立刻变成 1.5
    g_cameraB.gain = 55.0f;

    P5ViewModel vm;
    vm.camera = &g_cameraA;
    RegisterCommands(vm);

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = p5demo::kLayoutXml;

    options.onLayoutLoaded = [&vm](wp::Element* root) {
        // 幂等：热重载后会再调一次
        root->SetDataContext(&vm);

        // 状态栏文字手动更新（它显示的是 VM 的聚合状态，不是单个属性）
        if (auto* st = dynamic_cast<wp::TextBlock*>(root->FindById("statusText"))) {
            auto refresh = [&vm, st]() {
                char buf[384];
                std::snprintf(buf, sizeof(buf),
                              "相机=%s  曝光=%.2f  增益=%.1f  比例=%.0f%%  备注=\"%s\"  |  %s",
                              vm.camera ? vm.camera->name.c_str() : "(null)",
                              static_cast<double>(vm.camera ? vm.camera->exposure : 0.0f),
                              static_cast<double>(vm.camera ? vm.camera->gain : 0.0f),
                              static_cast<double>(vm.ratio * 100.0f), vm.note.c_str(), vm.status.c_str());
                st->text = buf;
            };
            refresh();
            // 任何属性变化都刷新状态栏（演示用；真实应用应绑到 status 属性）
            vm.SubscribeChanged([refresh](const std::string&) { refresh(); });
        }
    };

    return wp::RunApp(options);
}
