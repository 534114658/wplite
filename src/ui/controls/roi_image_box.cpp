#include "ui/controls/roi_image_box.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace wp {

// 交互对齐 C# 的 CvImageBox：
//   - 4 个角点手柄（白）   → 拖拽缩放，对角点固定
//   - 2 个旋转手柄（绿）   → 布置在互补轴上，长条形 ROI 也能有足够长的力臂
//   - 1 个中心点（蓝）     → 拖动整体平移
//   - 折线/多边形：每个顶点一个白点，拖顶点改顶点
namespace {
constexpr f32 kPi = 3.14159265358979f;
constexpr f32 kMinSizePx = 6.0f;      // 拖画/缩放的最小尺寸（图像像素）
constexpr f32 kArmPadPx = 30.0f;      // 旋转手柄离边的距离（屏幕像素）
constexpr f32 kArmMinPx = 50.0f;      // 旋转手柄力臂下限（屏幕像素）
constexpr f32 kDoubleClickSec = 0.5f; // 折线结束用的双击间隔（Windows 默认双击时间也是 500ms）
constexpr f32 kDoubleClickDistPx = 8.0f;

f32 NowSeconds() {
    using namespace std::chrono;
    return duration<f32>(steady_clock::now().time_since_epoch()).count();
}
} // namespace

RoiImageBox::RoiImageBox() {
    // 必须可聚焦：Enter 结束折线 / Esc 取消 / Backspace 撤销顶点都靠键盘事件，
    // 而 host 只把键消息发给 focused 元素（focusable 默认 false）。
    focusable = true;
}

std::vector<RoiRect> RoiImageBox::GetRois() const {
    std::vector<RoiRect> out;
    for (const auto& s : shapes_) {
        if (const RoiRect* r = s.AsRect()) out.push_back(*r);
    }
    return out;
}

void RoiImageBox::ClearRois() {
    shapes_.clear();
    selected_ = -1;
    drawing_ = -1;
    if (onRoisChanged) onRoisChanged();
    InvalidateVisual();
}

void RoiImageBox::RemoveSelected() {
    if (selected_ < 0 || selected_ >= static_cast<i32>(shapes_.size())) return;
    if (selected_ == drawing_) drawing_ = -1;
    shapes_.erase(shapes_.begin() + selected_);
    selected_ = -1;
    if (onRoisChanged) onRoisChanged();
    InvalidateVisual();
}

void RoiImageBox::AddRoi(const RoiRect& roi) {
    shapes_.push_back(RoiShape::MakeRect(roi));
    selected_ = static_cast<i32>(shapes_.size()) - 1;
    if (onRoisChanged) onRoisChanged();
    InvalidateVisual();
}

Point RoiImageBox::ToLocal(Point img, const RoiRect& r) const {
    const f32 rad = r.angleDeg * kPi / 180.0f;
    const f32 c = std::cos(rad), s = std::sin(rad);
    const f32 dx = img.x - r.center.x;
    const f32 dy = img.y - r.center.y;
    return Point{ dx * c + dy * s, -dx * s + dy * c }; // 逆旋转
}

Point RoiImageBox::ToImage(Point local, const RoiRect& r) const {
    const f32 rad = r.angleDeg * kPi / 180.0f;
    const f32 c = std::cos(rad), s = std::sin(rad);
    return Point{ r.center.x + local.x * c - local.y * s, r.center.y + local.x * s + local.y * c };
}

// 7 个手柄的图像坐标（对齐 C# 的 AddHandle 序列）
bool RoiImageBox::RectHandles(const RoiRect& r, Point out[7]) const {
    if (!HasImage()) return false;

    Point corners[4];
    r.Corners(corners);
    for (int i = 0; i < 4; ++i) out[i] = corners[i];

    // 旋转手柄的臂长按"屏幕像素"折回图像坐标，保证任何缩放下都够长、够点得中
    const f32 scale = ImageRectOnScreen().w / std::max(1.0f, ImageSize().w);
    const f32 invScale = 1.0f / std::max(0.0001f, scale);
    const f32 armMin = kArmMinPx * invScale;
    const f32 rad = r.angleDeg * kPi / 180.0f;

    // index 4：贴在上边外侧（局部 -Y），angle - 90°
    const f32 off0 = std::max(r.size.h * 0.5f + kArmPadPx * invScale, armMin);
    const f32 a0 = rad - kPi * 0.5f;
    out[4] = Point{ r.center.x + std::cos(a0) * off0, r.center.y + std::sin(a0) * off0 };

    // index 5：贴在右边外侧（局部 +X），angle
    const f32 off1 = std::max(r.size.w * 0.5f + kArmPadPx * invScale, armMin);
    out[5] = Point{ r.center.x + std::cos(rad) * off1, r.center.y + std::sin(rad) * off1 };

    // index 6：中心（整体平移）
    out[6] = r.center;
    return true;
}

i32 RoiImageBox::HitTestShape(Point imgP) const {
    if (!HasImage()) return -1;

    // 容差按屏幕像素折算：框线/轮廓本身很细，纯"内部命中"会点不中细线
    const f32 scale = ImageRectOnScreen().w / std::max(1.0f, ImageSize().w);
    const f32 tol = std::max(handleSize * 1.6f, 10.0f) / std::max(0.0001f, scale);

    for (i32 i = static_cast<i32>(shapes_.size()) - 1; i >= 0; --i) { // 后加的在上层
        const RoiShape& s = shapes_[static_cast<size_t>(i)];
        if (s.kind == RoiShape::Kind::Polyline) {
            // 折线：靠近轮廓 或 在闭合多边形内部
            if (s.DistanceTo(imgP) <= tol || s.Contains(imgP)) return i;
        } else {
            // 点 / 矩形 / 圆弧：只看轮廓距离（圆弧的 DistanceTo 已按扇区过滤）
            if (s.DistanceTo(imgP) <= tol) return i;
        }
    }
    return -1;
}

