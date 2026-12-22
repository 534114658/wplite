// 渲染抽象 + Windows(D2D/DWrite) 实现入口。
// 上层的 Element 只依赖 ITextEngine / Painter 两个纯虚接口，
// 换 Skia 只需新增一份实现，不改任何控件代码。
#pragma once

#include "core/base.h"

// windows.h 会把 DrawText 宏定义成 DrawTextW，这里统一免疫
#ifdef DrawText
#undef DrawText
#endif

#ifdef _WIN32
struct HWND__;
using HWND = HWND__*;
#endif

namespace wp {

// ---------------- 文本 ----------------
class TextLayout {
public:
    virtual ~TextLayout() = default;
    virtual Size GetSize() const = 0;

    // ---- 精确文本测量（DWrite 原生 HitTest；后端不支持时返回默认值） ----
    // 索引一律 UTF-8 字节偏移（码点边界），与控件层（TextBox/LogView 的选区列）一致。
    // DWrite 内部是 UTF-16 索引，实现负责换算。
    struct Hit {
        i32 index = 0;          // 最近码点边界（UTF-8 字节偏移）
        bool trailing = false;  // 点击落在字符后半
    };
    // 像素 → 码点边界。y 用于多行 layout 定行；单行 layout 忽略 y。
    virtual Hit HitTestPoint(f32 x, f32 y) const { return {}; }
    // 码点边界 → 该边界的前导 x（越界按末尾处理）。
    virtual f32 XOfIndex(i32 utf8ByteOffset) const { return 0.0f; }

    // ---- 行度量 / 位置（多行文本控件用：按行画选区、按行上下移动、光标矩形）----
    // 单行/未实现的布局默认返回"1 行、全量区间"，调用方不必判空。
    struct Line {
        i32 start = 0;      // 行首 UTF-8 字节偏移
        i32 end = 0;        // 行尾 UTF-8 字节偏移（含行尾换行符）
        f32 top = 0.0f;     // 行顶 y（相对 layout 原点）
        f32 height = 0.0f;  // 行高
    };
    struct CaretPos {
        f32 x = 0.0f;
        f32 y = 0.0f;       // 所在行行顶（相对 layout 原点）
        f32 height = 0.0f;  // 所在行行高
    };
    virtual i32 LineCount() const { return 1; }
    virtual Line LineAt(i32 line) const {
        (void)line;
        Line l;
        l.start = 0;
        l.end = static_cast<i32>(0);
        return l;
    }
    // 码点边界 → 该处插入点的 x / 行顶 y / 行高。
    virtual CaretPos PosOfIndex(i32 utf8ByteOffset) const { return {}; }
};

class ITextEngine {
public:
    virtual ~ITextEngine() = default;
    // fontSize 单位 DIP；maxWidth<=0 表示不换行。中文换行/断行由后端负责。
    // ellipsis=true：单行 + 尾部省略号（WPF TextTrimming="CharacterEllipsis"）。
    // 与 maxWidth<=0 的区别：maxWidth<=0 是"不换行但硬裁"，ellipsis 是"不换行且末尾补 …"。
    virtual std::shared_ptr<TextLayout> CreateLayout(const std::string& utf8Text, f32 fontSize, bool bold,
                                                     f32 maxWidth, bool ellipsis = false) = 0;
};

ITextEngine& TextEngine();

// ---------------- 绘制 ----------------
enum class HAlign { Left, Center, Right };
enum class VAlign { Top, Middle, Bottom };

// ---------------- 位图 ----------------
// 与后端无关的位图句柄。像素格式固定 BGRA32（straight alpha），由实现转换。
class Bitmap {
public:
    virtual ~Bitmap() = default;
    virtual Size GetSize() const = 0;
};

class Painter {
public:
    virtual ~Painter() = default;

    virtual void FillRect(const Rect& r, const Color& c) = 0;
    virtual void FillRoundRect(const Rect& r, f32 radius, const Color& c) = 0;
    virtual void StrokeRoundRect(const Rect& r, f32 radius, const Color& c, f32 width = 1.0f) = 0;
    // 描边矩形（直角）。基类直接转发给 radius=0 的圆角版本——后端省一份实现，
    // 调用点用这个名字语义更直白（特别是画检测框/ROI 时）。
    virtual void StrokeRect(const Rect& r, const Color& c, f32 width = 1.0f) {
        StrokeRoundRect(r, 0.0f, c, width);
    }
    virtual void FillCircle(Point center, f32 radius, const Color& c) = 0;

    // 柔和投影（卡片影）。用多层渐扩圆角矩形填充叠出羽化，不依赖后端模糊效果——
    // 所有 Painter 实现开箱可用；外淡内浓，视觉近似 Fluent 2 卡片影
    // （替代 WPF 的 DropShadowEffect）。用法：**先 DrawShadow 再画卡片本体**。
    //   blur    羽化半径（DIP），<=0.5 不画
    //   offsetY 垂直偏移（DIP），正向向下
    //   c       c.a 控制整体强度（典型 0.10~0.18 的黑色）
    virtual void DrawShadow(const Rect& r, f32 radius, f32 blur, f32 offsetY, const Color& c) {
        if (blur <= 0.5f || c.a <= 0.004f) return;
        constexpr int kLayers = 6;
        for (int i = kLayers; i >= 1; --i) {
            const f32 t = static_cast<f32>(i) / static_cast<f32>(kLayers);  // 1 = 最外圈
            const f32 grow = blur * t;
            const f32 a = c.a * (1.0f - t) * (1.0f - t) * 0.55f;
            if (a <= 0.004f) continue;
            FillRoundRect(Rect{ r.x - grow, r.y - grow + offsetY, r.w + grow * 2.0f, r.h + grow * 2.0f },
                          std::max(0.0f, radius + grow), c.WithAlpha(a));
        }
    }
    virtual void StrokeLine(Point a, Point b, const Color& c, f32 width = 1.0f) = 0;

