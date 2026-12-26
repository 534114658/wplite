// 三维几何基础类型：Vec3f / Box3f / Mat4 / TriMesh。
//
// 定位（分层约定）：本头文件零第三方依赖、零平台依赖，属于 wplite 核心；
//   - TriMesh 是"三角化后的网格 + 棱线折线"，STEP（OCCT）在 wplite_opencv 里读入后
//     转成它，wplite 的 MeshView 只吃它——和 PointCloudView 只吃 Point3 同一套路。
//   - Mat4 够用就好：平移/旋转/缩放/级联/求逆/变换点与方向，不做完整几何库。
//
// 坐标约定：机器人/工件世界系 +Z 朝上、单位 mm（与 STEP 读取后的单位一致）。
#pragma once

#include "core/base.h"

#include <string>
#include <vector>

namespace wp {

inline constexpr double kGeomPi = 3.14159265358979323846;

// ---------------- Vec3f ----------------
struct Vec3f {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;

    Vec3f() = default;
    constexpr Vec3f(f32 px, f32 py, f32 pz) : x(px), y(py), z(pz) {}

    constexpr Vec3f operator+(const Vec3f& o) const { return { x + o.x, y + o.y, z + o.z }; }
    constexpr Vec3f operator-(const Vec3f& o) const { return { x - o.x, y - o.y, z - o.z }; }
    constexpr Vec3f operator-() const { return { -x, -y, -z }; }
    constexpr Vec3f operator*(f32 s) const { return { x * s, y * s, z * s }; }
    constexpr Vec3f& operator+=(const Vec3f& o) { x += o.x; y += o.y; z += o.z; return *this; }

    static constexpr f32 Dot(const Vec3f& a, const Vec3f& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static constexpr Vec3f Cross(const Vec3f& a, const Vec3f& b) {
        return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
    }
    f32 Length() const { return std::sqrt(Dot(*this, *this)); }
    Vec3f Normalized() const {
        const f32 len = Length();
        return len > 1.0e-9f ? Vec3f{ x / len, y / len, z / len } : Vec3f{};
    }
    Vec3f Lerp(const Vec3f& b, f32 t) const { return *this + (b - *this) * t; }
};

// ---------------- Box3f（轴对齐包围盒） ----------------
struct Box3f {
    Vec3f mn{ 0.0f, 0.0f, 0.0f };
    Vec3f mx{ 0.0f, 0.0f, 0.0f };
    bool empty = true;

    void Add(const Vec3f& p) {
        if (empty) {
            mn = mx = p;
            empty = false;
            return;
        }
        if (p.x < mn.x) mn.x = p.x;
        if (p.y < mn.y) mn.y = p.y;
        if (p.z < mn.z) mn.z = p.z;
        if (p.x > mx.x) mx.x = p.x;
        if (p.y > mx.y) mx.y = p.y;
        if (p.z > mx.z) mx.z = p.z;
    }
    void Add(const Box3f& b) {
        if (b.empty) return;
        Add(b.mn);
        Add(b.mx);
    }
    Vec3f Center() const { return (mn + mx) * 0.5f; }
    Vec3f Size() const { return empty ? Vec3f{} : (mx - mn); }
    f32 Radius() const { return empty ? 0.0f : Size().Length() * 0.5f; } // 外接球半径
};

// ---------------- Mat4（行主序：m[row*4+col]，点变换 v' = M·[v,1]） ----------------
struct Mat4 {
    f32 m[16] = { 1, 0, 0, 0,
                  0, 1, 0, 0,
                  0, 0, 1, 0,
                  0, 0, 0, 1 };