bool RoiImageBox::ArcHandles(const RoiArcData& a, Point out[5]) const {
    // 照抄 C#：内/外径手柄放在张角中点，起止角手柄放在内外径中线
    const f32 span = a.SpanDeg();
    const f32 mid = a.startAngleDeg + span * 0.5f;
    const f32 midR = (a.innerRadius + a.outerRadius) * 0.5f;

    out[0] = a.PointAt(a.innerRadius, mid);
    out[1] = a.PointAt(a.outerRadius, mid);
    out[2] = a.PointAt(midR, a.startAngleDeg);
    out[3] = a.PointAt(midR, a.endAngleDeg);
    out[4] = a.center;
    return true;
}

i32 RoiImageBox::HitTestHandle(Point imgP, i32 shapeIndex) const {
    if (shapeIndex < 0 || shapeIndex >= static_cast<i32>(shapes_.size()) || !HasImage()) return -1;

    const RoiShape& s = shapes_[static_cast<size_t>(shapeIndex)];

    // 容差按屏幕像素折算：太小的话点偏一点就落到"框内 → 平移"，手感像"手柄拉不动"
    const f32 scale = ImageRectOnScreen().w / std::max(1.0f, ImageSize().w);
    const f32 tolScreen = std::max(handleSize * 1.6f, 10.0f);
    const f32 tol = tolScreen / std::max(0.0001f, scale);
    const f32 tol2 = tol * tol;

    if (const RoiRect* rr = s.AsRect()) {
        Point handles[7];
        if (!RectHandles(*rr, handles)) return -1;

        // 中心点最后判：它离角点远，但旋转手柄可能压过来，让角点/旋转优先
        for (int i = 0; i < 6; ++i) {
            const f32 dx = imgP.x - handles[i].x;
            const f32 dy = imgP.y - handles[i].y;
            if (dx * dx + dy * dy <= tol2) return i;
        }
        const f32 dx = imgP.x - handles[6].x;
        const f32 dy = imgP.y - handles[6].y;
        const f32 tolCenter = (handleSize * 1.2f) / std::max(0.0001f, scale);
        if (dx * dx + dy * dy <= tolCenter * tolCenter) return 6;
        return -1;
    }

    if (const RoiArcData* a = s.AsArc()) {
        Point handles[5];
        if (!ArcHandles(*a, handles)) return -1;
        // 0 内径 / 1 外径 / 2 起始角 / 3 结束角 / 4 中心
        for (int i = 0; i < 4; ++i) {
            const f32 dx = imgP.x - handles[i].x;
            const f32 dy = imgP.y - handles[i].y;
            if (dx * dx + dy * dy <= tol2) return i;
        }
        const f32 dx = imgP.x - handles[4].x;
        const f32 dy = imgP.y - handles[4].y;
        const f32 tolCenter = (handleSize * 1.2f) / std::max(0.0001f, scale);
        if (dx * dx + dy * dy <= tolCenter * tolCenter) return 4;
        return -1;
    }

    return -1;
}

i32 RoiImageBox::HitTestVertex(Point imgP, i32 shapeIndex) const {
    if (shapeIndex < 0 || shapeIndex >= static_cast<i32>(shapes_.size()) || !HasImage()) return -1;

    const RoiShape& s = shapes_[static_cast<size_t>(shapeIndex)];
    if (s.kind != RoiShape::Kind::Polyline) return -1;

    const f32 scale = ImageRectOnScreen().w / std::max(1.0f, ImageSize().w);
    const f32 tol = std::max(handleSize * 1.6f, 10.0f) / std::max(0.0001f, scale);

    for (i32 i = 0; i < s.VertexCount(); ++i) {
        const Point v = s.Vertex(i);
        const f32 dx = imgP.x - v.x;
        const f32 dy = imgP.y - v.y;
        if (dx * dx + dy * dy <= tol * tol) return i;
    }
    return -1;
}

i32 RoiImageBox::HitTestEdgeInsert(Point imgP, i32 shapeIndex) const {
    if (shapeIndex < 0 || shapeIndex >= static_cast<i32>(shapes_.size()) || !HasImage()) return -1;

    const RoiShape& s = shapes_[static_cast<size_t>(shapeIndex)];
    const RoiPolylineData* poly = s.AsPoly();
    if (!poly || poly->points.size() < 2) return -1;

    const f32 scale = ImageRectOnScreen().w / std::max(1.0f, ImageSize().w);
    const f32 tol = std::max(handleSize * 1.4f, 9.0f) / std::max(0.0001f, scale);

    const auto& v = poly->points;
    const size_t segCount = poly->closed && v.size() >= 3 ? v.size() : v.size() - 1;
    for (size_t i = 0; i < segCount; ++i) {
        const Point a = v[i];
        const Point b = v[(i + 1) % v.size()];
        const Point mid{ (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f };
        const f32 dx = imgP.x - mid.x;
        const f32 dy = imgP.y - mid.y;
        if (dx * dx + dy * dy <= tol * tol) return static_cast<i32>(i);
    }
    return -1;
}

void RoiImageBox::EndPolyline() {
    if (drawing_ < 0 || drawing_ >= static_cast<i32>(shapes_.size())) {
        drawing_ = -1;
        return;
    }
    RoiShape& s = shapes_[static_cast<size_t>(drawing_)];
    const RoiPolylineData* poly = s.AsPoly();

    // 少于 2 个点的折线 / 少于 3 个点的多边形没有意义，丢弃
    const size_t need = (poly && poly->closed) ? 3 : 2;
    if (!poly || poly->points.size() < need) {
        shapes_.erase(shapes_.begin() + drawing_);
        if (selected_ == drawing_) selected_ = -1;
    } else {
        selected_ = drawing_; // 画完自动选中，方便马上拖顶点
    }
    drawing_ = -1;
    mode_ = Mode::None;
    if (onRoisChanged) onRoisChanged();
    NotifyDrawProgress();
    InvalidateVisual();
}

// ==================== 画笔掩膜 ====================
// 对齐 C# 的 _brushMask + StampBrush + StrokeTo：
//   - mask 是图像分辨率的 0/255 单通道，控件自己管；
//   - 预览是一张同尺寸 BGRA（红色 + 固定 alpha），落印时局部写，
//     Render 里整张贴上去（D2D 侧按缓冲地址缓存纹理，只重传内容）；
//   - 笔画按"步长 = 半径 * 0.4"插值落圆盘，快速拖动也不会断成一串点。

void RoiImageBox::EnsureMask() {
    if (!HasImage()) return;
    const u32 w = static_cast<u32>(ImageSize().w);
    const u32 h = static_cast<u32>(ImageSize().h);
    if (w == 0 || h == 0) return;
    if (w == maskW_ && h == maskH_ && !brushMask_.empty()) return;

    maskW_ = w;
    maskH_ = h;
    brushMask_.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    maskPreview_.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 0);
    // 缓冲刚重建：整张都要重传（地址可能被复用，光靠指针识别不出内容已变）
    maskDirty_ = Rect{ 0.0f, 0.0f, static_cast<f32>(w), static_cast<f32>(h) };
}

