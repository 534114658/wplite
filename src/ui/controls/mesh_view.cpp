#include "ui/controls/mesh_view.h"

#include "ui/ui_util.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace wp {

namespace {

constexpr f32 kPiF = 3.14159265358979323846f;

// 相机结构/轨道参数与 PointCloudView 同款（两控件交互手感一致）
struct Cam {
    Vec3f pos;
    Vec3f right;
    Vec3f up;
    Vec3f fwd;
    f32 f = 0.0f; // 像素焦距
};

Cam MakeCam(const Vec3f& center, f32 yawDeg, f32 pitchDeg, f32 dist, f32 fovDeg, f32 viewH) {
    const f32 yaw = yawDeg * kPiF / 180.0f;
    const f32 pitch = pitchDeg * kPiF / 180.0f;
    const f32 cy = std::cos(yaw), sy = std::sin(yaw);
    const f32 cp = std::cos(pitch), sp = std::sin(pitch);
    const Vec3f off{ cp * sy * dist, -cp * cy * dist, sp * dist };
    Cam c;
    c.pos = Vec3f{ center.x + off.x, center.y + off.y, center.z + off.z };
    c.fwd = (Vec3f{ -off.x, -off.y, -off.z }).Normalized();
    c.right = Vec3f::Cross(c.fwd, Vec3f{ 0.0f, 0.0f, 1.0f }).Normalized();
    c.up = Vec3f::Cross(c.right, c.fwd);
    const f32 fov = std::clamp(fovDeg, 10.0f, 120.0f) * kPiF / 180.0f;
    c.f = (std::max(viewH, 1.0f) * 0.5f) / std::tan(fov * 0.5f);
    return c;
}

inline u8 ToU8(f32 v) { return static_cast<u8>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); }

// 主光方向（世界 +Z 朝上场景的顶光，略偏前）——偏移量固定的假定向光，够孪生预演看立体感
constexpr Vec3f kLightDir{ 0.35f, 0.30f, 0.89f };

// nice round step：让地面网格 1m/500mm/100mm… 这类整刻度
f32 NiceStep(f32 target) {
    const f32 p = std::pow(10.0f, std::floor(std::log10(std::max(target, 1.0e-6f))));
    const f32 r = target / p;
    const f32 m = r < 1.5f ? 1.0f : (r < 3.5f ? 2.0f : (r < 7.5f ? 5.0f : 10.0f));
    return m * p;
}

} // namespace

void MeshView::SetMesh(TriMesh mesh) {
    error_ = mesh.ok ? std::string() : mesh.error;

    // 展开三角形（每面常量法线：flat shading）
    triangles_.clear();
    triangles_.reserve(mesh.indices.size() / 3);
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vec3f& a = mesh.vertices[mesh.indices[i]];
        const Vec3f& b = mesh.vertices[mesh.indices[i + 1]];
        const Vec3f& c = mesh.vertices[mesh.indices[i + 2]];
        Tri t{ a, b, c, Vec3f::Cross(b - a, c - a).Normalized() };
        triangles_.push_back(t);
    }
    polylines_ = std::move(mesh.polylines);

    // 包围盒 → 取景参数
    const Box3f box = [&] {
        Box3f b;
        for (const auto& t : triangles_) {
            b.Add(t.a);
            b.Add(t.b);
            b.Add(t.c);
        }
        for (const auto& pl : polylines_) {
            for (const auto& p : pl) b.Add(p);
        }
        return b;
    }();
    if (!box.empty) {
        center_ = box.Center();
        radius_ = std::max(box.Radius(), 1.0e-4f);
    } else {
        center_ = Vec3f{};
        radius_ = 1.0f;
    }
    ResetView();
}

void MeshView::Clear() {
    triangles_.clear();
    polylines_.clear();
    error_.clear();
    center_ = Vec3f{};
    radius_ = 1.0f;
    yawDeg_ = 35.0f;
    pitchDeg_ = 25.0f;
    dist_ = 4.5f;
    drag_ = Drag::None;
    buffer_.clear();
    zbuf_.clear();
    bufW_ = bufH_ = 0;
    InvalidateMesh();
}

void MeshView::ResetView() {
    yawDeg_ = 35.0f;
    pitchDeg_ = 25.0f;
    const f32 fov = std::clamp(fovDeg, 10.0f, 120.0f) * kPiF / 180.0f;
    dist_ = radius_ / std::sin(fov * 0.5f) * 1.15f;
    dist_ = std::clamp(dist_, MinDist(), MaxDist());
    InvalidateMesh();
}

