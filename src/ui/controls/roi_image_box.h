// 带 ROI 编辑能力的图像框：多形状（点 / 折线 / 多边形 / 旋转矩形）+ 选中 + 顶点编辑。
//
// 只做交互与绘制，不认识 cv::RotatedRect（wplite 层保持零 OpenCV 依赖）。
// 应用层用 GetRois() 拿旋转矩形（算法目前只吃 RotatedRect），
// 或 Shapes() 拿全部形状。
//
// 工具序号对齐 C# RoiTool：
//   0=None(平移) 1=Point 2=Polyline 3=RotatedRect 4=Arc 5=Brush 6=Polygon 7=MagicWand
// 本类实现 0/1/2/6/3 的子集；Arc/Brush/MagicWand 由后续迭代补。
#pragma once

#include "ui/controls/image_view.h"
#include "ui/controls/roi_shape.h"

#include <vector>

namespace wp {

class RoiImageBox : public ImageView {
public:
    Color roiColor = Color{ 1.00f, 0.62f, 0.04f, 1.0f };
    Color selectedColor = Color{ 0.00f, 0.48f, 1.00f, 1.0f };
    Color handleColor = Color{ 1.00f, 1.00f, 1.00f, 1.0f };
    Color rotateHandleColor = Color{ 0.20f, 0.80f, 0.20f, 1.0f }; // 旋转手柄（仿 C# LimeGreen）
    Color centerDotColor = Color{ 0.12f, 0.56f, 1.00f, 1.00f };    // 中心移动点（仿 C# DodgerBlue）
    f32 handleSize = 7.0f;
    f32 rotateHandleOffset = 22.0f;
    bool editable = true;
    f32 brushRadius = 15.0f; // 画笔半径（图像像素）

    // 当前工具（RoiTool 枚举值，见文件头注释）。默认平移——和工具条第一个按钮的
    // selected 状态一致，否则会出现"高亮在平移、实际是矩形"的错位。
    i32 tool = 0;

    // ---- 画笔掩膜（对齐 C# 的 _brushMask：图像分辨率，0/255）----
    // 控件只负责"涂"这件事本身；取出来喂算法是应用层的事。
    const std::vector<u8>& BrushMask() const { return brushMask_; }
    u32 BrushMaskWidth() const { return maskW_; }
    u32 BrushMaskHeight() const { return maskH_; }
    void ClearBrushMask();
    // 在屏幕坐标处擦一个圆（右键用；菜单由应用层决定是否拦下）
    void EraseAt(Point screenPoint);

    // ---- 魔棒样本点（对齐 C# 的 MagicWandPositivePoints / NegativePoints）----
    // 控件只收集点位，提取算法由宿主实现。
    const std::vector<Point>& MagicWandPositive() const { return mwPositive_; }
    const std::vector<Point>& MagicWandNegative() const { return mwNegative_; }
    void ClearMagicWandSamples();
    void AddMagicWandPositive(Point img);
    void AddMagicWandNegative(Point img);
    std::function<void()> onMagicWandChanged;

    // 形状变化时回调（应用层据此重算算法）
    std::function<void()> onRoisChanged;
    // 绘制进度回调（顶点数；0 = 没有未完成的折线）→ 应用层刷状态栏
    std::function<void(size_t)> onDrawProgress;

    const std::vector<RoiShape>& Shapes() const { return shapes_; }
    // 只取旋转矩形（算法层用；顺序与 Shapes() 中的矩形一致）
    std::vector<RoiRect> GetRois() const;
    i32 SelectedIndex() const { return selected_; }
    void ClearRois();
    void RemoveSelected();
    // 结束正在绘制的折线/多边形（切工具、失焦时调用；Enter 也走这里）
    void FinishDrawing() { EndPolyline(); }
    // 是否有未完成的折线（右键据此决定"结束绘制"还是"弹菜单"）
    bool IsDrawing() const { return drawing_ >= 0; }
    // 撤销最后一个顶点（Backspace；撤空则取消整条折线）
    void UndoVertex();