void RoiImageBox::ClearBrushMask() {
    std::fill(brushMask_.begin(), brushMask_.end(), static_cast<u8>(0));
    std::fill(maskPreview_.begin(), maskPreview_.end(), static_cast<u8>(0));
    // 整张都变了，下一帧必须全量重传
    maskDirty_ = Rect{ 0.0f, 0.0f, static_cast<f32>(maskW_), static_cast<f32>(maskH_) };
    painting_ = false;
    InvalidateVisual();
}

void RoiImageBox::StampBrush(Point c, f32 radius, bool erase) {
    EnsureMask();
    if (brushMask_.empty() || maskW_ == 0 || maskH_ == 0) return;

    const int w = static_cast<int>(maskW_);
    const int h = static_cast<int>(maskH_);
    const int x0 = std::max(0, static_cast<int>(std::floor(c.x - radius)));
    const int x1 = std::min(w - 1, static_cast<int>(std::ceil(c.x + radius)));
    const int y0 = std::max(0, static_cast<int>(std::floor(c.y - radius)));
    const int y1 = std::min(h - 1, static_cast<int>(std::ceil(c.y + radius)));
    if (x1 < x0 || y1 < y0) return;

    // 预览色：C# 用的是预乘 Pbgra32 (B=26,G=26,R=110,A=110)
    const u8 pb = 26, pg = 26, pr = 110, pa = 110;
    const f32 r2 = radius * radius;

    for (int y = y0; y <= y1; ++y) {
        const f32 dy = static_cast<f32>(y) + 0.5f - c.y;
        for (int x = x0; x <= x1; ++x) {
            const f32 dx = static_cast<f32>(x) + 0.5f - c.x;
            if (dx * dx + dy * dy > r2) continue;

            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            brushMask_[i] = erase ? static_cast<u8>(0) : static_cast<u8>(255);
            u8* px = &maskPreview_[i * 4];
            if (erase) {
                px[0] = px[1] = px[2] = px[3] = 0;
            } else {
                px[0] = pb;
                px[1] = pg;
                px[2] = pr;
                px[3] = pa;
            }
        }
    }

    // 累积脏矩形：整笔只重传"这一笔覆盖的范围"，而不是每帧整张上传
    const Rect stamp{ static_cast<f32>(x0), static_cast<f32>(y0), static_cast<f32>(x1 - x0 + 1),
                      static_cast<f32>(y1 - y0 + 1) };
    if (maskDirty_.w <= 0.0f || maskDirty_.h <= 0.0f) {
        maskDirty_ = stamp;
    } else {
        const f32 nx0 = std::min(maskDirty_.x, stamp.x);
        const f32 ny0 = std::min(maskDirty_.y, stamp.y);
        const f32 nx1 = std::max(maskDirty_.x + maskDirty_.w, stamp.x + stamp.w);
        const f32 ny1 = std::max(maskDirty_.y + maskDirty_.h, stamp.y + stamp.h);
        maskDirty_ = Rect{ nx0, ny0, nx1 - nx0, ny1 - ny0 };
    }
    InvalidateVisual();
}

void RoiImageBox::StrokeTo(Point img) {
    if (!painting_) return;
    if (brushErasing_ && brushMask_.empty()) {
        brushLast_ = img;
        return;
    }

    const f32 r = std::max(1.0f, brushRadius);
    const f32 dx = img.x - brushLast_.x;
    const f32 dy = img.y - brushLast_.y;
    const f32 dist = std::sqrt(dx * dx + dy * dy);
    const f32 step = std::max(1.0f, r * 0.4f); // 步长 < 半径 → 相邻圆盘无缝衔接
    const int n = std::max(1, static_cast<int>(std::ceil(dist / step)));

    for (int i = 1; i <= n; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(n);
        StampBrush(Point{ brushLast_.x + dx * t, brushLast_.y + dy * t }, r, brushErasing_);
    }
    brushLast_ = img;
}

void RoiImageBox::EraseAt(Point screenPoint) {
    if (!HasImage()) return;
    EnsureMask();
    StampBrush(ScreenToImage(screenPoint), std::max(1.0f, brushRadius), true);
}

void RoiImageBox::AddMagicWandPositive(Point img) {
    mwPositive_.push_back(img);
    if (onMagicWandChanged) onMagicWandChanged();
    InvalidateVisual();
}

void RoiImageBox::AddMagicWandNegative(Point img) {
    mwNegative_.push_back(img);
    if (onMagicWandChanged) onMagicWandChanged();
    InvalidateVisual();
}

void RoiImageBox::ClearMagicWandSamples() {
    mwPositive_.clear();
    mwNegative_.clear();
    if (onMagicWandChanged) onMagicWandChanged();
    InvalidateVisual();
}

void RoiImageBox::RenderBrushMask(Painter& p) {
    if (maskPreview_.empty() || maskW_ == 0 || maskH_ == 0) return;
    const Rect dst = ImageRectOnScreen();

    // 只重传这一帧变化的像素块（画笔拖动时通常就是几个圆盘的范围）
    const Rect dirty = maskDirty_;
    maskDirty_ = Rect{};
    p.DrawBgra(maskPreview_.data(), maskW_, maskH_, dst, 1.0f, dirty.w > 0.0f ? &dirty : nullptr);
}

