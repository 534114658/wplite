#include "ui/controls/point_cloud_view.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace wp {

namespace {

constexpr f32 kPi = 3.14159265358979323846f;

struct V3 {
    f32 x = 0.0f, y = 0.0f, z = 0.0f;
};

inline f32 Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(const V3& a, const V3& b) {
    return V3{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
inline V3 Norm(const V3& a) {
    const f32 l = std::sqrt(Dot(a, a));
    return l > 1.0e-12f ? V3{ a.x / l, a.y / l, a.z / l } : V3{ 0.0f, 0.0f, 1.0f };
}

struct Cam {
    V3 pos;   // 相机位置
    V3 right; // 相机右
    V3 up;    // 相机上
    V3 fwd;   // 视线方向
    f32 f;    // 像素焦距（= (h/2) / tan(fov/2)）
};

// 轨道相机：位姿只由 (center, yaw, pitch, dist) 决定；+Z 朝上。
// yaw = pitch = 0 时相机在 -Y 侧、看向 +Y（-Z 画面向下 → +Z 在屏幕上方）。
Cam MakeCam(const Point3& center, f32 yawDeg, f32 pitchDeg, f32 dist, f32 fovDeg, f32 viewH) {
    const f32 yaw = yawDeg * kPi / 180.0f;
    const f32 pitch = pitchDeg * kPi / 180.0f;
    const f32 cy = std::cos(yaw), sy = std::sin(yaw);
    const f32 cp = std::cos(pitch), sp = std::sin(pitch);
    // center → 相机 的偏移
    const V3 off{ cp * sy * dist, -cp * cy * dist, sp * dist };
    Cam c;
    c.pos = V3{ center.x + off.x, center.y + off.y, center.z + off.z };
    c.fwd = Norm(V3{ -off.x, -off.y, -off.z });
    c.right = Norm(Cross(c.fwd, V3{ 0.0f, 0.0f, 1.0f }));
    c.up = Cross(c.right, c.fwd);
    const f32 fov = std::clamp(fovDeg, 10.0f, 120.0f) * kPi / 180.0f;
    c.f = (std::max(viewH, 1.0f) * 0.5f) / std::tan(fov * 0.5f);
    return c;
}

inline u8 ToU8(f32 v) { return static_cast<u8>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

} // namespace

void PointCloudView::SetPoints(std::vector<Point3> points, std::vector<Color> colors) {
    points_ = std::move(points);
    hasColors_ = !colors.empty() && colors.size() == points_.size();
    colors_ = hasColors_ ? std::move(colors) : std::vector<Color>{};

    // 包围盒 → 中心 + 包围球半径（取景与推拉限位都靠它，点云换数据后不用外部再传）
    if (!points_.empty()) {
        f32 minx = points_[0].x, maxx = minx;
        f32 miny = points_[0].y, maxy = miny;
        f32 minz = points_[0].z, maxz = minz;
        for (const Point3& p : points_) {
            minx = std::min(minx, p.x); maxx = std::max(maxx, p.x);
            miny = std::min(miny, p.y); maxy = std::max(maxy, p.y);
            minz = std::min(minz, p.z); maxz = std::max(maxz, p.z);
        }
        center_ = Point3{ (minx + maxx) * 0.5f, (miny + maxy) * 0.5f, (minz + maxz) * 0.5f };
        const f32 dx = maxx - minx, dy = maxy - miny, dz = maxz - minz;
        radius_ = std::max(0.5f * std::sqrt(dx * dx + dy * dy + dz * dz), 1.0e-4f);
    } else {
        center_ = Point3{};
        radius_ = 1.0f;
    }
    ResetView();
}

void PointCloudView::Clear() {
    points_.clear();
    colors_.clear();
    hasColors_ = false;
    center_ = Point3{};
    radius_ = 1.0f;
    yawDeg_ = 35.0f;
    pitchDeg_ = 25.0f;
    dist_ = 4.5f;
    drag_ = Drag::None;
    buffer_.clear();
    zbuf_.clear();
    bufW_ = bufH_ = 0;
    InvalidateCloud();
}

void PointCloudView::ResetView() {
    yawDeg_ = 35.0f;
    pitchDeg_ = 25.0f;
    // 让包围球刚好落进垂直视场，再留 15% 余量
    const f32 fov = std::clamp(fovDeg, 10.0f, 120.0f) * kPi / 180.0f;
    dist_ = radius_ / std::sin(fov * 0.5f) * 1.15f;
    dist_ = std::clamp(dist_, MinDist(), MaxDist());
    InvalidateCloud();
}

void PointCloudView::SetOrbit(f32 yawDeg, f32 pitchDeg) {
    yawDeg_ = yawDeg;
    pitchDeg_ = std::clamp(pitchDeg, -89.0f, 89.0f);
    InvalidateCloud();
}

void PointCloudView::InvalidateCloud() {
    needsRaster_ = true;
    bitmap_.reset(); // 像素变了，D2D 位图作废（同 ImageView::SetPixels）
    InvalidateVisual();
}

Size PointCloudView::MeasureOverride(Size available) {
    if (height > 0.0f) return Size{ available.w > 0.0f ? available.w : 320.0f, height };
    if (available.h > 0.0f && available.h < 1.0e5f) return Size{ available.w > 0.0f ? available.w : 320.0f, available.h };
    return Size{ available.w > 0.0f ? available.w : 320.0f, 240.0f };
}

void PointCloudView::Rasterize(i32 w, i32 h) {
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    buffer_.assign(n * 4u, 0);
    zbuf_.assign(n, std::numeric_limits<f32>::infinity());

    // 1) 底色
    const u8 bgB = ToU8(background.b), bgG = ToU8(background.g), bgR = ToU8(background.r);
    for (size_t i = 0; i < n; ++i) {
        u8* px = &buffer_[i * 4u];
        px[0] = bgB;
        px[1] = bgG;
        px[2] = bgR;
        px[3] = 255;
    }

    // 2) 圆角：四个角外侧像素 alpha 置 0（在 1 像素角落都覆盖不到的圆角半径下也成立）
    const f32 cr = std::clamp(cornerRadius, 0.0f, 0.5f * static_cast<f32>(std::min(w, h)));
    if (cr > 0.5f) {
        const i32 rr = std::min(static_cast<i32>(std::ceil(cr)), std::min(w, h));
        for (i32 y = 0; y < rr; ++y) {
            for (i32 x = 0; x < rr; ++x) {
                const f32 ddx = cr - (static_cast<f32>(x) + 0.5f);
                const f32 ddy = cr - (static_cast<f32>(y) + 0.5f);
                if (ddx > 0.0f && ddy > 0.0f && ddx * ddx + ddy * ddy > cr * cr) {
                    const i32 xs[2] = { x, w - 1 - x };
                    const i32 ys[2] = { y, h - 1 - y };
                    for (i32 ty = 0; ty < 2; ++ty)
                        for (i32 tx = 0; tx < 2; ++tx)
                            buffer_[(static_cast<size_t>(ys[ty]) * static_cast<size_t>(w) + static_cast<size_t>(xs[tx])) * 4u + 3u] = 0;
                }
            }
        }
    }

    if (points_.empty()) return;

    // 3) 投影 + z-buffer 光栅化
    const Cam cam = MakeCam(center_, yawDeg_, pitchDeg_, dist_, fovDeg, static_cast<f32>(h));
    const f32 cx = static_cast<f32>(w) * 0.5f;
    const f32 cy = static_cast<f32>(h) * 0.5f;
    const f32 nearZ = std::max(1.0e-4f, radius_ * 1.0e-3f);
    const i32 pxs = std::max(1, static_cast<i32>(std::lround(pointSize)));
    const i32 off = (pxs - 1) / 2;
    const u8 scB = ToU8(pointColor.b), scG = ToU8(pointColor.g), scR = ToU8(pointColor.r);

    const size_t np = points_.size();
    for (size_t i = 0; i < np; ++i) {
        const Point3& pt = points_[i];
        const f32 dx = pt.x - cam.pos.x;
        const f32 dy = pt.y - cam.pos.y;
        const f32 dz = pt.z - cam.pos.z;
        const f32 vz = dx * cam.fwd.x + dy * cam.fwd.y + dz * cam.fwd.z; // 沿视线深度
        if (vz <= nearZ) continue;                                       // 相机后方/太近：丢

        const f32 inv = cam.f / vz;
        const f32 vx = dx * cam.right.x + dy * cam.right.y + dz * cam.right.z;
        const f32 vy = dx * cam.up.x + dy * cam.up.y + dz * cam.up.z;
        const f32 sx = cx + vx * inv;
        const f32 sy = cy - vy * inv; // 屏幕 y 朝下，相机 up 朝上
        if (sx < -pxs || sy < -pxs || sx > static_cast<f32>(w) + pxs || sy > static_cast<f32>(h) + pxs) continue;

        u8 cb = scB, cg = scG, cr_ = scR;
        if (hasColors_) {
            const Color& col = colors_[i];
            cb = ToU8(col.b);
            cg = ToU8(col.g);
            cr_ = ToU8(col.r);
        }

        const i32 x0 = static_cast<i32>(std::floor(sx)) - off;
        const i32 y0 = static_cast<i32>(std::floor(sy)) - off;
        for (i32 yy = 0; yy < pxs; ++yy) {
            const i32 y = y0 + yy;
            if (y < 0 || y >= h) continue;
            f32* zrow = &zbuf_[static_cast<size_t>(y) * static_cast<size_t>(w)];
            u8* prow = &buffer_[static_cast<size_t>(y) * static_cast<size_t>(w) * 4u];
            for (i32 xx = 0; xx < pxs; ++xx) {
                const i32 x = x0 + xx;
                if (x < 0 || x >= w) continue;
                if (vz < zrow[x]) { // 深度测试：近的盖远的
                    zrow[x] = vz;
                    u8* px = prow + static_cast<size_t>(x) * 4u;
                    px[0] = cb;
                    px[1] = cg;
                    px[2] = cr_;
                    px[3] = 255;
                }
            }
        }
    }
}

void PointCloudView::Render(Painter& p) {
    p.FillRoundRect(absBounds, cornerRadius, background);

    p.PushClip(absBounds);
    if (HasPoints()) {
        const i32 w = std::max(1, static_cast<i32>(std::lround(absBounds.w)));
        const i32 h = std::max(1, static_cast<i32>(std::lround(absBounds.h)));
        if (w != bufW_ || h != bufH_) { // 尺寸变了必须重光栅化（缓冲按视口像素铺）
            bufW_ = w;
            bufH_ = h;
            needsRaster_ = true;
            bitmap_.reset();
        }
        if (needsRaster_) {
            Rasterize(bufW_, bufH_);
            needsRaster_ = false;
            bitmap_ = p.CreateBitmap(buffer_.data(), static_cast<u32>(bufW_), static_cast<u32>(bufH_),
                                     static_cast<u32>(bufW_) * 4u);
        }
        if (bitmap_) {
            p.DrawBitmap(*bitmap_, absBounds);
        } else {
            auto hint = ui::MakeText("位图创建失败", 13.0f, false, 0.0f);
            p.DrawText(*hint, absBounds, hintText, HAlign::Center, VAlign::Middle);
        }
    } else {
        auto hint = ui::MakeText("未加载点云", 13.0f, false, 0.0f);
        p.DrawText(*hint, absBounds, hintText, HAlign::Center, VAlign::Middle);
    }
    p.PopClip();

    p.StrokeRoundRect(absBounds, cornerRadius, border, 1.0f);
}

// ---- 交互 ----

void PointCloudView::OnPropertyChanged(const char* name) {
    Element::OnPropertyChanged(name);
    if (!name) return;
    // 这些属性影响光栅化结果（不是单纯换个颜色/边框）：无脑重光栅化一遍
    if (std::strcmp(name, "pointSize") == 0 || std::strcmp(name, "fovDeg") == 0 ||
        std::strcmp(name, "background") == 0 || std::strcmp(name, "pointColor") == 0) {
        InvalidateCloud();
    }
}

bool PointCloudView::OnMouseDown(Point p) {
    if (!HasPoints()) return false;
    drag_ = Drag::Orbit;
    dragStart_ = p;
    yawStart_ = yawDeg_;
    pitchStart_ = pitchDeg_;
    centerStart_ = center_;
    return true; // 让宿主 SetCapture，后续拖拽才连续
}

bool PointCloudView::OnRightMouseDown(Point p) {
    if (!HasPoints()) return false;
    drag_ = Drag::Pan;
    dragStart_ = p;
    yawStart_ = yawDeg_;
    pitchStart_ = pitchDeg_;
    centerStart_ = center_;
    return true; // 接管右键拖拽（宿主不再触发 OnRightClick）
}

void PointCloudView::OnMouseMove(Point p, bool dragging) {
    if (drag_ == Drag::None || !dragging) return;
    const f32 dx = p.x - dragStart_.x;
    const f32 dy = p.y - dragStart_.y;

    if (drag_ == Drag::Orbit) {
        // 抓取语义（点云跟手）：向右拖 → 点云向右转。yaw 是"相机绕 +Z 的相位"，
        // 相机反向绕行才能让正面跟着往右打；所以 dx 取负。
        // 纵向同理由 pitch 抬升实现"向下拖看到顶部"（与轨道类控件一致）。
        // 0.4°/DIP：横着拖 900px 转一整圈的量级
        yawDeg_ = yawStart_ - dx * 0.4f;
        pitchDeg_ = std::clamp(pitchStart_ + dy * 0.4f, -89.0f, 89.0f);
    } else {
        // 平移：云图跟手（鼠标右拖点云右移、下拖点云下移）。
        // 屏幕 x = cx + (p-center)·right * f/vz：center 沿 right 正移会让画面左移，
        // 所以取负；屏幕 y 朝下而 up 朝上：center 沿 up 正移会让画面下移，取正。
        const f32 viewH = std::max(1.0f, absBounds.h);
        const Cam cam = MakeCam(centerStart_, yawDeg_, pitchDeg_, dist_, fovDeg, viewH);
        const f32 perPx = dist_ / std::max(cam.f, 1.0e-3f);
        center_.x = centerStart_.x + (-cam.right.x * dx + cam.up.x * dy) * perPx;
        center_.y = centerStart_.y + (-cam.right.y * dx + cam.up.y * dy) * perPx;
        center_.z = centerStart_.z + (-cam.right.z * dx + cam.up.z * dy) * perPx;
    }
    InvalidateCloud();
}

void PointCloudView::OnMouseUp(Point) {
    if (drag_ == Drag::Orbit) drag_ = Drag::None;
}

void PointCloudView::OnRightMouseUp(Point) {
    if (drag_ == Drag::Pan) drag_ = Drag::None;
}

bool PointCloudView::OnMouseWheel(Point, i32 delta) {
    if (!HasPoints()) return false;
    // 上滚拉近、下滚推远；指数推拉，远处变化幅度大、近处细腻
    const f32 factor = delta > 0 ? (1.0f / 1.15f) : 1.15f;
    const f32 next = std::clamp(dist_ * factor, MinDist(), MaxDist());
    if (next == dist_) return true;
    dist_ = next;
    InvalidateCloud();
    return true;
}

WP_TYPE_BEGIN(PointCloudView, "PointCloudView", Element)
    WP_PROP(ti, PointCloudView, "cornerRadius", cornerRadius, wp::Value::From(8.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, PointCloudView, "pointSize", pointSize, wp::Value::From(2.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, PointCloudView, "fovDeg", fovDeg, wp::Value::From(45.0f), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, PointCloudView, "background", background, ThemeToken::ImageBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, PointCloudView, "border", border, ThemeToken::CardBorder, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, PointCloudView, "hintText", hintText, ThemeToken::TextMuted, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, PointCloudView, "pointColor", pointColor, ThemeToken::Accent, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
