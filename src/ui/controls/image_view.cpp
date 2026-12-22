#include "ui/controls/image_view.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

#include <algorithm>
#include <cmath>

namespace wp {

void ImageView::SetPixels(std::vector<u8> bgra, u32 pxWidth, u32 pxHeight, bool resetView) {
    pixels_ = std::move(bgra);
    imgW_ = pxWidth;
    imgH_ = pxHeight;
    bitmap_.reset(); // 像素变了，旧的 D2D 位图作废
    if (resetView) ResetView();
    else InvalidateVisual();
}

void ImageView::Clear() {
    pixels_.clear();
    imgW_ = 0;
    imgH_ = 0;
    bitmap_.reset();
    ResetView();
}

void ImageView::ResetView() {
    zoom_ = 1.0f;
    pan_ = Point{ 0.0f, 0.0f };
    InvalidateVisual();
}

void ImageView::SetZoom(f32 z) {
    zoom_ = std::clamp(z, minZoom, maxZoom);
    InvalidateVisual();
}

Size ImageView::MeasureOverride(Size available) {
    if (height > 0.0f) return Size{ available.w > 0.0f ? available.w : 320.0f, height };
    if (available.h > 0.0f && available.h < 1.0e5f) return Size{ available.w > 0.0f ? available.w : 320.0f, available.h };
    return Size{ available.w > 0.0f ? available.w : 320.0f, 240.0f };
}

bool ImageView::TryReadPixel(i32 x, i32 y, u8& b, u8& g, u8& r) const {
    b = g = r = 0;
    if (!HasImage() || x < 0 || y < 0) return false;
    if (x >= static_cast<i32>(imgW_) || y >= static_cast<i32>(imgH_)) return false;

    const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(imgW_) + static_cast<size_t>(x)) * 4u;
    if (i + 3u >= pixels_.size()) return false;

    b = pixels_[i];
    g = pixels_[i + 1];
    r = pixels_[i + 2];
    return true;
}

f32 ImageView::FitScale() const {    if (imgW_ == 0 || imgH_ == 0 || absBounds.w <= 0.0f || absBounds.h <= 0.0f) return 1.0f;
    const f32 sx = absBounds.w / static_cast<f32>(imgW_);
    const f32 sy = absBounds.h / static_cast<f32>(imgH_);
    return std::min(sx, sy);
}

Rect ImageView::ImageRectOnScreen() const {
    if (!HasImage()) return Rect{};
    const f32 scale = FitScale() * zoom_;
    const f32 w = static_cast<f32>(imgW_) * scale;
    const f32 h = static_cast<f32>(imgH_) * scale;
    const f32 cx = absBounds.x + absBounds.w * 0.5f + pan_.x;
    const f32 cy = absBounds.y + absBounds.h * 0.5f + pan_.y;
    return Rect{ cx - w * 0.5f, cy - h * 0.5f, w, h };
}

Point ImageView::ScreenToImage(Point p) const {
    const Rect r = ImageRectOnScreen();
    if (r.w <= 0.0f || r.h <= 0.0f) return Point{ 0.0f, 0.0f };
    return Point{ (p.x - r.x) / r.w * static_cast<f32>(imgW_), (p.y - r.y) / r.h * static_cast<f32>(imgH_) };
}

Point ImageView::ImageToScreen(Point p) const {
    const Rect r = ImageRectOnScreen();
    if (!HasImage()) return Point{ 0.0f, 0.0f };
    return Point{ r.x + p.x / static_cast<f32>(imgW_) * r.w, r.y + p.y / static_cast<f32>(imgH_) * r.h };
}

void ImageView::EnsureBitmap(Painter& p) {
    if (bitmap_ || pixels_.empty() || imgW_ == 0 || imgH_ == 0) return;
    bitmap_ = p.CreateBitmap(pixels_.data(), imgW_, imgH_, imgW_ * 4u);
}

