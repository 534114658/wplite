// 点云显示：轨道相机 + 软件投影光栅化到 BGRA 缓冲，再交 Painter::DrawBitmap 上屏。
//
// 分层约定：本控件只认浮点 xyz + 可选逐点颜色，不认识 OpenCV、不认识文件格式。
// PLY/PCD 的读取在 wplite_opencv（src/opencv/pointcloud_io.*），
// 这样 wplite 保持零 OpenCV 依赖。
//
// 为什么不是"逐点调 Painter 原语"：几万个点每帧调 FillRect 会把 D2D 调用开销吃光；
// 自己在 CPU 上投影 + 写 z-buffer 到像素缓冲，再整张 DrawBitmap，和 ImageView 同一条路。
//
// 交互：左键拖拽 = 绕目标轨道旋转；右键拖拽 = 平移目标；滚轮 = 沿视线推拉（缩放）。
#pragma once

#include "ui/element.h"

#include <memory>
#include <vector>

namespace wp {

// 三维点（世界坐标；约定 +Z 朝上，单位任意）
struct Point3 {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
};

class PointCloudView : public Element {
public:
    Color background = theme::Tok(ThemeToken::ImageBg);
    Color border = theme::Tok(ThemeToken::CardBorder);
    Color hintText = theme::Tok(ThemeToken::TextMuted);
    Color pointColor = theme::Tok(ThemeToken::Accent); // 无逐点颜色时的统一色
    f32 cornerRadius = 8.0f;
    f32 pointSize = 2.0f; // 点的屏幕直径（DIP，向下取整成方块）；1 = 单像素
    f32 fovDeg = 45.0f;   // 透视视场角（垂直）

    // colors 可为空；非空时必须与 points 等长，否则忽略（退回统一色）
    void SetPoints(std::vector<Point3> points, std::vector<Color> colors = {});
    void Clear();
    bool HasPoints() const { return !points_.empty(); }
    size_t PointCount() const { return points_.size(); }

    // 轨道相机：绕点云包围盒中心，yaw 绕 +Z、pitch 抬升，dist = 相机到中心的距离
    void ResetView(); // 依据包围球自动取景（yaw 35° / pitch 25°）
    void SetOrbit(f32 yawDeg, f32 pitchDeg);
    f32 YawDeg() const { return yawDeg_; }
    f32 PitchDeg() const { return pitchDeg_; }
    f32 Distance() const { return dist_; }
    const Point3& Center() const { return center_; }
    f32 Radius() const { return radius_; }

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseUp(Point p) override;
    bool OnRightMouseDown(Point p) override;
    void OnRightMouseUp(Point p) override;
    bool OnMouseWheel(Point p, i32 delta) override;
    bool WantsHandCursor(Point) const override { return HasPoints(); }
    void OnPropertyChanged(const char* name) override;
    WP_OBJECT_BODY(PointCloudView)

protected:
    Size MeasureOverride(Size available) override;

private:
    enum class Drag { None, Orbit, Pan };

    void Rasterize(i32 w, i32 h);
    void InvalidateCloud(); // 数据/相机变了：下一帧整张重画缓冲
    f32 MinDist() const { return std::max(1.0e-4f, radius_ * 0.05f); }
    f32 MaxDist() const { return std::max(1.0f, radius_ * 50.0f); }

    std::vector<Point3> points_;
    std::vector<Color> colors_;
    bool hasColors_ = false;

    // 相机状态
    Point3 center_{ 0.0f, 0.0f, 0.0f };
    f32 radius_ = 1.0f;
    f32 yawDeg_ = 35.0f;
    f32 pitchDeg_ = 25.0f;
    f32 dist_ = 4.5f;

    // 交互
    Drag drag_ = Drag::None;
    Point dragStart_{ 0.0f, 0.0f };
    f32 yawStart_ = 0.0f;
    f32 pitchStart_ = 0.0f;
    Point3 centerStart_{ 0.0f, 0.0f, 0.0f };

    // 输出缓冲（懒光栅化：只有相机/数据/尺寸变了才重算）
    std::vector<u8> buffer_;
    std::vector<f32> zbuf_;
    i32 bufW_ = 0;
    i32 bufH_ = 0;
    bool needsRaster_ = true;
    std::shared_ptr<Bitmap> bitmap_;
};

} // namespace wp
