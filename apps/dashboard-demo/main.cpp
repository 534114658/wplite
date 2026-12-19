// P7 验证：仪表盘控件族 + ObservableList 数据源。
//
// 验收点：
//   1. 折线图/柱状图吃 ObservableList（和 DataGrid 同一套约定），
//      点「刷新数据」后曲线和柱子立刻变，不重载 XML
//   2. 环形仪表与进度环复用 Painter::StrokeAnnulus，不为图表另开几何原语
//   3. 数值卡片/状态灯只是普通 Element，样式系统一样管得着
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "meta/meta.h"
#include "meta/observable_list.h"
#include "ui/controls/chart.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"

#include <windows.h>

#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "dashboard_demo_layout_xml.h"

namespace {

std::mt19937 g_rng{ 20261209u };
int g_tick = 0;

class DashVm : public wp::Object {
public:
    wp::ObservableList cpuSeries;    // "t0\t62"
    wp::ObservableList stageSeries;  // "采集\t12"
    std::string hint = "（点下面的按钮刷新数据，图表与卡片同步更新）";
    // 卡片值也用属性暴露：之前它们写死在 XML 里，而文案宣称"卡片同步更新"，
    // 实际点刷新只有图表动、卡片一个字没变 —— 界面文案不能说谎，所以让卡片也真的吃数据。
    std::string cardThroughput = "1284";
    std::string cardLatency = "8.4";
    std::string cardFrames = "32,751";
    std::string cardThroughputHint = "↑ 12% vs 上一周期";
    std::string cardLatencyHint = "↓ 0.6ms";
    int refreshCount = 0;
    bool warn = false;

    WP_OBJECT_BODY(DashVm)
};

DashVm g_vm;

void FillInitialData() {
    std::vector<std::string> cpu;
    for (int i = 0; i < 8; ++i) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "t%d\t%d", i, 40 + static_cast<int>(g_rng() % 40));
        cpu.push_back(buf);
    }
    g_vm.cpuSeries.Set(std::move(cpu));
    g_vm.stageSeries.Set({ "采集\t12", "预处理\t28", "推理\t76", "后处理\t19", "通信\t8" });
}

}  // namespace

WP_TYPE_BEGIN(DashVm, "DashVm", Object)
    // 集合不是 Value 能装的标量：这里只登记标量字段，
    // ObservableList 通过 C++ 直接访问（图表订阅它，不经过属性系统）
    WP_PROP(ti, DashVm, "hint", hint, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, DashVm, "cardThroughput", cardThroughput, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, DashVm, "cardLatency", cardLatency, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, DashVm, "cardFrames", cardFrames, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, DashVm, "cardThroughputHint", cardThroughputHint, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, DashVm, "cardLatencyHint", cardLatencyHint, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, DashVm, "refreshCount", refreshCount, wp::Value::From(0), wp::Prop_None);
    WP_PROP(ti, DashVm, "warn", warn, wp::Value::From(false), wp::Prop_None);