void RoiImageBox::RenderStatusBar(Painter& p) const {
    if (!HasImage()) return;

    // 贴控件底部的一条，高度 22。C# 的 PART_StatusInfo / PART_StatusPos 也是这么摆的：
    // 左段"尺寸 · ROI 数 · 工具"，右段"鼠标图像坐标 · 像素值 · 缩放"。
    constexpr f32 kBarH = 22.0f;
    const Rect bar{ absBounds.x, absBounds.y + absBounds.h - kBarH, absBounds.w, kBarH };

    p.FillRect(bar, Color{ 0.0f, 0.0f, 0.0f, 0.55f });

    static const char* kToolNames[8] = { "Move",     "Point", "Polyline", "RotatedRect",
                                         "Arc",      "Brush", "Polygon",  "MagicWand" };
    const char* toolName = (tool >= 0 && tool < 8) ? kToolNames[tool] : "?";

    const Size sz = ImageSize();
    char left[160];
    std::snprintf(left, sizeof(left), "%dx%d  ROI:%d  Tool:%s", static_cast<int>(sz.w), static_cast<int>(sz.h),
                  static_cast<int>(shapes_.size()), toolName);

    // 右段：坐标 + 像素值（灰度图显示 L，彩色显示 RGB）+ 缩放百分比
    const i32 px = static_cast<i32>(std::lround(hoverImg_.x));
    const i32 py = static_cast<i32>(std::lround(hoverImg_.y));
    u8 b = 0, g = 0, r = 0;
    char right[192];
    if (TryReadPixel(px, py, b, g, r)) {
        if (b == g && g == r) {
            std::snprintf(right, sizeof(right), "X:%.1f Y:%.1f | L:%d   %d%%", static_cast<double>(hoverImg_.x),
                          static_cast<double>(hoverImg_.y), static_cast<int>(b),
                          static_cast<int>(std::lround(DisplayScale() * 100.0f)));
        } else {
            std::snprintf(right, sizeof(right), "X:%.1f Y:%.1f | R:%d G:%d B:%d   %d%%",
                          static_cast<double>(hoverImg_.x), static_cast<double>(hoverImg_.y), static_cast<int>(r),
                          static_cast<int>(g), static_cast<int>(b),
                          static_cast<int>(std::lround(DisplayScale() * 100.0f)));
        }
    } else {
        std::snprintf(right, sizeof(right), "X:%.1f Y:%.1f | L:--   %d%%", static_cast<double>(hoverImg_.x),
                      static_cast<double>(hoverImg_.y), static_cast<int>(std::lround(DisplayScale() * 100.0f)));
    }

    const Color fg = Color{ 0.86f, 0.87f, 0.90f, 1.0f };
    auto l = ui::MakeText(left, 11.0f, false, 0.0f);
    p.DrawText(*l, Rect{ bar.x + 8.0f, bar.y, bar.w * 0.55f, bar.h }, fg, HAlign::Left, VAlign::Middle);
    auto rt = ui::MakeText(right, 11.0f, false, 0.0f);
    p.DrawText(*rt, Rect{ bar.x + bar.w * 0.45f, bar.y, bar.w * 0.55f - 8.0f, bar.h }, fg, HAlign::Right,
               VAlign::Middle);
}

void RoiImageBox::NotifyDrawProgress() {    if (!onDrawProgress) return;
    size_t n = 0;
    if (drawing_ >= 0 && drawing_ < static_cast<i32>(shapes_.size())) {
        if (const RoiPolylineData* poly = shapes_[static_cast<size_t>(drawing_)].AsPoly()) n = poly->points.size();
    }
    onDrawProgress(n); // n == 0 表示"没有未完成的折线"，应用层据此恢复默认提示
}

void RoiImageBox::UndoVertex() {
    if (drawing_ < 0 || drawing_ >= static_cast<i32>(shapes_.size())) {
        drawing_ = -1;
        return;
    }

    RoiPolylineData* poly = shapes_[static_cast<size_t>(drawing_)].AsPoly();
    if (!poly || poly->points.empty()) return;

    poly->points.pop_back();
    if (poly->points.empty()) {
        // 撤空了：整条折线取消（和 C# UndoPolyPoint 一致）
        shapes_.erase(shapes_.begin() + drawing_);
        if (selected_ == drawing_) selected_ = -1;
        drawing_ = -1;
        mode_ = Mode::None;
        if (onRoisChanged) onRoisChanged();
    }
    NotifyDrawProgress();
    InvalidateVisual();
}

