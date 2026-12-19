// ROI 形状：点 / 折线（含多边形）/ 旋转矩形。
//
// 对齐 C# 的 RoiShapes.cs（RoiPoint / RoiPolyline / RoiRotatedRect），
// 但用"标签联合"而不是虚函数层次：形状只有三种、分支点很少，
// variant 让 Bounds/DistanceTo/Translate 集中在一个 switch 里，比每个子类各写一遍好读。
//
// 坐标一律是**图像像素坐标**（Y 向下），可以直接喂给 OpenCV。
#pragma once

#include "core/base.h"

#include <string>
#include <vector>

namespace wp {

struct RoiRect {
    Point center{};      // 图像坐标
    Size size{};         // 图像坐标下的宽高
    f32 angleDeg = 0.0f; // 图像坐标顺时针（与 OpenCV RotatedRect.angle 一致）

    // 顺序：左上、右上、右下、左下（按 angleDeg 旋转后）
    void Corners(Point out[4]) const;
};

// 一个点 ROI（单点定位、Pin 测量用）
struct RoiPointData {
    Point center{};
};

// 折线 ROI（closed=false）或多边形 ROI（closed=true）
struct RoiPolylineData {
    std::vector<Point> points;
    bool closed = false;

    void Translate(f32 dx, f32 dy);
};

// 圆弧 ROI：环形扇区（内径/外径 + 起止角）。
// 语义对齐 C# RoiArc / cv::FindCircle 参数：角度为度，0 = +X 轴，
// 正方向在 Y 向下的图像坐标里表现为"视觉顺时针"。
struct RoiArcData {
    Point center{};
    f32 innerRadius = 0.0f;
    f32 outerRadius = 0.0f;
    f32 startAngleDeg = 0.0f;
    f32 endAngleDeg = 360.0f;

    // 张角，归一到 (0, 360]
    f32 SpanDeg() const;

    // 角度是否落在 [start, end] 内（处理跨越 0° 的回绕）
    bool AngleInRange(f32 angleDeg) const;

    // 极坐标取点
    Point PointAt(f32 radius, f32 angleDeg) const;
};

struct RoiShape {
    enum class Kind { Point, Polyline, RotatedRect, Arc };

    Kind kind = Kind::RotatedRect;
    std::string name; // 显示名（"RotatedRect0" / "Point1" ...），空则按序号自动生成

    RoiPointData pt;
    RoiPolylineData poly;
    RoiRect rect;
    RoiArcData arc;

    static RoiShape MakePoint(Point center);
    static RoiShape MakePolyline(bool closed);
    static RoiShape MakeRect(const RoiRect& r);
    static RoiShape MakeArc(Point center);

    // 轴对齐包围盒（图像坐标）
    Rect Bounds() const;

    // 点到形状轮廓的距离（图像坐标），命中测试用；点 ROI 取到圆心的距离
    f32 DistanceTo(Point p) const;

    // 闭合多边形的内部判定（射线法）。非多边形恒为 false。
    bool Contains(Point p) const;

    void Translate(f32 dx, f32 dy);

    bool IsRect() const { return kind == Kind::RotatedRect; }
    RoiRect* AsRect() { return kind == Kind::RotatedRect ? &rect : nullptr; }
    const RoiRect* AsRect() const { return kind == Kind::RotatedRect ? &rect : nullptr; }
    RoiPolylineData* AsPoly() { return kind == Kind::Polyline ? &poly : nullptr; }
    const RoiPolylineData* AsPoly() const { return kind == Kind::Polyline ? &poly : nullptr; }
    RoiArcData* AsArc() { return kind == Kind::Arc ? &arc : nullptr; }
    const RoiArcData* AsArc() const { return kind == Kind::Arc ? &arc : nullptr; }

    // 顶点数（点=1，折线=顶点数，矩形=4 角）
    i32 VertexCount() const;
    Point Vertex(i32 i) const;
};

// 点到线段 a-b 的最短距离（C# RoiPolyline.DistanceToSegment）
f32 DistanceToSegment(Point p, Point a, Point b);

} // namespace wp