void MeshView::SetOrbit(f32 yawDeg, f32 pitchDeg) {
    yawDeg_ = yawDeg;
    pitchDeg_ = std::clamp(pitchDeg, -89.0f, 89.0f);
    InvalidateMesh();
}

void MeshView::InvalidateMesh() {
    needsRaster_ = true;
    bitmap_.reset();
    InvalidateVisual();
}

Size MeshView::MeasureOverride(Size available) {
    if (height > 0.0f) return Size{ available.w > 0.0f ? available.w : 320.0f, height };
    if (available.h > 0.0f && available.h < 1.0e5f) return Size{ available.w > 0.0f ? available.w : 320.0f, available.h };
    return Size{ available.w > 0.0f ? available.w : 320.0f, 240.0f };
}

// 折线段：投影两端 → DDA 逐像素画（带深度测试；depthBias 让线压在面之前）
void MeshView::DrawSegment(i32 w, i32 h, const Vec3f& worldA, const Vec3f& worldB, const u8 rgb[3],
                           bool depthTest) {
    const Cam cam = MakeCam(center_, yawDeg_, pitchDeg_, dist_, fovDeg, static_cast<f32>(h));
    const f32 cx = static_cast<f32>(w) * 0.5f;
    const f32 cy = static_cast<f32>(h) * 0.5f;
    const f32 nearZ = std::max(1.0e-4f, radius_ * 1.0e-3f);
    const f32 bias = radius_ * 3.0e-3f;

    auto project = [&](const Vec3f& p, f32& sx, f32& sy, f32& vz) -> bool {
        const Vec3f d = p - cam.pos;
        vz = Vec3f::Dot(d, cam.fwd);
        if (vz <= nearZ) return false;
        const f32 inv = cam.f / vz;
        sx = cx + Vec3f::Dot(d, cam.right) * inv;
        sy = cy - Vec3f::Dot(d, cam.up) * inv;
        return true;
    };

    f32 x0, y0, z0, x1, y1, z1;
    if (!project(worldA, x0, y0, z0) || !project(worldB, x1, y1, z1)) return;

    const i32 steps = std::max(std::abs(static_cast<i32>(std::lround(x1 - x0))),
                               std::abs(static_cast<i32>(std::lround(y1 - y0))));
    if (steps <= 0) {
        const i32 xi = static_cast<i32>(std::lround(x0));
        const i32 yi = static_cast<i32>(std::lround(y0));
        if (xi < 0 || xi >= w || yi < 0 || yi >= h) return;
        const f32 zz = z0 - bias;
        if (depthTest && zz >= zbuf_[static_cast<size_t>(yi) * static_cast<size_t>(w) + xi]) return;
        u8* px = &buffer_[(static_cast<size_t>(yi) * static_cast<size_t>(w) + xi) * 4u];
        px[0] = rgb[0];
        px[1] = rgb[1];
        px[2] = rgb[2];
        px[3] = 255;
        return;
    }
    const f32 invStep = 1.0f / static_cast<f32>(steps);
    for (i32 i = 0; i <= steps; ++i) {
        const f32 t = static_cast<f32>(i) * invStep;
        const f32 sx = x0 + (x1 - x0) * t;
        const f32 sy = y0 + (y1 - y0) * t;
        const f32 vz = z0 + (z1 - z0) * t - bias;
        const i32 xi = static_cast<i32>(std::lround(sx));
        const i32 yi = static_cast<i32>(std::lround(sy));
        if (xi < 0 || xi >= w || yi < 0 || yi >= h) continue;
        if (depthTest && vz >= zbuf_[static_cast<size_t>(yi) * static_cast<size_t>(w) + xi]) continue;
        zbuf_[static_cast<size_t>(yi) * static_cast<size_t>(w) + xi] =
            std::min(vz, zbuf_[static_cast<size_t>(yi) * static_cast<size_t>(w) + xi]);
        u8* px = &buffer_[(static_cast<size_t>(yi) * static_cast<size_t>(w) + xi) * 4u];
        px[0] = rgb[0];
        px[1] = rgb[1];
        px[2] = rgb[2];
        px[3] = 255;
    }
}

