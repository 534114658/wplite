#include "ui/controls/roi_shape.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace wp {

namespace {
constexpr f32 kPi = 3.14159265358979f;

f32 Dist(Point a, Point b) {
    const f32 dx = a.x - b.x;
    const f32 dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}
} // namespace

void RoiRect::Corners(Point out[4]) const {
    const f32 rad = angleDeg * kPi / 180.0f;
    const f32 c = std::cos(rad), s = std::sin(rad);
    const f32 hw = size.w * 0.5f, hh = size.h * 0.5f;
    const Point local[4] = { { -hw, -hh }, { hw, -hh }, { hw, hh }, { -hw, hh } };
    for (int i = 0; i < 4; ++i) {
        out[i] = Point{ center.x + local[i].x * c - local[i].y * s,
                        center.y + local[i].x * s + local[i].y * c };
    }
}

f32 DistanceToSegment(Point p, Point a, Point b) {
    const f32 dx = b.x - a.x;
    const f32 dy = b.y - a.y;
    const f32 len2 = dx * dx + dy * dy;
    if (len2 < 1e-12f) return Dist(p, a);
    f32 t = ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2;
    t = std::clamp(t, 0.0f, 1.0f);
    return Dist(p, Point{ a.x + t * dx, a.y + t * dy });
}

void RoiPolylineData::Translate(f32 dx, f32 dy) {
    for (auto& p : points) {
        p.x += dx;
        p.y += dy;
    }
}

f32 RoiArcData::SpanDeg() const {
    f32 s = endAngleDeg - startAngleDeg;
    while (s <= 0.0f) s += 360.0f;
    while (s > 360.0f) s -= 360.0f;
    return s;
}

bool RoiArcData::AngleInRange(f32 angleDeg) const {
    f32 rel = angleDeg - startAngleDeg;
    while (rel < 0.0f) rel += 360.0f;
    return rel <= SpanDeg() + 1e-4f;
}

Point RoiArcData::PointAt(f32 radius, f32 angleDeg) const {
    const f32 rad = angleDeg * kPi / 180.0f;
    return Point{ center.x + std::cos(rad) * radius, center.y + std::sin(rad) * radius };
}

RoiShape RoiShape::MakePoint(Point center) {
    RoiShape s;
    s.kind = Kind::Point;
    s.pt.center = center;
    return s;
}

RoiShape RoiShape::MakePolyline(bool closed) {
    RoiShape s;
    s.kind = Kind::Polyline;
    s.poly.closed = closed;
    return s;
}

RoiShape RoiShape::MakeRect(const RoiRect& r) {
    RoiShape s;
    s.kind = Kind::RotatedRect;
    s.rect = r;
    return s;
}

RoiShape RoiShape::MakeArc(Point center) {
    // 与 C# 一致：按下点即圆心，默认整圈环（0°→360°），拖动改外径
    RoiShape s;
    s.kind = Kind::Arc;
    s.arc.center = center;
    s.arc.outerRadius = 1.0f;
    s.arc.innerRadius = 0.5f;
    s.arc.startAngleDeg = 0.0f;
    s.arc.endAngleDeg = 360.0f;
    return s;
}

Rect RoiShape::Bounds() const {
    switch (kind) {
    case Kind::Point:
        return Rect{ pt.center.x - 1.0f, pt.center.y - 1.0f, 2.0f, 2.0f };

    case Kind::Polyline: {
        if (poly.points.empty()) return Rect{};
        f32 x0 = poly.points[0].x, x1 = x0, y0 = poly.points[0].y, y1 = y0;
        for (const auto& p : poly.points) {
            x0 = std::min(x0, p.x);
            x1 = std::max(x1, p.x);
            y0 = std::min(y0, p.y);
            y1 = std::max(y1, p.y);
        }
        return Rect{ x0, y0, x1 - x0, y1 - y0 };
    }

    case Kind::RotatedRect: {
        Point c[4];
        rect.Corners(c);
        f32 x0 = c[0].x, x1 = x0, y0 = c[0].y, y1 = y0;
        for (int i = 1; i < 4; ++i) {
            x0 = std::min(x0, c[i].x);
            x1 = std::max(x1, c[i].x);
            y0 = std::min(y0, c[i].y);
            y1 = std::max(y1, c[i].y);
        }
        return Rect{ x0, y0, x1 - x0, y1 - y0 };
    }

    case Kind::Arc: {
        // C# 直接用外径方框（不精确算扇区包围盒，够用）
        const f32 r = std::max(arc.innerRadius, arc.outerRadius);
        return Rect{ arc.center.x - r, arc.center.y - r, 2.0f * r, 2.0f * r };
    }
    }
    return Rect{};
}