    static Mat4 Identity() { return Mat4{}; }
    static Mat4 Translation(f32 tx, f32 ty, f32 tz) {
        Mat4 r;
        r.m[12] = tx;
        r.m[13] = ty;
        r.m[14] = tz;
        return r;
    }
    // 绕轴旋转（axis 需为单位向量；右手系，角度制）
    static Mat4 AxisAngle(const Vec3f& axis, f32 deg) {
        const Vec3f a = axis.Normalized();
        const f32 rad = deg * static_cast<f32>(kGeomPi / 180.0);
        const f32 c = std::cos(rad);
        const f32 s = std::sin(rad);
        const f32 t = 1.0f - c;
        const f32 x = a.x, y = a.y, z = a.z;
        Mat4 r;
        r.m[0] = t * x * x + c;       r.m[1] = t * x * y - s * z;  r.m[2] = t * x * z + s * y;
        r.m[4] = t * x * y + s * z;   r.m[5] = t * y * y + c;      r.m[6] = t * y * z - s * x;
        r.m[8] = t * x * z - s * y;   r.m[9] = t * y * z + s * x;  r.m[10] = t * z * z + c;
        return r;
    }
    static Mat4 RotationX(f32 deg) { return AxisAngle({ 1, 0, 0 }, deg); }
    static Mat4 RotationY(f32 deg) { return AxisAngle({ 0, 1, 0 }, deg); }
    static Mat4 RotationZ(f32 deg) { return AxisAngle({ 0, 0, 1 }, deg); }
    static Mat4 Scale(f32 s) {
        Mat4 r;
        r.m[0] = r.m[5] = r.m[10] = s;
        return r;
    }

    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (i32 row = 0; row < 4; ++row) {
            for (i32 col = 0; col < 4; ++col) {
                f32 v = 0.0f;
                for (i32 k = 0; k < 4; ++k) v += m[row * 4 + k] * o.m[k * 4 + col];
                r.m[row * 4 + col] = v;
            }
        }
        return r;
    }
    Vec3f TransformPoint(const Vec3f& p) const {
        return { m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
                 m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                 m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14] };
    }
    Vec3f TransformVector(const Vec3f& v) const { // 不带平移（方向；仅当上体为纯旋转/刚体时=法线正确变换）
        return { m[0] * v.x + m[4] * v.y + m[8] * v.z,
                 m[1] * v.x + m[5] * v.y + m[9] * v.z,
                 m[2] * v.x + m[6] * v.y + m[10] * v.z };
    }
    // 通用 4x4 求逆（高斯-约当）；奇异时返回单位阵（调用方用 IsValid 语义自查或避免）
    Mat4 Inverted() const;
};

// 双精度别名：几何求逆这类数值敏感处用（wp:: 只定义了 f32）
using f64 = double;

// ---------------- TriMesh（三角化网格 + 棱线折线） ----------------
struct TriMesh {
    std::vector<Vec3f> vertices;   // 三角形顶点（模型坐标，mm）
    std::vector<u32> indices;      // 3 个一组；size() % 3 == 0
    // B-Rep 棱边离散出的折线（机械感的关键；空心时为空）
    std::vector<std::vector<Vec3f>> polylines;

    bool ok = true;
    std::string error;             // ok=false 时的中文原因

    bool HasFaces() const { return !indices.empty(); }
    size_t TriangleCount() const { return indices.size() / 3; }
    size_t PolylinePointCount() const {
        size_t n = 0;
        for (const auto& pl : polylines) n += pl.size();
        return n;
    }
    Box3f Bounds() const {
        Box3f b;
        for (const auto& v : vertices) b.Add(v);
        for (const auto& pl : polylines) {
            for (const auto& p : pl) b.Add(p);
        }
        return b;
    }
    // 原位刚体变换（顶点 + 折线）
    void Transform(const Mat4& t) {
        for (auto& v : vertices) v = t.TransformPoint(v);
        for (auto& pl : polylines) {
            for (auto& p : pl) p = t.TransformPoint(p);
        }
    }
    // 装配合并：把 other 经变换 t 并进来
    void Append(const TriMesh& other, const Mat4& t = Mat4{}) {
        if (!other.ok) {
            ok = false;
            if (error.empty()) error = other.error;
            return;
        }
        vertices.insert(vertices.end(), other.vertices.begin(), other.vertices.end());
        indices.insert(indices.end(), other.indices.begin(), other.indices.end());
        polylines.reserve(polylines.size() + other.polylines.size());
        for (auto pl : other.polylines) {
            for (auto& p : pl) p = t.TransformPoint(p);
            polylines.push_back(std::move(pl));
        }
    }
    void Clear() {
        vertices.clear();
        indices.clear();
        polylines.clear();
        vertices.shrink_to_fit();
        indices.shrink_to_fit();
        polylines.shrink_to_fit();
    }
};

} // namespace wp