void MeshView::Rasterize(i32 w, i32 h) {
    const size_t npix = static_cast<size_t>(w) * static_cast<size_t>(h);
    buffer_.assign(npix * 4u, 0);
    zbuf_.assign(npix, std::numeric_limits<f32>::infinity());

    // 1) 底色
    const u8 bgB = ToU8(background.b), bgG = ToU8(background.g), bgR = ToU8(background.r);
    for (size_t i = 0; i < npix; ++i) {
        u8* px = &buffer_[i * 4u];
        px[0] = bgB;
        px[1] = bgG;
        px[2] = bgR;
        px[3] = 255;
    }

    // 2) 圆角外角透明（同 PointCloudView）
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
                            buffer_[(static_cast<size_t>(ys[ty]) * static_cast<size_t>(w) +
                                     static_cast<size_t>(xs[tx])) * 4u + 3u] = 0;
                }
            }
        }
    }

    if (!HasMesh()) return;

    const Cam cam = MakeCam(center_, yawDeg_, pitchDeg_, dist_, fovDeg, static_cast<f32>(h));
    const f32 cx = static_cast<f32>(w) * 0.5f;
    const f32 cy = static_cast<f32>(h) * 0.5f;
    const f32 nearZ = std::max(1.0e-4f, radius_ * 1.0e-3f);

    // 3) 地面网格（z=0 平面；先画，面会按深度正常遮挡它）
    if (showGrid && radius_ > 0.0f) {
        const f32 step = NiceStep(radius_ * 0.5f);
        const f32 extent = std::ceil((radius_ * 2.2f) / step) * step;
        const i32 lines = static_cast<i32>(std::lround(extent / step));
        const u8 gc[3] = { ToU8(gridColor.r), ToU8(gridColor.g), ToU8(gridColor.b) };
        const u8 ac[3] = { ToU8(gridAxisColor.r), ToU8(gridAxisColor.g), ToU8(gridAxisColor.b) };
        for (i32 i = -lines; i <= lines; ++i) {
            const f32 d = static_cast<f32>(i) * step;
            const Vec3f a1{ d, -extent, 0.0f }, b1{ d, extent, 0.0f };
            const Vec3f a2{ -extent, d, 0.0f }, b2{ extent, d, 0.0f };
            const bool axis = (i == 0);
            DrawSegment(w, h, axis ? Vec3f{ d, -extent, 0.0f } : a1, axis ? Vec3f{ d, extent, 0.0f } : b1,
                        axis ? ac : gc, true);
            DrawSegment(w, h, a2, b2, axis ? ac : gc, true);
        }
    }

    // 4) 三角形：投影 → 背面剔除 → bbox 扫描 + 重心坐标 + 1/vz 插值 → zbuf 写像素
    const u8 fr = ToU8(faceColor.r), fg = ToU8(faceColor.g), fb = ToU8(faceColor.b);
    for (const Tri& t : triangles_) {
        // 背面剔除：法线背向相机（中心视线夹角）→ 丢；双面兜底在着色处再翻一次
        const Vec3f mid = (t.a + t.b + t.c) * (1.0f / 3.0f);
        Vec3f n = t.n;
        if (Vec3f::Dot(n, cam.pos - mid) < 0.0f) continue;

        f32 sx[3], sy[3], vz[3], iw[3];
        bool ok = true;
        const Vec3f* vs[3] = { &t.a, &t.b, &t.c };
        for (i32 i = 0; i < 3; ++i) {
            const Vec3f d = *vs[i] - cam.pos;
            vz[i] = Vec3f::Dot(d, cam.fwd);
            if (vz[i] <= nearZ) {
                ok = false; // 有顶点在近面后：整面丢（不做裁剪，孪生场景不会切到相机）
                break;
            }
            const f32 inv = cam.f / vz[i];
            sx[i] = cx + Vec3f::Dot(d, cam.right) * inv;
            sy[i] = cy - Vec3f::Dot(d, cam.up) * inv;
            iw[i] = 1.0f / vz[i];
        }
        if (!ok) continue;

        // 光照：主光 + 相机方向补光（flat：整面一个颜色）
        const f32 diff = std::max(Vec3f::Dot(n, kLightDir), 0.0f);
        const f32 fill = std::max(-Vec3f::Dot(n, cam.fwd), 0.0f);
        const f32 shade = std::clamp(0.30f + 0.58f * diff + 0.20f * fill, 0.0f, 1.0f);
        // fr/fg/fb 是 0~255 字节：乘完 shade 直接取整（不能再过 ToU8——它只吃 0~1，
        // 踩过 clamp(96→1)*255=255 全白的坑）
        const u8 cr_ = static_cast<u8>(std::min(255.0f, fr * shade + 0.5f));
        const u8 cg = static_cast<u8>(std::min(255.0f, fg * shade + 0.5f));
        const u8 cb = static_cast<u8>(std::min(255.0f, fb * shade + 0.5f));

        // bbox（夹到视口）
        const f32 minX = std::min({ sx[0], sx[1], sx[2] });
        const f32 maxX = std::max({ sx[0], sx[1], sx[2] });
        const f32 minY = std::min({ sy[0], sy[1], sy[2] });
        const f32 maxY = std::max({ sy[0], sy[1], sy[2] });
        i32 x0 = std::max(0, static_cast<i32>(std::floor(minX)));
        i32 x1 = std::min(w - 1, static_cast<i32>(std::ceil(maxX)));
        i32 y0 = std::max(0, static_cast<i32>(std::floor(minY)));
        i32 y1 = std::min(h - 1, static_cast<i32>(std::ceil(maxY)));
        if (x0 > x1 || y0 > y1) continue;

        // 边函数（屏幕 y 朝下，保持同一绕向即可）
        const f32 e0x = sx[1] - sx[0], e0y = sy[1] - sy[0];
        const f32 e1x = sx[2] - sx[1], e1y = sy[2] - sy[1];
        const f32 e2x = sx[0] - sx[2], e2y = sy[0] - sy[2];
        const f32 area2 = e0x * (sy[2] - sy[0]) - e0y * (sx[2] - sx[0]);
        if (std::abs(area2) < 1.0e-9f) continue;
        const f32 invArea = 1.0f / area2;

        for (i32 y = y0; y <= y1; ++y) {
            const f32 py = static_cast<f32>(y) + 0.5f;
            f32* zrow = &zbuf_[static_cast<size_t>(y) * static_cast<size_t>(w)];
            u8* prow = &buffer_[static_cast<size_t>(y) * static_cast<size_t>(w) * 4u];
            for (i32 x = x0; x <= x1; ++x) {
                const f32 px = static_cast<f32>(x) + 0.5f;
                const f32 w0 = (e1x * (py - sy[1]) - e1y * (px - sx[1])) * invArea;
                const f32 w1 = (e2x * (py - sy[2]) - e2y * (px - sx[2])) * invArea;
                const f32 w2 = 1.0f - w0 - w1;
                if (std::isnan(w0) || std::isnan(w1) || std::isnan(w2)) continue;
                if (w0 < -1.0e-4f || w1 < -1.0e-4f || w2 < -1.0e-4f) continue;
                const f32 invZ = w0 * iw[0] + w1 * iw[1] + w2 * iw[2];
                const f32 vzPix = 1.0f / std::max(invZ, 1.0e-9f);
                if (vzPix < zrow[x]) {
                    zrow[x] = vzPix;
                    u8* pix = prow + static_cast<size_t>(x) * 4u;
                    pix[0] = cb;
                    pix[1] = cg;
                    pix[2] = cr_;
                    pix[3] = 255;
                }
            }
        }
    }

    // 5) 棱线（深色，压面 bias：背面的线被面挡住，正面的线浮在面上）
    {
        const u8 ec[3] = { ToU8(edgeColor.r), ToU8(edgeColor.g), ToU8(edgeColor.b) };
        for (const auto& pl : polylines_) {
            for (size_t i = 0; i + 1 < pl.size(); ++i) {
                DrawSegment(w, h, pl[i], pl[i + 1], ec, true);
            }
        }
    }
}

