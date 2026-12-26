// 三维网格显示（数字孪生视口的基础控件）：
//   三角形 z-buffer 软件光栅 + Lambert 着色 + B-Rep 棱线（遮挡正确）+ 地面网格。
//
// 分层约定：只吃 TriMesh（core/geom3d.h 的顶点/索引/折线），不认识 OCCT/文件格式
// （STEP→TriMesh 在 wplite_opencv 的 step_io），wplite 保持零第三方依赖——
// 和 PointCloudView 只吃 Point3 同一套路。
//
// 渲染路线（同 PointCloudView）：CPU 投影 + 写 z-buffer 到 BGRA 缓冲，整张
// Painter::DrawBitmap 上屏；几万三角形每帧扫一遍毫无压力，十万级再考虑交互降质。
//
// 交互（同 PointCloudView）：左键拖拽 = 轨道旋转；右键拖拽 = 平移；滚轮 = 推拉。
#pragma once

#include "core/geom3d.h"
#include "ui/element.h"

#include <memory>
#include <vector>

namespace wp {

class MeshView : public Element {
public:
    Color background = Color{ 0.13f, 0.14f, 0.15f };
    Color border = Color{ 0.30f, 0.32f, 0.35f };
    Color hintText = Color{ 0.55f, 0.57f, 0.60f };
    Color faceColor = Color{ 0.62f, 0.66f, 0.72f }; // 面基色（乘以光照系数）
    Color edgeColor = Color{ 0.16f, 0.17f, 0.19f }; // 棱线（深，压在面上）
    Color gridColor = Color{ 0.24f, 0.26f, 0.29f }; // 地面网格
    Color gridAxisColor = Color{ 0.40f, 0.42f, 0.46f }; // 过原点的两条主轴
    f32 cornerRadius = 8.0f;
    f32 fovDeg = 45.0f;
    bool showGrid = true;

    // mesh.ok=false 时显示 mesh.error 提示
    void SetMesh(TriMesh mesh);
    void Clear();
    bool HasMesh() const { return !triangles_.empty() || !polylines_.empty(); }
    bool HasError() const { return !error_.empty(); }
    size_t TriangleCount() const { return triangles_.size() / 3; }
    size_t PolylineCount() const { return polylines_.size(); }

    // 相机：绕包围盒中心轨道（+Z 朝上）
    void ResetView();
    void SetOrbit(f32 yawDeg, f32 pitchDeg);
    f32 YawDeg() const { return yawDeg_; }
    f32 PitchDeg() const { return pitchDeg_; }
    f32 Distance() const { return dist_; }
    const Vec3f& Center() const { return center_; }
    f32 Radius() const { return radius_; }

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseUp(Point p) override;
    bool OnRightMouseDown(Point p) override;
    void OnRightMouseUp(Point p) override;
    bool OnMouseWheel(Point p, i32 delta) override;
    bool WantsHandCursor(Point) const override { return HasMesh(); }
    void OnPropertyChanged(const char* name) override;
    WP_OBJECT_BODY(MeshView)

protected:
    Size MeasureOverride(Size available) override;

private:
    enum class Drag { None, Orbit, Pan };

    struct Tri {
        Vec3f a, b, c; // 世界坐标（已按索引展开）
        Vec3f n;       // 面法线（单位）
    };

    void Rasterize(i32 w, i32 h);
    void DrawSegment(i32 w, i32 h, const Vec3f& worldA, const Vec3f& worldB, const u8 rgb[3],
                     bool depthTest);
    void InvalidateMesh();
    f32 MinDist() const { return std::max(1.0e-4f, radius_ * 0.05f); }
    f32 MaxDist() const { return std::max(1.0f, radius_ * 50.0f); }

    std::vector<Tri> triangles_;
    std::vector<std::vector<Vec3f>> polylines_;
    std::string error_;

    // 相机状态
    Vec3f center_{ 0.0f, 0.0f, 0.0f };
    f32 radius_ = 1.0f;
    f32 yawDeg_ = 35.0f;
    f32 pitchDeg_ = 25.0f;
    f32 dist_ = 4.5f;

    // 交互
    Drag drag_ = Drag::None;
    Point dragStart_{ 0.0f, 0.0f };
    f32 yawStart_ = 0.0f;
    f32 pitchStart_ = 0.0f;
    Vec3f centerStart_{ 0.0f, 0.0f, 0.0f };

    // 输出缓冲（懒光栅化：相机/数据/尺寸变了才重算）
    std::vector<u8> buffer_;
    std::vector<f32> zbuf_;
    i32 bufW_ = 0;
    i32 bufH_ = 0;
    bool needsRaster_ = true;
    std::shared_ptr<Bitmap> bitmap_;
};

} // namespace wp