    RoiImageBox(); // 构造里置 focusable：Enter/Esc/Backspace 需要键盘输入
    // 追加一个旋转矩形并选中（拖画/程序生成都走这里）
    void AddRoi(const RoiRect& roi);

    // 画笔 / 魔棒的右键：按下就开始，不等抬起（否则只有松开那一下有反应）
    bool OnRightMouseDown(Point p) override;
    void OnRightMouseUp(Point p) override;

    void Render(Painter& p) override;
    bool OnMouseDown(Point p) override;
    void OnMouseMove(Point p, bool dragging) override;
    void OnMouseUp(Point p) override;
    bool OnKeyDown(i32 vk) override;

    WP_OBJECT_BODY(RoiImageBox)

private:
    enum class Mode { None, Create, Move, Resize, Rotate, VertexMove, PolyDraw, ArcInner, ArcOuter, ArcStart, ArcEnd };

    // 图像坐标 → ROI 本地坐标（已去中心、去旋转）
    Point ToLocal(Point img, const RoiRect& r) const;
    Point ToImage(Point local, const RoiRect& r) const;

    // 矩形手柄（0..3 角点，4..5 旋转，6 中心）
    bool RectHandles(const RoiRect& r, Point out[7]) const;
    // 圆弧手柄（0 内径，1 外径，2 起始角，3 结束角，4 中心）
    bool ArcHandles(const RoiArcData& a, Point out[5]) const;
    i32 HitTestShape(Point imgP) const;                    // 返回形状索引，-1 = 无
    i32 HitTestHandle(Point imgP, i32 shapeIndex) const;   // 编号含义随形状类型而定，-1 = 无
    i32 HitTestVertex(Point imgP, i32 shapeIndex) const;   // 折线/点 ROI 的顶点
    i32 HitTestEdgeInsert(Point imgP, i32 shapeIndex) const; // 折线边中点（插入新顶点）

    void RenderShape(Painter& p, const RoiShape& s, bool selected, bool drawing) const;
    void EndPolyline(); // 结束正在画的折线（双击/Enter/切工具）

    // 画笔 / 魔棒内部实现
    void EnsureMask();
    void StampBrush(Point img, f32 radius, bool erase);
    void StrokeTo(Point img);
    void RenderBrushMask(Painter& p);
    // 底部状态条：`1280x960  ROI:1  Tool:Brush` … `X:523.8 Y:983.1 | L:--  51%`
    void RenderStatusBar(Painter& p) const;

    std::vector<RoiShape> shapes_;
    i32 selected_ = -1;
    i32 drawing_ = -1; // 正在绘制中的折线索引（-1 = 无）

    // 画笔掩膜 + 它的 BGRA 预览（红色半透明叠加层）
    std::vector<u8> brushMask_;
    std::vector<u8> maskPreview_;
    u32 maskW_ = 0;
    u32 maskH_ = 0;
    Rect maskDirty_{}; // 本帧变化的像素矩形（w<=0 = 无变化），给 DrawBgra 做局部重传
    bool painting_ = false;
    bool brushErasing_ = false;
    Point brushLast_{};

    // 魔棒样本点（图像坐标）
    std::vector<Point> mwPositive_;
    std::vector<Point> mwNegative_;

    Mode mode_ = Mode::None;
    i32 activeShape_ = -1;
    i32 activeHandle_ = -1;
    i32 activeVertex_ = -1;
    bool activeIsEdgeInsert_ = false;
    Point dragStartImg_{};
    RoiRect dragOriginal_{};
    Point hoverImg_{};       // 绘制中的鼠标位置（画"下一点"预览线）
    void NotifyDrawProgress();

    // 双击检测（结束折线）
    f32 lastClickTime_ = -1.0f;
    Point lastClickPos_{};
};

} // namespace wp