    // 画一条 SVG path（矢量图标用）：按设计网格等比缩放居中到 box，只描边、不填充。
    //
    // `gridSize` 是 path 使用的设计网格（图标集通常是 24 ）—— path 在网格里占多大就画多大。
    // **相对比例必须原样保留**：图标集里三角形占 11×14、四边形占满 24，这是设计者有意安排的；
    // 如果改成"每个 path 按自身包围盒撑满"，小的会被放大、大的被压缩，最后全部一样大，
    // 圆形（外切正方形 21.5% 是空的）就会永远比三角形显小一号。
    // C# WPF 的 Path 默认 Stretch=None，坐标即最终像素，正是这个语义。
    //
    // gridSize 无效（<= 0.5）时直接不画 —— 没有"自动猜"的兜底，猜错画出来的就是错的。
    virtual void StrokeSvgPath(std::string_view svg, const Rect& box, const Color& c, f32 width,
                               f32 gridSize) = 0;

    // 把一张 BGRA 像素直接画到 dest（内部按 (像素指针, 宽, 高) 缓存纹理：
    // 同一块缓冲反复调用只重传一次，适合"每帧内容会变"的叠加层，比如画笔掩膜预览）。
    // dirtyPixels：本帧变化的像素矩形（图像坐标，整数）。传了就只重传这一块，
    // 不传 = 整张重传。大图上画笔拖动靠它避免每帧上传几十 MB。
    virtual void DrawBgra(const u8* bgra, u32 width, u32 height, const Rect& dest, f32 alpha = 1.0f,
                          const Rect* dirtyPixels = nullptr) = 0;

    // 画环形扇区（圆弧 ROI）：内弧 + 外弧 + 两条径向边。
    // 用真圆弧段（D2D 的 AddArc），不是折线逼近——和 WPF StreamGeometry.ArcTo 等价。
    // 角度为度，0 = +X 轴，正值在 Y 向下的坐标系里表现为视觉顺时针
    //（与 cv::RotatedRect.angle / RoiArc 的约定一致）。
    // spanDeg >= 359.99 时画两个同心圆，不画径向边。
    virtual void StrokeAnnulus(Point center, f32 innerRadius, f32 outerRadius, f32 startDeg, f32 spanDeg,
                               const Color& c, f32 width = 1.5f) = 0;

    // 折线 / 多边形（图表用）。
    //
    // closed=false：开放折线（`BeginFigure(..., FALSE)` + 只描边）——折线图的曲线
    // closed=true ：闭合多边形（`EndFigure(CLOSED)` + 填充）——柱状图/面积图/雷达图
    //
    // 为什么用同一对 (点列, closed) 而不是各开一个原语：
    // 两者在 D2D 侧的唯一差别就是 BeginFigure/EndFigure 的那个 BOOL 参数，
    // 拆成两个函数会让后端实现重复一遍坐标变换和几何构建。
    //
    // 少于 2 个点直接不画（一个点构不成线，也构不成面；静默跳过比画个点更符合"图表"语义）
    virtual void DrawPolyline(const std::vector<Point>& pts, const Color& c, f32 width, bool closed = false) = 0;
    virtual void FillPolygon(const std::vector<Point>& pts, const Color& c) = 0;

    virtual void PushClip(const Rect& r) = 0;
    // 圆角裁剪（Border 圆角裁子内容 / 缩略图圆角）：与 PushClip 共用同一栈，PopClip 配对弹出。
    // 默认退化成矩形裁剪（非 D2D 后端可用），D2D 实现走几何遮罩图层（真圆角）。
    virtual void PushRoundedClip(const Rect& r, f32 radius) {
        (void)radius;
        PushClip(r);
    }
    virtual void PopClip() = 0;

    virtual void DrawText(TextLayout& layout, const Rect& box, const Color& c, HAlign h = HAlign::Left,
                          VAlign v = VAlign::Top) = 0;
    virtual Size MeasureText(TextLayout& layout) = 0;

    // 位图：bgra 为 BGRA32 像素（alpha 全 255 视为不透明），stride 为每行字节数
    virtual std::shared_ptr<Bitmap> CreateBitmap(const u8* bgra, u32 width, u32 height, u32 stride) = 0;
    virtual void DrawBitmap(Bitmap& bmp, const Rect& dest) = 0;
};

// 设备与帧管理（Windows: Direct2D HwndRenderTarget，软件回退 WARP）
class RenderHost {
public:
    RenderHost();
    ~RenderHost();
    RenderHost(const RenderHost&) = delete;
    RenderHost& operator=(const RenderHost&) = delete;

    bool Attach(HWND hwnd, f32 dpi, u32 pixelWidth, u32 pixelHeight);
    void Detach();
    void Resize(u32 pixelWidth, u32 pixelHeight);
    void SetDpi(f32 dpi);

    Painter* GetPainter() const;
    bool BeginFrame();
    void EndFrame();
    f32 GetDpi() const;
    bool IsReady() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wp