void MeshView::Render(Painter& p) {
    p.FillRoundRect(absBounds, cornerRadius, background);

    p.PushClip(absBounds);
    if (HasMesh() || HasError()) {
        const i32 w = std::max(1, static_cast<i32>(std::lround(absBounds.w)));
        const i32 h = std::max(1, static_cast<i32>(std::lround(absBounds.h)));
        if (w != bufW_ || h != bufH_) {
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
        }
        if (HasError()) {
            auto hint = ui::MakeText("网格错误：" + error_, 13.0f, false, 0.0f);
            p.DrawText(*hint, absBounds, hintText, HAlign::Center, VAlign::Middle);
        }
    } else {
        auto hint = ui::MakeText("未加载网格", 13.0f, false, 0.0f);
        p.DrawText(*hint, absBounds, hintText, HAlign::Center, VAlign::Middle);
    }
    p.PopClip();

    p.StrokeRoundRect(absBounds, cornerRadius, border, 1.0f);
}

void MeshView::OnPropertyChanged(const char* name) {
    Element::OnPropertyChanged(name);
    if (!name) return;
    if (std::strcmp(name, "fovDeg") == 0 || std::strcmp(name, "background") == 0 ||
        std::strcmp(name, "faceColor") == 0 || std::strcmp(name, "edgeColor") == 0 ||
        std::strcmp(name, "gridColor") == 0 || std::strcmp(name, "showGrid") == 0) {
        InvalidateMesh();
    }
}