WP_TYPE_END()

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)wp::LineChart::StaticType();
    FillInitialData();

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = dashdemo::kLayoutXml;
    // 用 theme_demo 的海洋蓝配色验证语义色（内置两套主题都是刻意灰阶化的，
    // 状态灯的 ok/warn/error 在灰阶主题里看不出差别）。
    // 命令行给了 --theme 就以命令行为准（深色主题是重点场景，必须能一键切）。
    if (options.theme.empty()) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring dir(exe);
        const size_t slash = dir.find_last_of(L'\\');
        if (slash != std::wstring::npos) dir.resize(slash);
        dir += L"\\themes\\ocean-blue.xml";
        const int need = WideCharToMultiByte(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string u(static_cast<size_t>(need > 0 ? need - 1 : 0), '\0');
        if (need > 0) WideCharToMultiByte(CP_UTF8, 0, dir.c_str(), -1, u.data(), need, nullptr, nullptr);
        options.themePath = u;
        options.theme = "ocean-blue";
    }

    options.onLayoutLoaded = [](wp::Element* root) {
        root->SetDataContext(&g_vm);

        // 图表挂数据源 —— 与 DataGrid::SetItemsSource 完全相同的约定
        if (auto* line = dynamic_cast<wp::LineChart*>(root->FindById("chartCpu")))
            line->SetItemsSource(&g_vm.cpuSeries);
        if (auto* bar = dynamic_cast<wp::BarChart*>(root->FindById("chartLatency")))
            bar->SetItemsSource(&g_vm.stageSeries);

        // 命令：刷新数据（只改集合，不碰 XML）
        g_vm.RegisterCommand("Refresh", [root]() {
            ++g_tick;
            ++g_vm.refreshCount;

            std::vector<std::string> cpu;
            for (int i = 0; i < 8; ++i) {
                char buf[48];
                std::snprintf(buf, sizeof(buf), "t%d\t%d", g_tick + i, 30 + static_cast<int>(g_rng() % 60));
                cpu.push_back(buf);
            }
            // 一次 Set 就够：所有订阅了这个列表的控件（折线图）会一起重画
            g_vm.cpuSeries.Set(std::move(cpu));

            std::vector<std::string> stages;
            for (const char* name : { "采集", "预处理", "推理", "后处理", "通信" }) {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%s\t%d", name, 5 + static_cast<int>(g_rng() % 90));
                stages.push_back(buf);
            }
            g_vm.stageSeries.Set(std::move(stages));

            // 顺手让仪表/进度环也跟着动，证明它们只是普通属性驱动
            if (auto* g = dynamic_cast<wp::Gauge*>(root->FindById("gaugeCpu")))
                g->value = 20.0f + static_cast<float>(g_rng() % 80);
            if (auto* g = dynamic_cast<wp::Gauge*>(root->FindById("gaugeMem")))
                g->value = 20.0f + static_cast<float>(g_rng() % 70);
            if (auto* r = dynamic_cast<wp::ProgressRing*>(root->FindById("ringTask")))
                r->value = static_cast<float>(g_rng() % 100) / 100.0f;
            if (auto* r = dynamic_cast<wp::ProgressRing*>(root->FindById("ringInit")))
                r->value = static_cast<float>(g_rng() % 100) / 100.0f;

            // 卡片也跟着变（否则界面上那句"图表与卡片同步更新"就是假的）
            char b1[32], b2[32], b3[32], b4[96];
            std::snprintf(b1, sizeof(b1), "%d", 800 + static_cast<int>(g_rng() % 1400));
            std::snprintf(b2, sizeof(b2), "%.1f", 4.0 + static_cast<double>(g_rng() % 120) / 10.0);
            std::snprintf(b3, sizeof(b3), "%s", g_vm.cardFrames.c_str());
            std::snprintf(b4, sizeof(b4), "↑ %d%% vs 上一周期", static_cast<int>(g_rng() % 30));
            g_vm.SetProperty("cardThroughput", wp::Value::From(std::string(b1)));
            g_vm.SetProperty("cardLatency", wp::Value::From(std::string(b2)));
            g_vm.SetProperty("cardThroughputHint", wp::Value::From(std::string(b4)));

            char buf[128];
            std::snprintf(buf, sizeof(buf), "已刷新 %d 次（图表与卡片同步更新，无 XML 重载）", g_vm.refreshCount);
            g_vm.SetProperty("hint", wp::Value::From(std::string(buf)));
        });

        g_vm.RegisterCommand("ToggleStatus", [root]() {
            g_vm.warn = !g_vm.warn;
            // 四个状态灯轮着换，验证 ok/warn/error/idle 四种颜色
            const char* states[4] = { "ok", "warn", "error", "idle" };
            int idx = 0;            // XML 里状态灯没写 id，直接遍历 HStack 里的 StatusLight
            // （这是 demo 图省事，真实应用会给每个灯 id）
            std::function<void(wp::Element*)> walk = [&](wp::Element* el) {
                if (!el) return;
                if (auto* sl = dynamic_cast<wp::StatusLight*>(el)) {
                    const char* s = g_vm.warn ? states[(idx + 1) % 4] : states[idx % 4];
                    sl->status = s;
                    ++idx;
                }
                for (auto& c : el->ownedChildren) walk(c.get());
            };
            walk(root);

            g_vm.SetProperty("hint", wp::Value::From(std::string(g_vm.warn ? "状态灯已轮换" : "状态灯已复位")));
        });
    };

    return wp::RunApp(options);
}