void RoiImageBox::RenderShape(Painter& p, const RoiShape& s, bool selected, bool drawing) const {
    // const 方法里画图：ImageToScreen 是 const ✓
    // 绘制中的折线用绿色 + 更粗，和"已结束"（橙/蓝）区分开——
    // 否则按下 Enter 后画面没变化，用户会以为没结束，继续乱点。
    const Color drawingColor = Color{ 0.15f, 0.85f, 0.35f, 1.0f };
    const Color color = drawing ? drawingColor : (selected ? selectedColor : roiColor);
    const f32 lw = (selected || drawing) ? 2.0f : 1.5f;

    switch (s.kind) {
    case RoiShape::Kind::Point: {
        const Point c = const_cast<RoiImageBox*>(this)->ImageToScreen(s.pt.center);
        const f32 r = 4.0f;
        p.FillCircle(c, r, color);
        p.StrokeLine(Point{ c.x - 9.0f, c.y }, Point{ c.x + 9.0f, c.y }, color, 1.0f);
        p.StrokeLine(Point{ c.x, c.y - 9.0f }, Point{ c.x, c.y + 9.0f }, color, 1.0f);
        break;
    }

    case RoiShape::Kind::Polyline: {
        const auto& v = s.poly.points;
        if (v.empty()) break;

        for (size_t i = 0; i + 1 < v.size(); ++i) {
            p.StrokeLine(const_cast<RoiImageBox*>(this)->ImageToScreen(v[i]),
                         const_cast<RoiImageBox*>(this)->ImageToScreen(v[i + 1]), color, lw);
        }
        if (s.poly.closed && v.size() >= 3) {
            p.StrokeLine(const_cast<RoiImageBox*>(this)->ImageToScreen(v.back()),
                         const_cast<RoiImageBox*>(this)->ImageToScreen(v.front()), color, lw);
        }

        if (selected) {
            const f32 r = handleSize * 0.5f;
            for (const auto& img : v) {
                const Point sp = const_cast<RoiImageBox*>(this)->ImageToScreen(img);
                p.FillCircle(sp, r + 1.6f, Color{ 1.0f, 1.0f, 1.0f, 0.95f });
                p.FillCircle(sp, r, handleColor);
            }
            // 边中点：拖出来可以插入新顶点（C# 的 EdgeInsert 手柄）
            if (v.size() >= 2) {
                const size_t segCount = s.poly.closed && v.size() >= 3 ? v.size() : v.size() - 1;
                for (size_t i = 0; i < segCount; ++i) {
                    const Point a = v[i];
                    const Point b = v[(i + 1) % v.size()];
                    const Point com = const_cast<RoiImageBox*>(this)->ImageToScreen(
                        Point{ (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f });
                    const f32 rm = handleSize * 0.35f;
                    Color soft = handleColor;
                    soft.a = 0.75f;
                    p.FillCircle(com, rm, soft);
                }
            }
        }
        break;
    }

    case RoiShape::Kind::RotatedRect: {
        const RoiRect& rr = s.rect;
        Point corners[4];
        rr.Corners(corners);
        for (int k = 0; k < 4; ++k) {
            const Point a = const_cast<RoiImageBox*>(this)->ImageToScreen(corners[k]);
            const Point b = const_cast<RoiImageBox*>(this)->ImageToScreen(corners[(k + 1) % 4]);
            p.StrokeLine(a, b, color, lw);
        }
        if (!selected) break;

        Point handles[7];
        if (!RectHandles(rr, handles)) break;

        // 旋转手柄到框的引线（让人看出这两个绿点是"拧角度"用的，不是独立标记）
        p.StrokeLine(const_cast<RoiImageBox*>(this)->ImageToScreen(handles[4]),
                     const_cast<RoiImageBox*>(this)->ImageToScreen(
                         ToImage(Point{ 0.0f, -rr.size.h * 0.5f }, rr)),
                     color, 1.0f);
        p.StrokeLine(const_cast<RoiImageBox*>(this)->ImageToScreen(handles[5]),
                     const_cast<RoiImageBox*>(this)->ImageToScreen(ToImage(Point{ rr.size.w * 0.5f, 0.0f }, rr)),
                     color, 1.0f);

        // 4 个角点：白色
        for (int k = 0; k < 4; ++k) {
            const Point sp = const_cast<RoiImageBox*>(this)->ImageToScreen(handles[k]);
            const f32 r = handleSize * 0.5f;
            p.FillCircle(sp, r + 1.2f, color);
            p.FillCircle(sp, r, handleColor);
        }
        // 2 个旋转手柄：绿色内芯 + 白色外圈（纯绿在浅色/彩色背景上几乎看不见）
        for (int k = 4; k < 6; ++k) {
            const Point sp = const_cast<RoiImageBox*>(this)->ImageToScreen(handles[k]);
            const f32 r = handleSize * 0.5f;
            p.FillCircle(sp, r + 1.6f, Color{ 1.0f, 1.0f, 1.0f, 0.95f });
            p.FillCircle(sp, r, rotateHandleColor);
        }
        // 中心点：蓝色（拖动平移），同样带白圈
        {
            const Point sp = const_cast<RoiImageBox*>(this)->ImageToScreen(handles[6]);
            const f32 r = handleSize * 0.45f;
            p.FillCircle(sp, r + 1.6f, Color{ 1.0f, 1.0f, 1.0f, 0.95f });
            p.FillCircle(sp, r, centerDotColor);
        }
        break;
    }

    case RoiShape::Kind::Arc: {
        // 环形扇区：交给 Painter 用真圆弧段画（D2D AddArc，等价于 WPF 的 ArcTo），
        // 不再按 4° 一段折线逼近——那样大半径下能看出棱角。
        const RoiArcData& a = s.arc;
        // Painter 画在屏幕坐标系里，所以半径也要跟着缩放（center 走 ImageToScreen）
        const f32 scale = const_cast<RoiImageBox*>(this)->ImageRectOnScreen().w /
                          std::max(1.0f, const_cast<RoiImageBox*>(this)->ImageSize().w);
        p.StrokeAnnulus(const_cast<RoiImageBox*>(this)->ImageToScreen(a.center), a.innerRadius * scale,
                        a.outerRadius * scale, a.startAngleDeg, a.SpanDeg(), color, lw);

        if (!selected) break;

        Point handles[5];
        if (!ArcHandles(a, handles)) break;

        const f32 r = handleSize * 0.5f;
        // 内径 / 外径：白色方块（用圆点，和角点区分靠颜色）
        for (int k = 0; k < 2; ++k) {
            const Point sp = const_cast<RoiImageBox*>(this)->ImageToScreen(handles[k]);
            p.FillCircle(sp, r + 1.2f, color);
            p.FillCircle(sp, r, handleColor);
        }
        // 起始角 / 结束角：绿色内芯（和矩形的旋转手柄同色，语义都是"拧角度"）
        for (int k = 2; k < 4; ++k) {
            const Point sp = const_cast<RoiImageBox*>(this)->ImageToScreen(handles[k]);
            p.FillCircle(sp, r + 1.6f, Color{ 1.0f, 1.0f, 1.0f, 0.95f });
            p.FillCircle(sp, r, rotateHandleColor);
        }
        // 中心点：蓝色（拖动平移）
        {
            const Point sp = const_cast<RoiImageBox*>(this)->ImageToScreen(handles[4]);
            const f32 rc = handleSize * 0.45f;
            p.FillCircle(sp, rc + 1.6f, Color{ 1.0f, 1.0f, 1.0f, 0.95f });
            p.FillCircle(sp, rc, centerDotColor);
        }
        break;
    }
    }
}

void RoiImageBox::Render(Painter& p) {
    ImageView::Render(p);
    if (!HasImage()) return;

    p.PushClip(absBounds);
    // 画笔掩膜在 ROI 之下（它是"底图上的涂抹"，不是形状）
    RenderBrushMask(p);

    for (size_t i = 0; i < shapes_.size(); ++i) {
        RenderShape(p, shapes_[i], static_cast<i32>(i) == selected_, static_cast<i32>(i) == drawing_);
    }

    // 魔棒样本点：绿 = 正样本，红 = 负样本
    {
        const f32 r = 4.5f;
        for (const auto& img : mwPositive_) {
            const Point sp = ImageToScreen(img);
            p.FillCircle(sp, r + 1.5f, Color{ 1.0f, 1.0f, 1.0f, 0.9f });
            p.FillCircle(sp, r, Color{ 0.10f, 0.80f, 0.30f, 1.0f });
        }
        for (const auto& img : mwNegative_) {
            const Point sp = ImageToScreen(img);
            p.FillCircle(sp, r + 1.5f, Color{ 1.0f, 1.0f, 1.0f, 0.9f });
            p.FillCircle(sp, r, Color{ 0.92f, 0.20f, 0.20f, 1.0f });
        }
    }

    // 绘制中：从最后一个顶点拖一条半透明预览线到鼠标位置，让人知道"下一个点会连到这里"
    if (drawing_ >= 0 && drawing_ < static_cast<i32>(shapes_.size())) {
        if (const RoiPolylineData* poly = shapes_[static_cast<size_t>(drawing_)].AsPoly()) {
            if (!poly->points.empty()) {
                Color preview = Color{ 0.15f, 0.85f, 0.35f, 1.0f };
                preview.a = 0.6f;
                p.StrokeLine(ImageToScreen(poly->points.back()), ImageToScreen(hoverImg_), preview, 1.2f);
            }
        }
    }
    p.PopClip();

    // 状态条画在裁剪之外：它是控件边框的一部分，不该被图像区域裁掉
    RenderStatusBar(p);
}

bool RoiImageBox::OnMouseDown(Point p) {
    if (!editable || !HasImage()) return ImageView::OnMouseDown(p); // 不可编辑时退化成平移视图

    const Point img = ScreenToImage(p);
    const f32 now = NowSeconds();
    const f32 clickDt = (lastClickTime_ >= 0.0f) ? (now - lastClickTime_) : 999.0f;
    const bool nearLast =
        std::fabs(img.x - lastClickPos_.x) < kDoubleClickDistPx && std::fabs(img.y - lastClickPos_.y) < kDoubleClickDistPx;
    const bool doubleClick = clickDt < kDoubleClickSec && nearLast;
    lastClickTime_ = now;
    lastClickPos_ = img;

    // 1) 先摸选中形状的手柄 / 顶点 / 边中点
    if (selected_ >= 0 && selected_ < static_cast<i32>(shapes_.size())) {
        const i32 handle = HitTestHandle(img, selected_);
        if (handle >= 0) {
            activeShape_ = selected_;
            activeHandle_ = handle;
            dragStartImg_ = img;

            const RoiShape& sel = shapes_[static_cast<size_t>(selected_)];
            if (const RoiRect* rr = sel.AsRect()) {
                if (handle <= 3) mode_ = Mode::Resize;
                else if (handle <= 5) mode_ = Mode::Rotate;
                else mode_ = Mode::Move;
                dragOriginal_ = *rr;
            } else if (sel.kind == RoiShape::Kind::Arc) {
                // 0 内径 / 1 外径 / 2 起始角 / 3 结束角 / 4 中心
                switch (handle) {
                case 0: mode_ = Mode::ArcInner; break;
                case 1: mode_ = Mode::ArcOuter; break;
                case 2: mode_ = Mode::ArcStart; break;
                case 3: mode_ = Mode::ArcEnd; break;
                default: mode_ = Mode::Move; break;
                }
            } else {
                mode_ = Mode::Move;
            }
            return true;
        }

        const i32 vertex = HitTestVertex(img, selected_);
        if (vertex >= 0) {
            mode_ = Mode::VertexMove;
            activeShape_ = selected_;
            activeVertex_ = vertex;
            dragStartImg_ = img;
            return true;
        }

        const i32 edge = HitTestEdgeInsert(img, selected_);
        if (edge >= 0) {
            // 在边中点按下 = 插入一个新顶点，并立即进入拖拽
            RoiShape& s = shapes_[static_cast<size_t>(selected_)];
            if (RoiPolylineData* poly = s.AsPoly()) {
                const size_t i0 = static_cast<size_t>(edge);
                const size_t i1 = (i0 + 1) % poly->points.size();
                const Point mid{ (poly->points[i0].x + poly->points[i1].x) * 0.5f,
                                 (poly->points[i0].y + poly->points[i1].y) * 0.5f };
                poly->points.insert(poly->points.begin() + static_cast<i32>(i0) + 1, mid);
                mode_ = Mode::VertexMove;
                activeShape_ = selected_;
                activeVertex_ = static_cast<i32>(i0) + 1;
                dragStartImg_ = img;
                InvalidateVisual();
                return true;
            }
        }
    }

    // 2) 命中某个形状本体 → 选中并平移
    const i32 hit = HitTestShape(img);
    if (hit >= 0) {
        selected_ = hit;
        if (drawing_ >= 0 && drawing_ != hit) EndPolyline(); // 点别的形状 = 结束当前折线
        activeShape_ = hit;
        activeHandle_ = -1;
        activeVertex_ = -1;
        mode_ = Mode::Move;
        dragStartImg_ = img;
        if (const RoiRect* rr = shapes_[static_cast<size_t>(hit)].AsRect()) dragOriginal_ = *rr;
        InvalidateVisual();
        return true;
    }

    // 3) 空白处 → 按当前工具创建
    if (tool == 5) { // 画笔：开始一笔（左键涂）
        painting_ = true;
        brushErasing_ = false;
        brushLast_ = img;
        StampBrush(img, std::max(1.0f, brushRadius), false);
        return true;
    }
    if (tool == 7) { // 魔棒：左键加正样本点
        AddMagicWandPositive(img);
        return true;
    }

    if (tool == 2 || tool == 6) { // 折线 / 多边形：连续点击加点，双击结束
        if (doubleClick && drawing_ >= 0) {
            EndPolyline();
            return true;
        }
        if (drawing_ < 0 || drawing_ >= static_cast<i32>(shapes_.size())) {
            RoiShape s = RoiShape::MakePolyline(tool == 6);
            s.poly.points.push_back(img);
            shapes_.push_back(s);
            drawing_ = static_cast<i32>(shapes_.size()) - 1;
            selected_ = drawing_;
        } else {
            if (RoiPolylineData* poly = shapes_[static_cast<size_t>(drawing_)].AsPoly()) {
                poly->points.push_back(img);
            }
        }
        mode_ = Mode::PolyDraw;
        hoverImg_ = img;
        NotifyDrawProgress(); // 让状态栏实时显示"绘制中：N 个顶点"
        InvalidateVisual();
        return true;
    }

    if (tool == 1) { // 点 ROI
        shapes_.push_back(RoiShape::MakePoint(img));
        selected_ = static_cast<i32>(shapes_.size()) - 1;
        if (onRoisChanged) onRoisChanged();
        InvalidateVisual();
        return true;
    }

    if (tool == 3) { // 旋转矩形：拖画
        if (drawing_ >= 0) EndPolyline();
        // 先放一个最小矩形占位，拖动时再按对角拉伸（和圆弧创建保持一致：
        // 按下即建形状，避免"拖动中才建 → 松开前 onRoisChanged 没触发"）
        RoiRect r;
        r.center = img;
        r.size = Size{ kMinSizePx, kMinSizePx };
        r.angleDeg = 0.0f;
        shapes_.push_back(RoiShape::MakeRect(r));
        selected_ = static_cast<i32>(shapes_.size()) - 1;
        activeShape_ = selected_;
        activeHandle_ = -1;
        mode_ = Mode::Create;
        dragStartImg_ = img;
        InvalidateVisual();
        return true;
    }

    if (tool == 4) { // 圆弧：按下点即圆心，拖动定外径（对齐 C# RoiArc 创建）
        if (drawing_ >= 0) EndPolyline();
        shapes_.push_back(RoiShape::MakeArc(img));
        selected_ = static_cast<i32>(shapes_.size()) - 1;
        activeShape_ = selected_;
        activeHandle_ = -1;
        mode_ = Mode::Create;
        dragStartImg_ = img;
        if (onRoisChanged) onRoisChanged();
        InvalidateVisual();
        return true;
    }

    // 其他工具（画笔/魔棒）暂不支持，交给基类（等于拖拽平移）
    return ImageView::OnMouseDown(p);
}

void RoiImageBox::OnMouseMove(Point p, bool dragging) {
    // 状态条要显示实时坐标：无条件跟踪并重绘（不只是拖拽中）
    const Point img = ScreenToImage(p);
    const bool moved = std::fabs(img.x - hoverImg_.x) > 0.05f || std::fabs(img.y - hoverImg_.y) > 0.05f;
    if (moved) {
        hoverImg_ = img;
        InvalidateVisual();
    }

    // 画笔：拖动中持续落印（不依赖 dragging 标志，右键擦除也要能跟手）
    if (painting_) {
        StrokeTo(img);
        return;
    }

    // 非拖拽：只做上面的坐标跟踪，没有其他事可做
    if (!dragging) return;
    if (mode_ == Mode::None) return;

    const bool validShape = activeShape_ >= 0 && activeShape_ < static_cast<i32>(shapes_.size());

    switch (mode_) {
    case Mode::Create: {
        if (!validShape) break;

        // 圆弧：拖出外径，内径保持 50%（和 C# 默认比例一致）
        if (RoiArcData* a = shapes_[static_cast<size_t>(activeShape_)].AsArc()) {
            const f32 dx = img.x - dragStartImg_.x;
            const f32 dy = img.y - dragStartImg_.y;
            const f32 r = std::sqrt(dx * dx + dy * dy);
            if (r >= kMinSizePx) {
                a->outerRadius = r;
                a->innerRadius = r * 0.5f;
            }
            break;
        }

        RoiRect r;
        r.center = Point{ (dragStartImg_.x + img.x) * 0.5f, (dragStartImg_.y + img.y) * 0.5f };
        r.size = Size{ std::fabs(img.x - dragStartImg_.x), std::fabs(img.y - dragStartImg_.y) };
        r.angleDeg = 0.0f;
        if (r.size.w >= kMinSizePx && r.size.h >= kMinSizePx) {
            if (RoiRect* rr = shapes_[static_cast<size_t>(activeShape_)].AsRect()) {
                *rr = r;
            }
        }
        break;
    }
    case Mode::Move: {
        if (!validShape) break;
        RoiShape& s = shapes_[static_cast<size_t>(activeShape_)];
        const f32 dx = img.x - dragStartImg_.x;
        const f32 dy = img.y - dragStartImg_.y;
        if (RoiRect* rr = s.AsRect()) {
            rr->center = Point{ dragOriginal_.center.x + dx, dragOriginal_.center.y + dy };
        } else {
            // 折线/点：从拖动起点整体平移（先回到原点再位移，避免累积误差）
            s.Translate(dx, dy);
            dragStartImg_ = img; // 逐帧增量，等价于整体平移
        }
        break;
    }
    case Mode::VertexMove: {
        if (!validShape) break;
        RoiShape& s = shapes_[static_cast<size_t>(activeShape_)];
        if (RoiPolylineData* poly = s.AsPoly()) {
            if (activeVertex_ >= 0 && activeVertex_ < static_cast<i32>(poly->points.size())) {
                poly->points[static_cast<size_t>(activeVertex_)] = img;
            }
        } else if (s.kind == RoiShape::Kind::Point) {
            s.pt.center = img;
        }
        break;
    }
    case Mode::Resize: {
        if (!validShape) break;
        RoiRect* r = shapes_[static_cast<size_t>(activeShape_)].AsRect();
        if (!r) break;
        // 照抄 C#：以"对角点"为锚，把鼠标在旧角度下投影到本地轴，得到新的宽高
        Point corners[4];
        dragOriginal_.Corners(corners);
        const Point anchor = corners[(activeHandle_ + 2) % 4];

        const f32 a = dragOriginal_.angleDeg * kPi / 180.0f;
        const f32 cs = std::cos(a), sn = std::sin(a);
        const f32 dX = img.x - anchor.x;
        const f32 dY = img.y - anchor.y;
        const f32 lx = dX * cs + dY * sn;
        const f32 ly = -dX * sn + dY * cs;

        r->size = Size{ std::max(kMinSizePx, std::fabs(lx)), std::max(kMinSizePx, std::fabs(ly)) };
        r->center = Point{ anchor.x + (cs * lx - sn * ly) * 0.5f, anchor.y + (sn * lx + cs * ly) * 0.5f };
        break;
    }

    // ---- 圆弧的四个手柄（对齐 C# UpdateHandle 的 ArcInner/ArcOuter/ArcStart/ArcEnd）----
    case Mode::ArcInner:
    case Mode::ArcOuter: {
        if (!validShape) break;
        RoiArcData* a = shapes_[static_cast<size_t>(activeShape_)].AsArc();
        if (!a) break;
        const f32 dx = img.x - a->center.x;
        const f32 dy = img.y - a->center.y;
        const f32 dist = std::sqrt(dx * dx + dy * dy);

        if (mode_ == Mode::ArcOuter) {
            a->outerRadius = std::max(1.0f, dist);
            // 外径不许穿过内径，留 1px 余量
            if (a->innerRadius > a->outerRadius - 1.0f) a->innerRadius = std::max(0.0f, a->outerRadius - 1.0f);
        } else {
            a->innerRadius = std::max(0.0f, dist);
            if (a->innerRadius > a->outerRadius - 1.0f) a->innerRadius = std::max(0.0f, a->outerRadius - 1.0f);
        }
        break;
    }

    case Mode::ArcStart:
    case Mode::ArcEnd: {
        if (!validShape) break;
        RoiArcData* a = shapes_[static_cast<size_t>(activeShape_)].AsArc();
        if (!a) break;
        const f32 deg = std::atan2(img.y - a->center.y, img.x - a->center.x) * 180.0f / kPi;
        if (mode_ == Mode::ArcStart) {
            a->startAngleDeg = deg;
        } else {
            a->endAngleDeg = deg;
        }
        // 张角退化（起止重合）时给 1° 兜底，否则整圈语义会让形状突然变成全环
        if (a->SpanDeg() >= 359.99f) a->endAngleDeg = a->startAngleDeg + 359.0f;
        break;
    }
    case Mode::Rotate: {
        if (!validShape) break;
        RoiRect* r = shapes_[static_cast<size_t>(activeShape_)].AsRect();
        if (!r) break;
        // 照抄 C#：index 5（右侧）直接用 dir；index 4（上方）是 dir + 90
        const f32 dir =
            std::atan2(img.y - dragOriginal_.center.y, img.x - dragOriginal_.center.x) * 180.0f / kPi;
        f32 deg = (activeHandle_ == 5) ? dir : dir + 90.0f;
        while (deg <= -180.0f) deg += 360.0f;
        while (deg > 180.0f) deg -= 360.0f;
        r->angleDeg = deg;
        break;
    }
    default:
        break;
    }

    InvalidateVisual();
}

bool RoiImageBox::OnRightMouseDown(Point p) {
    if (!editable || !HasImage()) return false;

    if (tool == 5) { // 画笔：右键按住 = 擦除（和左键涂抹完全对称）
        painting_ = true;
        brushErasing_ = true;
        brushLast_ = ScreenToImage(p);
        StampBrush(brushLast_, std::max(1.0f, brushRadius), true);
        return true;
    }

    if (tool == 7) { // 魔棒：右键 = 加负样本点
        AddMagicWandNegative(ScreenToImage(p));
        return true;
    }

    // 其他工具不接管：右键留给 OnRightClick（结束折线 / 弹菜单）
    return false;
}

void RoiImageBox::OnRightMouseUp(Point) {
    if (painting_) {
        painting_ = false;
        InvalidateVisual();
    }
}

void RoiImageBox::OnMouseUp(Point) {
    if (painting_) {
        // 一笔结束：C# 那边松开后保持填充显示（掩膜本来就是持久的）
        painting_ = false;
        return;
    }
    if (mode_ == Mode::Create) {
        // 太小的拖画视为误触，丢弃
        if (activeShape_ >= 0 && activeShape_ < static_cast<i32>(shapes_.size())) {
            bool tooSmall = false;
            if (const RoiRect* rr = shapes_[static_cast<size_t>(activeShape_)].AsRect()) {
                tooSmall = (rr->size.w < kMinSizePx || rr->size.h < kMinSizePx);
            } else if (const RoiArcData* a = shapes_[static_cast<size_t>(activeShape_)].AsArc()) {
                tooSmall = (a->outerRadius < kMinSizePx); // 只点了一下没拖 → 丢弃
            }
            if (tooSmall) {
                shapes_.erase(shapes_.begin() + activeShape_);
                selected_ = -1;
            }
        }
        if (onRoisChanged) onRoisChanged();
    } else if (mode_ != Mode::None && mode_ != Mode::PolyDraw) {
        if (onRoisChanged) onRoisChanged();
    }

    mode_ = Mode::None;
    activeHandle_ = -1;
    activeVertex_ = -1;
    InvalidateVisual();
}

bool RoiImageBox::OnKeyDown(i32 vk) {
    constexpr i32 kDelete = 0x2E; // VK_DELETE
    constexpr i32 kBack = 0x08;
    constexpr i32 kEscape = 0x1B;
    constexpr i32 kReturn = 0x0D;

    // 正在画折线：Enter 结束，Esc 取消，Backspace 撤销最后一个点
    if (drawing_ >= 0) {
        if (vk == kReturn) {
            EndPolyline();
            return true;
        }
        if (vk == kEscape) {
            shapes_.erase(shapes_.begin() + drawing_);
            if (selected_ == drawing_) selected_ = -1;
            drawing_ = -1;
            mode_ = Mode::None;
            if (onRoisChanged) onRoisChanged();
            InvalidateVisual();
            return true;
        }
        if (vk == kBack) {
            UndoVertex();
            return true;
        }
        return false; // 绘制期间其它键（如 Delete）不要动已完成的形状
    }

    if ((vk == kDelete || vk == kBack) && selected_ >= 0) {
        RemoveSelected();
        return true;
    }
    if (vk == kEscape && selected_ >= 0) {
        selected_ = -1;
        InvalidateVisual();
        return true;
    }
    return false;
}

WP_TYPE_BEGIN(RoiImageBox, "RoiImageBox", ImageView)
    WP_PROP(ti, RoiImageBox, "handleSize", handleSize, wp::Value::From(7.0f), wp::Prop_AffectsRender);
    WP_PROP(ti, RoiImageBox, "editable", editable, wp::Value::From(true), wp::Prop_AffectsRender);
    WP_PROP(ti, RoiImageBox, "tool", tool, wp::Value::From(i32{ 0 }), wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
