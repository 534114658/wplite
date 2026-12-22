// PointCloudView 演示：合成点云（螺旋线 + 波纹面）+ 轨道相机交互。
//
// 验收点：
//   1. 控件只吃 Point3 + 可选逐点颜色，零第三方依赖（打开就能显示）
//   2. 左键拖拽旋转 / 右键拖拽平移 / 滚轮缩放（滚轮改变相机到目标距离）
//   3. 改数据（换一批点）后视角重置到包围球取景
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "ui/controls/button.h"
#include "ui/controls/point_cloud_view.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "pointcloud_demo_layout_xml.h"

namespace {

std::mt19937 g_rng{ 20261219u };

struct CloudData {
    std::vector<wp::Point3> pts;
    std::vector<wp::Color> cols;
};

// 高度/波幅 → 颜色：蓝 → 青绿 → 暖黄
wp::Color Ramp(wp::f32 t) {
    const wp::Color c0{ 0.16f, 0.38f, 0.86f };
    const wp::Color c1{ 0.20f, 0.78f, 0.62f };
    const wp::Color c2{ 0.96f, 0.76f, 0.20f };
    t = std::clamp(t, 0.0f, 1.0f);
    if (t < 0.5f) return wp::Mix(c0, c1, t * 2.0f);
    return wp::Mix(c1, c2, (t - 0.5f) * 2.0f);
}

CloudData MakeCloud() {
    CloudData d;
    std::uniform_real_distribution<wp::f32> jitter(-0.006f, 0.006f);

    // 1) 螺旋线 12 万点：绕 Z 轴 6 圈、半径带三瓣波动，按高度着色
    const int kHelix = 120000;
    for (int i = 0; i < kHelix; ++i) {
        const wp::f32 t = static_cast<wp::f32>(i) / static_cast<wp::f32>(kHelix);
        const wp::f32 ang = t * 6.2831853f * 6.0f;
        const wp::f32 r = 1.0f + 0.10f * std::sin(ang * 3.0f);
        d.pts.push_back(wp::Point3{ r * std::cos(ang) + jitter(g_rng), r * std::sin(ang) + jitter(g_rng),
                                     -1.05f + 2.1f * t + jitter(g_rng) });
        d.cols.push_back(Ramp(t));
    }

    // 2) 波纹面 200×200 = 4 万点：z = 0.13·sin(7r) 的同心波，垫在螺旋下方
    const int kG = 200;
    for (int iy = 0; iy < kG; ++iy) {
        for (int ix = 0; ix < kG; ++ix) {
            const wp::f32 u = -1.6f + 3.2f * static_cast<wp::f32>(ix) / static_cast<wp::f32>(kG - 1);
            const wp::f32 v = -1.6f + 3.2f * static_cast<wp::f32>(iy) / static_cast<wp::f32>(kG - 1);
            const wp::f32 rr = std::sqrt(u * u + v * v);
            const wp::f32 wave = std::sin(rr * 7.0f);
            d.pts.push_back(wp::Point3{ u, v, -1.20f + 0.13f * wave });
            d.cols.push_back(Ramp(0.5f + 0.45f * wave));
        }
    }
    return d;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)wp::PointCloudView::StaticType();

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = pointclouddemo::kLayoutXml;

    auto cloud = std::make_shared<CloudData>(MakeCloud());

    options.onLayoutLoaded = [cloud](wp::Element* root) {
        auto* view = dynamic_cast<wp::PointCloudView*>(root->FindById("cloud"));
        if (!view) return;

        auto setStatus = [root](const std::string& s) {
            if (auto* tb = dynamic_cast<wp::TextBlock*>(root->FindById("status"))) {
                tb->text = s;
                tb->InvalidateVisual();
            }
        };

        view->SetPoints(cloud->pts, cloud->cols);
        {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "已加载 %zu 个点（按高度着色）· 包围球半径 %.2f", cloud->pts.size(),
                          static_cast<double>(view->Radius()));
            setStatus(buf);
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnReset"))) {
            b->clickHandler = [view, setStatus]() {
                view->ResetView();
                setStatus("视角已重置（yaw 35° / pitch 25°）");
            };
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnNew"))) {
            b->clickHandler = [view, setStatus, cloud]() {
                *cloud = MakeCloud(); // 重新采样（点位置带抖动，每次略不同）
                view->SetPoints(cloud->pts, cloud->cols);
                char buf[160];
                std::snprintf(buf, sizeof(buf), "已换一批点：%zu 个（视角随数据重置）", cloud->pts.size());
                setStatus(buf);
            };
        }
    };

    return wp::RunApp(options);
}