bool MeshView::OnMouseDown(Point p) {
    if (!HasMesh()) return false;
    drag_ = Drag::Orbit;
    dragStart_ = p;
    yawStart_ = yawDeg_;
    pitchStart_ = pitchDeg_;
    centerStart_ = center_;
    return true;
}

bool MeshView::OnRightMouseDown(Point p) {
    if (!HasMesh()) return false;
    drag_ = Drag::Pan;
    dragStart_ = p;
    yawStart_ = yawDeg_;
    pitchStart_ = pitchDeg_;
    centerStart_ = center_;
    return true;
}

void MeshView::OnMouseMove(Point p, bool dragging) {
    if (drag_ == Drag::None || !dragging) return;
    const f32 dx = p.x - dragStart_.x;
    const f32 dy = p.y - dragStart_.y;
    if (drag_ == Drag::Orbit) {
        yawDeg_ = yawStart_ - dx * 0.4f;
        pitchDeg_ = std::clamp(pitchStart_ + dy * 0.4f, -89.0f, 89.0f);
    } else {
        const f32 viewH = std::max(1.0f, absBounds.h);
        const Cam cam = MakeCam(centerStart_, yawDeg_, pitchDeg_, dist_, fovDeg, viewH);
        const f32 perPx = dist_ / std::max(cam.f, 1.0e-3f);
        center_.x = centerStart_.x + (-cam.right.x * dx + cam.up.x * dy) * perPx;
        center_.y = centerStart_.y + (-cam.right.y * dx + cam.up.y * dy) * perPx;
        center_.z = centerStart_.z + (-cam.right.z * dx + cam.up.z * dy) * perPx;
    }
    InvalidateMesh();
}

void MeshView::OnMouseUp(Point) {
    if (drag_ == Drag::Orbit) drag_ = Drag::None;
}

void MeshView::OnRightMouseUp(Point) {
    if (drag_ == Drag::Pan) drag_ = Drag::None;
}

bool MeshView::OnMouseWheel(Point, i32 delta) {
    if (!HasMesh()) return false;
    const f32 factor = delta > 0 ? (1.0f / 1.15f) : 1.15f;
    const f32 next = std::clamp(dist_ * factor, MinDist(), MaxDist());
    if (next == dist_) return true;
    dist_ = next;
    InvalidateMesh();
    return true;
}

WP_TYPE_BEGIN(MeshView, "MeshView", Element)
    WP_PROP(ti, MeshView, "cornerRadius", cornerRadius, wp::Value::From(8.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, MeshView, "fovDeg", fovDeg, wp::Value::From(45.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, MeshView, "showGrid", showGrid, wp::Value::From(true), wp::Prop_AffectsRender);
    WP_PROP(ti, MeshView, "background", background, wp::Value::From(wp::Color{ 0.13f, 0.14f, 0.15f }), wp::Prop_AffectsRender);
    WP_PROP(ti, MeshView, "border", border, wp::Value::From(wp::Color{ 0.30f, 0.32f, 0.35f }), wp::Prop_AffectsRender);
    WP_PROP(ti, MeshView, "hintText", hintText, wp::Value::From(wp::Color{ 0.55f, 0.57f, 0.60f }), wp::Prop_AffectsRender);
    WP_PROP(ti, MeshView, "faceColor", faceColor, wp::Value::From(wp::Color{ 0.62f, 0.66f, 0.72f }), wp::Prop_AffectsRender);
    WP_PROP(ti, MeshView, "edgeColor", edgeColor, wp::Value::From(wp::Color{ 0.16f, 0.17f, 0.19f }), wp::Prop_AffectsRender);
    WP_PROP(ti, MeshView, "gridColor", gridColor, wp::Value::From(wp::Color{ 0.24f, 0.26f, 0.29f }), wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