void ImageView::Render(Painter& p) {
    p.FillRoundRect(absBounds, cornerRadius, background);

    // 圆角裁剪（缩略图/预览卡）：走圆角 clip 而不是矩形 clip
    if (cornerRadius > 0.5f) p.PushRoundedClip(absBounds, cornerRadius);
    else p.PushClip(absBounds);
    EnsureBitmap(p);

    if (bitmap_) {
        if (stretch == "uniformToFill" || stretch == "fill") {
            Rect dest = absBounds;
            if (stretch == "uniformToFill" && imgW_ > 0 && imgH_ > 0) {
                const f32 s = std::max(absBounds.w / static_cast<f32>(imgW_), absBounds.h / static_cast<f32>(imgH_));
                const f32 w = static_cast<f32>(imgW_) * s;
                const f32 h = static_cast<f32>(imgH_) * s;
                dest = Rect{ absBounds.x + (absBounds.w - w) * 0.5f, absBounds.y + (absBounds.h - h) * 0.5f, w, h };
            }
            p.DrawBitmap(*bitmap_, dest);
        } else {
            p.DrawBitmap(*bitmap_, ImageRectOnScreen());
        }
    } else {
        auto hint = ui::MakeText(HasImage() ? "位图创建失败" : "未打开图片", 13.0f, false, 0.0f);
        p.DrawText(*hint, absBounds, hintText, HAlign::Center, VAlign::Middle);
    }

    // 叠加层（ROI 框、边缘点、拟合线）：在图像之上、裁剪之内
    if (drawOverlay) drawOverlay(p, *this);

    p.PopClip();

    p.StrokeRoundRect(absBounds, cornerRadius, border, 1.0f);
}

bool ImageView::OnMouseDown(Point p) {
    if (!HasImage()) return false;
    dragging_ = true;
    dragStart_ = p;
    panStart_ = pan_;
    return true; // 让宿主 SetCapture，后续拖拽才连续
}

void ImageView::OnMouseMove(Point p, bool dragging) {
    if (!dragging_ || !dragging) return;
    pan_ = Point{ panStart_.x + (p.x - dragStart_.x), panStart_.y + (p.y - dragStart_.y) };
    InvalidateVisual();
}

void ImageView::OnMouseUp(Point) {
    if (!dragging_) return;
    dragging_ = false;
    InvalidateVisual();
}

bool ImageView::OnRightClick(Point p) {
    if (!HasImage()) return false;
    return rightClickHandler ? rightClickHandler(p) : false;
}

bool ImageView::OnMouseWheel(Point p, i32 delta) {
    if (!HasImage()) return false;

    // 以鼠标所指的图像点为锚缩放：缩放前后该点仍停在鼠标下
    const Point anchor = ScreenToImage(p);
    const f32 factor = delta > 0 ? 1.12f : 1.0f / 1.12f;
    const f32 next = std::clamp(zoom_ * factor, minZoom, maxZoom);
    if (next == zoom_) return true;

    zoom_ = next;

    const f32 scale = FitScale() * zoom_;
    const f32 w = static_cast<f32>(imgW_) * scale;
    const f32 h = static_cast<f32>(imgH_) * scale;
    const f32 cx = absBounds.x + absBounds.w * 0.5f;
    const f32 cy = absBounds.y + absBounds.h * 0.5f;

    // 令 drawOrigin = p - anchor*scale，而 pan = drawOrigin - center + size/2
    pan_ = Point{ p.x - anchor.x * scale - cx + w * 0.5f, p.y - anchor.y * scale - cy + h * 0.5f };

    InvalidateVisual();
    return true;
}

bool ImageView::WantsHandCursor(Point) const { return HasImage(); }

WP_TYPE_BEGIN(ImageView, "ImageView", Element)
    WP_PROP(ti, ImageView, "minZoom", minZoom, wp::Value::From(0.05f), wp::Prop_None);
    WP_PROP(ti, ImageView, "stretch", stretch, wp::Value::From(std::string("uniform")), wp::Prop_AffectsRender);
    WP_PROP(ti, ImageView, "maxZoom", maxZoom, wp::Value::From(40.0f), wp::Prop_None);
    WP_PROP(ti, ImageView, "cornerRadius", cornerRadius, wp::Value::From(8.0f), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ImageView, "background", background, ThemeToken::ImageBg, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ImageView, "border", border, ThemeToken::CardBorder, wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, ImageView, "hintText", hintText, ThemeToken::TextMuted, wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