f32 RoiShape::DistanceTo(Point p) const {
    switch (kind) {
    case Kind::Point:
        return Dist(p, pt.center);

    case Kind::Polyline: {
        const auto& v = poly.points;
        if (v.empty()) return std::numeric_limits<f32>::max();
        if (v.size() == 1) return Dist(p, v[0]);

        f32 best = std::numeric_limits<f32>::max();
        for (size_t i = 0; i + 1 < v.size(); ++i) best = std::min(best, DistanceToSegment(p, v[i], v[i + 1]));
        // 闭合时补最后一段
        if (poly.closed && v.size() >= 3) best = std::min(best, DistanceToSegment(p, v.back(), v.front()));
        return best;
    }

    case Kind::RotatedRect: {
        // 点到旋转矩形：转到本地坐标后算"在外面的分量"
        const f32 rad = rect.angleDeg * kPi / 180.0f;
        const f32 c = std::cos(rad), s = std::sin(rad);
        const f32 dx = p.x - rect.center.x;
        const f32 dy = p.y - rect.center.y;
        const f32 lx = std::fabs(dx * c + dy * s) - rect.size.w * 0.5f;
        const f32 ly = std::fabs(-dx * s + dy * c) - rect.size.h * 0.5f;
        if (lx <= 0.0f && ly <= 0.0f) return 0.0f; // 在内部
        const f32 ox = std::max(lx, 0.0f);
        const f32 oy = std::max(ly, 0.0f);
        return std::sqrt(ox * ox + oy * oy);
    }

    case Kind::Arc: {
        // 照抄 C#：角度不在扇区内就不可命中，否则取"离内弧/外弧哪条近"
        const f32 dx = p.x - arc.center.x;
        const f32 dy = p.y - arc.center.y;
        const f32 dist = std::sqrt(dx * dx + dy * dy);
        if (dist < 1e-9f) return std::fabs(arc.innerRadius);
        if (!arc.AngleInRange(std::atan2(dy, dx) * 180.0f / kPi)) return std::numeric_limits<f32>::max();
        return std::min(std::fabs(dist - arc.innerRadius), std::fabs(dist - arc.outerRadius));
    }
    }
    return std::numeric_limits<f32>::max();
}

bool RoiShape::Contains(Point p) const {
    if (kind != Kind::Polyline || !poly.closed || poly.points.size() < 3) return false;

    // 射线法（C# RoiPolyline.Contains 同款）
    bool inside = false;
    const auto& v = poly.points;
    for (size_t i = 0, j = v.size() - 1; i < v.size(); j = i++) {
        const Point pi = v[i];
        const Point pj = v[j];
        if (((pi.y > p.y) != (pj.y > p.y)) && (p.x < (pj.x - pi.x) * (p.y - pi.y) / (pj.y - pi.y) + pi.x)) {
            inside = !inside;
        }
    }
    return inside;
}

void RoiShape::Translate(f32 dx, f32 dy) {
    switch (kind) {
    case Kind::Point:
        pt.center.x += dx;
        pt.center.y += dy;
        break;
    case Kind::Polyline:
        poly.Translate(dx, dy);
        break;
    case Kind::RotatedRect:
        rect.center.x += dx;
        rect.center.y += dy;
        break;
    case Kind::Arc:
        arc.center.x += dx;
        arc.center.y += dy;
        break;
    }
}

i32 RoiShape::VertexCount() const {
    switch (kind) {
    case Kind::Point:
        return 1;
    case Kind::Polyline:
        return static_cast<i32>(poly.points.size());
    case Kind::RotatedRect:
        return 4;
    case Kind::Arc:
        return 0; // 圆弧的编辑点不是"顶点"，走专用手柄
    }
    return 0;
}

Point RoiShape::Vertex(i32 i) const {
    switch (kind) {
    case Kind::Point:
        return pt.center;
    case Kind::Polyline: {
        if (i < 0 || i >= static_cast<i32>(poly.points.size())) return Point{};
        return poly.points[static_cast<size_t>(i)];
    }
    case Kind::RotatedRect: {
        Point c[4];
        rect.Corners(c);
        if (i < 0 || i > 3) return Point{};
        return c[i];
    }
    case Kind::Arc:
        break;
    }
    return Point{};
}

} // namespace wp
