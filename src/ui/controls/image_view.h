// 图像显示：等比适应 + 滚轮缩放 + 拖拽平移 + 屏幕↔图像坐标换算。
//
// 分层约定：本控件只认原始 BGRA 像素，不认识 cv::Mat。
// OpenCV 的转换在 wplite_opencv（src/opencv/mat_image.*），
// 这样 wplite 保持零 OpenCV 依赖。
#pragma once

#include "ui/element.h"

#include <functional>
#include <memory>
#include <vector>

namespace wp {

class ImageView : public Element {
public:
    Color background = theme::Tok(ThemeToken::ImageBg);
    Color border = theme::Tok(ThemeToken::CardBorder);
    Color hintText = theme::Tok(ThemeToken::TextMuted);
    f32 cornerRadius = 8.0f;
    f32 minZoom = 0.05f;
    // 图像拉伸方式（WPF Image.Stretch 对应物）：
    //   uniform       = 默认：适应视口 + 滚轮缩放 + 拖拽平移
    //   uniformToFill = 铺满并裁掉溢出（缩略图方框常用，等价 WPF UniformToFill）
    //   fill          = 非等比拉伸铺满
    std::string stretch = "uniform";
    f32 maxZoom = 40.0f;

    // 叠加层绘制：图像坐标 → 屏幕坐标由调用方用 ImageToScreen 换算。
    // 在图像绘制之后、裁剪之内调用，超界部分自动被裁掉。
    std::function<void(Painter&, const ImageView&)> drawOverlay;

    // 右键回调（屏幕坐标）。返回 true 表示已处理（例如弹了菜单）。
    std::function<bool(Point screenPoint)> rightClickHandler;

    // 传入 BGRA32 像素（行序自上而下，无 padding）。拷贝一份，控件自己管生命周期。
    // resetView=false 用于"同一张图重算算法"的场景，避免每次都把缩放/平移清掉。
    void SetPixels(std::vector<u8> bgra, u32 width, u32 height, bool resetView = true);
    void Clear();
    bool HasImage() const { return imgW_ > 0 && imgH_ > 0; }
    Size ImageSize() const { return Size{ static_cast<f32>(imgW_), static_cast<f32>(imgH_) }; }

    // 读一个图像像素（状态栏显示亮度/颜色用）。越界或无图返回 false。
    bool TryReadPixel(i32 x, i32 y, u8& b, u8& g, u8& r) const;

    // 实际显示缩放（1.0 = 适应视口）。状态栏的百分比用它，不是 Zoom()。
    f32 DisplayScale() const { return FitScale() * zoom_; }

    // 缩放：1.0 = 适应视口；平移以像素为单位（DIP）
    f32 Zoom() const { return zoom_; }
    void SetZoom(f32 z);
    void ResetView(); // 回到"适应视口 + 居中"

    // 坐标换算（ROI 绘制/命中都要用）
    Point ScreenToImage(Point p) const;
    Point ImageToScreen(Point p) const;
    Rect ImageRectOnScreen() const; // 图像在屏幕上的实际矩形

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    bool OnRightClick(Point p) override;
    void OnMouseUp(Point p) override;
    bool OnMouseWheel(Point p, i32 delta) override;
    bool WantsHandCursor(Point p) const override;
    WP_OBJECT_BODY(ImageView)

protected:
    Size MeasureOverride(Size available) override;

private:
    f32 FitScale() const;
    void EnsureBitmap(Painter& p);

    std::vector<u8> pixels_;
    u32 imgW_ = 0;
    u32 imgH_ = 0;
    std::shared_ptr<Bitmap> bitmap_; // 懒创建：像素换了就丢掉，下次 Render 重建

    f32 zoom_ = 1.0f;
    Point pan_{ 0.0f, 0.0f };

    bool dragging_ = false;
    Point dragStart_{ 0.0f, 0.0f };
    Point panStart_{ 0.0f, 0.0f };
};

} // namespace wp
