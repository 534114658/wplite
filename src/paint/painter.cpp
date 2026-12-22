// Direct2D 光栅 + DirectWrite 文本：Windows 后端实现。
// 关键点：
//  1) RenderTarget 按 effective DPI 设置 SetDpi，绘制坐标全部是 DIP → 高 DPI 下矢量清晰；
//  2) 文字走 IDWriteTextLayout，中文换行/字形回退交给系统（Microsoft YaHei UI 首选字体）；
//  3) 颜色画刷按 ARGB 缓存，避免每帧成百上千次 COM 对象创建。
#include "paint/painter.h"
#include "core/svg_path.h"

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>
#include <windows.h>

// windows.h 的 DrawText → DrawTextW 宏会污染类成员函数名
#ifdef DrawText
#undef DrawText
#endif

#include <unordered_map>

namespace wp {
namespace {

template <class T>
class ComPtr {
public:
    ComPtr() = default;
    ~ComPtr() { Reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    ComPtr(ComPtr&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    ComPtr& operator=(ComPtr&& o) noexcept {
        if (this != &o) {
            Reset();
            p_ = o.p_;
            o.p_ = nullptr;
        }
        return *this;
    }

    void Reset() {
        if (p_) {
            p_->Release();
            p_ = nullptr;
        }
    }
    T* Get() const { return p_; }
    T** Put() {
        Reset();
        return &p_;
    }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }

private:
    T* p_ = nullptr;
};

std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// ------------------------- DirectWrite -------------------------
class DWriteTextLayout : public TextLayout {
public:
    ComPtr<IDWriteTextLayout> layout;
    std::string utf8;  // 原 UTF-8 文本：HitTest 接口的 UTF-16↔UTF-8 索引换算需要
    std::wstring wide;
    Size size{};
    Size GetSize() const override { return size; }

    // UTF-16 单元索引 → UTF-8 字节偏移（截断到不越过该单元的码点边界）
    i32 U16ToU8(u32 u16Index) const {
        i32 bytes = 0;
        u32 units = 0;
        size_t i = 0;
        while (i < utf8.size() && units < u16Index) {
            const size_t next = NextCodepoint(utf8, i);
            const u32 cp = DecodeAt(utf8, i);
            units += (cp > 0xFFFF) ? 2u : 1u;
            bytes = static_cast<i32>(next);
            i = next;
        }
        return bytes;
    }
    // UTF-8 字节偏移 → UTF-16 单元索引（偏移落在码点中间时按起始码点算）
    u32 U8ToU16(i32 byteOffset) const {
        u32 units = 0;
        i32 i = 0;
        while (i < byteOffset && i < static_cast<i32>(utf8.size())) {
            const size_t next = NextCodepoint(utf8, static_cast<size_t>(i));
            const u32 cp = DecodeAt(utf8, static_cast<size_t>(i));
            units += (cp > 0xFFFF) ? 2u : 1u;
            i = static_cast<i32>(next);
        }
        return units;
    }

    Hit HitTestPoint(f32 x, f32 y) const override {
        Hit h;
        if (!layout) return h;
        BOOL trailing = FALSE, inside = FALSE;
        DWRITE_HIT_TEST_METRICS m{};
        if (SUCCEEDED(layout->HitTestPoint(x, y, &trailing, &inside, &m))) {
            u32 u16 = m.textPosition;
            if (trailing) u16 += m.length;  // 字符后半 → 吸附到字符之后的边界
            h.index = U16ToU8(u16);
            h.trailing = trailing != FALSE;
        }
        return h;
    }
    f32 XOfIndex(i32 byteOffset) const override {
        if (!layout) return 0.0f;
        f32 x = 0.0f, yr = 0.0f;
        DWRITE_HIT_TEST_METRICS m{};
        layout->HitTestTextPosition(U8ToU16(byteOffset), FALSE, &x, &yr, &m);
        return x;
    }

    // ---- 行度量（DWRITE_LINE_METRICS：length 含行尾换行符，newlineLength 是其中换行的个数）----
    i32 LineCount() const override {
        if (!layout) return 1;
        UINT32 n = 0;
        layout->GetLineMetrics(nullptr, 0, &n);
        return n > 0 ? static_cast<i32>(n) : 1;
    }
    Line LineAt(i32 line) const override {
        Line out{};
        if (!layout || line < 0) return out;
        UINT32 n = 0;
        layout->GetLineMetrics(nullptr, 0, &n);
        if (n == 0) return out;
        std::vector<DWRITE_LINE_METRICS> ms(n);
        if (FAILED(layout->GetLineMetrics(ms.data(), n, &n))) return out;
        u32 u16Start = 0;
        f32 top = 0.0f;
        for (UINT32 i = 0; i < n; ++i) {
            const DWRITE_LINE_METRICS& m = ms[i];
            if (static_cast<i32>(i) == line) {
                out.start = U16ToU8(u16Start);
                out.end = U16ToU8(u16Start + m.length);
                out.top = top;
                out.height = m.height;
                return out;
            }
            u16Start += m.length;
            top += m.height;
        }
        return out;
    }
    CaretPos PosOfIndex(i32 byteOffset) const override {
        CaretPos pos{};
        if (!layout) return pos;
        f32 x = 0.0f, y = 0.0f;
        DWRITE_HIT_TEST_METRICS m{};
        if (SUCCEEDED(layout->HitTestTextPosition(U8ToU16(byteOffset), FALSE, &x, &y, &m))) {
            pos.x = x;
            pos.y = y;
            pos.height = m.height;
        }
        return pos;
    }
};

class DWriteTextEngine : public ITextEngine {
public:
    bool Init() {
        if (dwrite_) return true;
        HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                         reinterpret_cast<IUnknown**>(factory_.Put()));
        if (FAILED(hr)) {
            LogInfo("[wp] DWriteCreateFactory failed 0x%08lX", static_cast<unsigned long>(hr));
            return false;
        }
        dwrite_ = factory_.Get();
        return true;
    }

    IDWriteFactory* Factory() const { return dwrite_; }

    std::shared_ptr<TextLayout> CreateLayout(const std::string& utf8Text, f32 fontSize, bool bold,
                                             f32 maxWidth, bool ellipsis = false) override {
        Init();
        auto res = std::make_shared<DWriteTextLayout>();
        if (!dwrite_) return res;

        const std::wstring text = Utf8ToWide(utf8Text);
        res->utf8 = utf8Text;
        res->wide = text;
        ComPtr<IDWriteTextFormat> fmt;
        HRESULT hr = dwrite_->CreateTextFormat(
            L"Microsoft YaHei UI", nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, fontSize < 1.0f ? 1.0f : fontSize, L"zh-CN",
            fmt.Put());
        if (FAILED(hr)) {
            // 次选字体
            dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                      DWRITE_FONT_STRETCH_NORMAL, fontSize, L"zh-CN", fmt.Put());
        }
        if (!fmt) return res;

        // ellipsis 语义是"单行 + 末尾省略号"（WPF CharacterEllipsis）：必须 NO_WRAP，
        // 否则文本会先折行、省略号只在最后一行出现，和调用方期望的"一行塞不下就截"不符。
        fmt->SetWordWrapping((ellipsis || maxWidth <= 0.0f) ? DWRITE_WORD_WRAPPING_NO_WRAP
                                                            : DWRITE_WORD_WRAPPING_WRAP);
        if (ellipsis) {
            ComPtr<IDWriteInlineObject> sign;
            if (SUCCEEDED(dwrite_->CreateEllipsisTrimmingSign(fmt.Get(), sign.Put()))) {
                const DWRITE_TRIMMING trimming{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
                fmt->SetTrimming(&trimming, sign.Get());
            }
        }
        fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

        ComPtr<IDWriteTextLayout> tl;
        hr = dwrite_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), fmt.Get(),
                                       maxWidth > 0.0f ? maxWidth : 1.0e6f, 1.0e6f, tl.Put());
        if (FAILED(hr) || !tl) return res;

        DWRITE_TEXT_METRICS m{};
        if (SUCCEEDED(tl->GetMetrics(&m))) {
            res->size = Size{ m.widthIncludingTrailingWhitespace, m.height };
        }
        res->layout = std::move(tl);
        return res;
    }

private:
    ComPtr<IDWriteFactory> factory_;
    IDWriteFactory* dwrite_ = nullptr;
};

DWriteTextEngine& Engine() {
    static DWriteTextEngine engine;
    return engine;
}

// ------------------------- Direct2D -------------------------
class D2DBitmap : public Bitmap {
public:
    ComPtr<ID2D1Bitmap> bitmap;
    Size size{};
    Size GetSize() const override { return size; }
};

class D2DPainter : public Painter {
public:
    void SetTarget(ID2D1RenderTarget* rt, ID2D1Factory* factory) {
        rt_ = rt;
        factory_ = factory;
        brushes_.clear();
    }
    void InvalidateBrushes() { brushes_.clear(); }

    void FillRect(const Rect& r, const Color& c) override {
        if (!rt_ || r.w <= 0.0f || r.h <= 0.0f || c.a <= 0.001f) return;
        rt_->FillRectangle(ToRect(r), Brush(c));
    }

    void FillRoundRect(const Rect& r, f32 radius, const Color& c) override {
        if (!rt_ || r.w <= 0.0f || r.h <= 0.0f || c.a <= 0.001f) return;
        const f32 rad = std::min(radius, std::min(r.w, r.h) * 0.5f);
        if (rad <= 0.5f) {
            rt_->FillRectangle(ToRect(r), Brush(c));
            return;
        }
        rt_->FillRoundedRectangle(D2D1::RoundedRect(ToRect(r), rad, rad), Brush(c));
    }

    void StrokeRoundRect(const Rect& r, f32 radius, const Color& c, f32 width) override {
        if (!rt_ || r.w <= 0.0f || r.h <= 0.0f || c.a <= 0.001f) return;
        const f32 rad = std::min(radius, std::min(r.w, r.h) * 0.5f);
        const f32 half = width * 0.5f;
        const Rect in = Rect{ r.x + half, r.y + half, std::max(0.0f, r.w - width), std::max(0.0f, r.h - width) };
        if (rad <= 0.5f) {
            rt_->DrawRectangle(ToRect(in), Brush(c), width);
            return;
        }
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(ToRect(in), rad, rad), Brush(c), width);
    }

    void FillCircle(Point center, f32 radius, const Color& c) override {
        if (!rt_ || radius <= 0.0f || c.a <= 0.001f) return;
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(center.x, center.y), radius, radius), Brush(c));
    }

    void StrokeLine(Point a, Point b, const Color& c, f32 width) override {
        if (!rt_ || c.a <= 0.001f) return;
        rt_->DrawLine(D2D1::Point2F(a.x, a.y), D2D1::Point2F(b.x, b.y), Brush(c), width);
    }

    void StrokeSvgPath(std::string_view svg, const Rect& box, const Color& c, f32 width,
                       f32 gridSize) override {
        if (!rt_ || !factory_ || c.a <= 0.001f || box.w <= 0.0f || box.h <= 0.0f) return;
        if (!(gridSize > 0.5f)) return;   // 网格无效是调用方的错，画出来一定是错的

        std::vector<PathSeg> segs;
        if (!ParseSvgPath(svg, segs)) return;

        // 按设计网格等比缩放并居中。
        //
        // 只有这一套语义：path 在网格里占多大就画多大，图标集内部的相对比例原样保留。
        // （曾经另有一套"按 path 自身包围盒撑满"的逻辑，会把小图标放大、大图标压缩，
        //  最后所有图标一样大 —— 圆形因此永远比三角形小一号。已删除，不再保留分支。）
        const f32 s = std::min(box.w, box.h) / gridSize;
        const f32 ox = box.x + (box.w - gridSize * s) * 0.5f;
        const f32 oy = box.y + (box.h - gridSize * s) * 0.5f;
        auto tx = [&](f32 x) { return ox + x * s; };
        auto ty = [&](f32 y) { return oy + y * s; };

        ComPtr<ID2D1PathGeometry> geo;
        if (FAILED(factory_->CreatePathGeometry(geo.Put()))) return;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geo->Open(sink.Put()))) return;

        Point pen{ 0.0f, 0.0f };
        bool open = false;
        auto ensureOpen = [&]() {
            if (!open) {
                sink->BeginFigure(D2D1::Point2F(tx(pen.x), ty(pen.y)), D2D1_FIGURE_BEGIN_HOLLOW);
                open = true;
            }
        };

        for (const auto& sg : segs) {
            switch (sg.kind) {
            case PathSeg::Kind::Move:
                if (open) {
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    open = false;
                }
                pen = Point{ sg.x, sg.y };
                ensureOpen();
                break;
            case PathSeg::Kind::Line:
                ensureOpen();
                sink->AddLine(D2D1::Point2F(tx(sg.x), ty(sg.y)));
                pen = Point{ sg.x, sg.y };
                break;
            case PathSeg::Kind::Cubic:
                ensureOpen();
                sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(tx(sg.x1), ty(sg.y1)),
                                                    D2D1::Point2F(tx(sg.x2), ty(sg.y2)),
                                                    D2D1::Point2F(tx(sg.x), ty(sg.y))));
                pen = Point{ sg.x, sg.y };
                break;
            case PathSeg::Kind::Quad: {
                ensureOpen();
                // 二次贝塞尔转三次：C1 = P0 + 2/3(Q-P0)，C2 = P2 + 2/3(Q-P2)
                const f32 qx = tx(sg.x1), qy = ty(sg.y1);
                const f32 c1x = tx(pen.x) + 2.0f / 3.0f * (qx - tx(pen.x));
                const f32 c1y = ty(pen.y) + 2.0f / 3.0f * (qy - ty(pen.y));
                const f32 c2x = tx(sg.x) + 2.0f / 3.0f * (qx - tx(sg.x));
                const f32 c2y = ty(sg.y) + 2.0f / 3.0f * (qy - ty(sg.y));
                sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(c1x, c1y), D2D1::Point2F(c2x, c2y),
                                                    D2D1::Point2F(tx(sg.x), ty(sg.y))));
                pen = Point{ sg.x, sg.y };
                break;
            }
            case PathSeg::Kind::Arc:
                ensureOpen();
                sink->AddArc(D2D1::ArcSegment(
                    D2D1::Point2F(tx(sg.x), ty(sg.y)),
                    D2D1::SizeF(std::max(0.1f, sg.rx * s), std::max(0.1f, sg.ry * s)), sg.rotDeg,
                    sg.sweep ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                    sg.largeArc ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
                pen = Point{ sg.x, sg.y };
                break;
            case PathSeg::Kind::Close:
                if (open) {
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    open = false;
                }
                pen = Point{ sg.x, sg.y };
                break;
            }
        }
        if (open) sink->EndFigure(D2D1_FIGURE_END_OPEN);
        if (FAILED(sink->Close())) return;

        rt_->DrawGeometry(geo.Get(), Brush(c), width);
    }

    // 每帧内容会变的 BGRA 叠加层（画笔掩膜预览）：
    // 按"缓冲地址 + 尺寸"识别同一张图，命中就走 CopyFromMemory 重传内容，
    // 避免每帧 CreateBitmap 泄漏 COM 对象。
    void DrawBgra(const u8* bgra, u32 width, u32 height, const Rect& dest, f32 alpha,
                  const Rect* dirtyPixels) override {
        if (!rt_ || !bgra || width == 0 || height == 0 || alpha <= 0.001f) return;

        struct Cache {
            const u8* ptr = nullptr;
            u32 w = 0, h = 0;
            const void* owner = nullptr; // 创建这张 bitmap 的渲染目标；rt 重建后旧 bitmap 失效
            ComPtr<ID2D1Bitmap> bmp;
        };
        static Cache cache; // 单帧内只有一个叠加层，静态缓存足够

        // owner 校验：窗口 Resize 会重建渲染目标，旧 bitmap 属于已销毁的 rt，
        // 此时 CopyFromMemory 会静默失败、叠加层整个消失。
        const bool sameSurface = cache.ptr == bgra && cache.w == width && cache.h == height && cache.bmp &&
                                 cache.owner == rt_;
        const D2D1_SIZE_U size = D2D1::SizeU(width, height);
        const D2D1_BITMAP_PROPERTIES props =
            D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));

        if (!sameSurface) {
            // 新缓冲 / 尺寸变了 / 渲染目标换了：整张建一次
            if (FAILED(rt_->CreateBitmap(size, bgra, width * 4u, props, cache.bmp.Put()))) return;
            cache.ptr = bgra;
            cache.w = width;
            cache.h = height;
            cache.owner = rt_;
        } else if (dirtyPixels && dirtyPixels->w >= 1.0f && dirtyPixels->h >= 1.0f) {
            // 局部更新：只重传变化的那块（C# 的 WriteableBitmap.AddDirtyRect 同款思路）
            const u32 x0 = static_cast<u32>(std::max(0.0f, dirtyPixels->x));
            const u32 y0 = static_cast<u32>(std::max(0.0f, dirtyPixels->y));
            const u32 x1 = std::min(width, static_cast<u32>(dirtyPixels->x + dirtyPixels->w));
            const u32 y1 = std::min(height, static_cast<u32>(dirtyPixels->y + dirtyPixels->h));
            if (x1 > x0 && y1 > y0) {
                const D2D1_RECT_U region = D2D1::RectU(x0, y0, x1, y1);
                // CopyFromMemory 的 srcData 必须指向 dstRect 左上角那个像素，pitch 仍是整张的行宽
                const u8* src = bgra + (static_cast<size_t>(y0) * width + x0) * 4u;
                if (FAILED(cache.bmp->CopyFromMemory(&region, src, width * 4u))) return;
            }
        } else if (FAILED(cache.bmp->CopyFromMemory(nullptr, bgra, width * 4u))) {
            return;
        }

        const D2D1_RECT_F dst = D2D1::RectF(dest.x, dest.y, dest.x + dest.w, dest.y + dest.h);
        rt_->DrawBitmap(cache.bmp.Get(), &dst, alpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    // 环形扇区：和 WPF 的 StreamGeometry 四步等价    //   内弧 start→end（顺时针）→ 径向线 → 外弧 end→start（逆时针）→ 闭合
    void StrokeAnnulus(Point center, f32 innerRadius, f32 outerRadius, f32 startDeg, f32 spanDeg,
                       const Color& c, f32 width) override {
        if (!rt_ || !factory_ || c.a <= 0.001f || outerRadius <= 0.0f) return;

        const f32 ir = std::max(0.0f, std::min(innerRadius, outerRadius));
        const f32 orad = outerRadius;

        // 整圈：画两个同心圆（起止角重合时 ArcTo 会退化，WPF 那边也是这么绕开的）
        if (spanDeg >= 359.99f) {
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(center.x, center.y), orad, orad), Brush(c), width);
            if (ir > 0.01f) {
                rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(center.x, center.y), ir, ir), Brush(c), width);
            }
            return;
        }

        constexpr f32 kDeg = 3.14159265358979f / 180.0f;
        const f32 s = startDeg * kDeg;
        const f32 e = (startDeg + spanDeg) * kDeg;
        const bool large = spanDeg > 180.0f;
        const auto arcSize = large ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;

        auto at = [&](f32 r, f32 rad) { return D2D1::Point2F(center.x + std::cos(rad) * r, center.y + std::sin(rad) * r); };

        ComPtr<ID2D1PathGeometry> geo;
        if (FAILED(factory_->CreatePathGeometry(geo.Put()))) return;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geo->Open(sink.Put()))) return;

        // 内弧：start → end，角度递增 = Y 向下坐标系里的顺时针
        sink->BeginFigure(at(ir, s), D2D1_FIGURE_BEGIN_HOLLOW);
        if (ir > 0.01f) {
            sink->AddArc(D2D1::ArcSegment(at(ir, e), D2D1::SizeF(ir, ir), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                          arcSize));
        } else {
            sink->AddLine(at(0.0f, e)); // 内径为 0：退化成圆心到弧的直线
        }
        // 径向线：内弧终点 → 外弧终点
        sink->AddLine(at(orad, e));
        // 外弧：end → start，角度递减 = 逆时针
        sink->AddArc(
            D2D1::ArcSegment(at(orad, s), D2D1::SizeF(orad, orad), 0.0f, D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                             arcSize));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (FAILED(sink->Close())) return;

        rt_->DrawGeometry(geo.Get(), Brush(c), width);
    }

    void DrawPolyline(const std::vector<Point>& pts, const Color& c, f32 width, bool closed) override {
        if (!rt_ || !factory_ || c.a <= 0.001f) return;
        if (pts.size() < 2) return;  // 一个点构不成线

        ComPtr<ID2D1PathGeometry> geo;
        if (FAILED(factory_->CreatePathGeometry(geo.Put()))) return;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geo->Open(sink.Put()))) return;

        sink->BeginFigure(D2D1::Point2F(pts[0].x, pts[0].y), D2D1_FIGURE_BEGIN_HOLLOW);
        for (size_t i = 1; i < pts.size(); ++i) {
            sink->AddLine(D2D1::Point2F(pts[i].x, pts[i].y));
        }
        // 闭合标志就在这一个参数上：折线图用 OPEN，雷达图/多边形用 CLOSED
        sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        sink->Close();

        rt_->DrawGeometry(geo.Get(), Brush(c), width);
    }

    void FillPolygon(const std::vector<Point>& pts, const Color& c) override {
        if (!rt_ || !factory_ || c.a <= 0.001f) return;
        if (pts.size() < 3) return;  // 少于三个点围不出面积

        ComPtr<ID2D1PathGeometry> geo;
        if (FAILED(factory_->CreatePathGeometry(geo.Put()))) return;
        ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(geo->Open(sink.Put()))) return;

        // 填充用的图必须是闭合的（开放折线填充出来是"从起点到终点的直线补边"，
        // 面积图正是要这个效果，所以这里也走 CLOSED —— 顶点由调用方决定，
        // 比如面积图会自己把首尾拉到基线上）
        sink->BeginFigure(D2D1::Point2F(pts[0].x, pts[0].y), D2D1_FIGURE_BEGIN_FILLED);
        for (size_t i = 1; i < pts.size(); ++i) {
            sink->AddLine(D2D1::Point2F(pts[i].x, pts[i].y));
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();

        rt_->FillGeometry(geo.Get(), Brush(c));
    }

    void PushClip(const Rect& r) override {
        if (!rt_) return;
        rt_->PushAxisAlignedClip(ToRect(r), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        clipKinds_.push_back(0);
    }

    // 圆角裁剪：D2D 的轴对齐 clip 做不出圆角，用带几何遮罩的 Layer 实现。
    // 与 PushClip 共用同一条栈：PopClip 按栈顶种类配对弹出（AxisAlignedClip / Layer 不能互弹）。
    void PushRoundedClip(const Rect& r, f32 radius) override {
        if (!rt_) return;
        const f32 rad = std::min(radius, std::min(r.w, r.h) * 0.5f);
        if (rad <= 0.5f) {
            PushClip(r);
            return;
        }
        if (!factory_) {
            PushClip(r);
            return;
        }
        ComPtr<ID2D1RoundedRectangleGeometry> geo;
        const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(ToRect(r), rad, rad);
        if (FAILED(factory_->CreateRoundedRectangleGeometry(rr, geo.Put()))) {
            PushClip(r);
            return;
        }
        // ★ 关键：D2D 在 Layer 内不能画 ClearType 文本 —— 命中 DirectWrite 的 ClearType 字形会被
        //   静默丢弃（实测：圆角 Border 里的文字全不见，换成图片就正常）。进层前切 GRAYSCALE，
        //   出层恢复，嵌套层用栈保存上一个模式。
        const D2D1_TEXT_ANTIALIAS_MODE prevAa = rt_->GetTextAntialiasMode();
        textAa_.push_back(prevAa);
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        const D2D1_LAYER_PARAMETERS lp = D2D1::LayerParameters(
            ToRect(r), geo.Get(), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->PushLayer(lp, nullptr);
        clipKinds_.push_back(1);
    }

    void PopClip() override {
        if (!rt_ || clipKinds_.empty()) return;
        const u8 kind = clipKinds_.back();
        clipKinds_.pop_back();
        if (kind == 1) {
            rt_->PopLayer();
            if (!textAa_.empty()) {
                rt_->SetTextAntialiasMode(textAa_.back());
                textAa_.pop_back();
            }
        } else {
            rt_->PopAxisAlignedClip();
        }
    }

    void DrawText(TextLayout& layout, const Rect& box, const Color& c, HAlign h, VAlign v) override {
        if (!rt_ || c.a <= 0.001f) return;
        auto& dl = static_cast<DWriteTextLayout&>(layout);
        if (!dl.layout) return;
        const Size ts = dl.size;
        f32 x = box.x;
        if (h == HAlign::Center) x = box.x + (box.w - ts.w) * 0.5f;
        else if (h == HAlign::Right) x = box.x + box.w - ts.w;
        f32 y = box.y;
        if (v == VAlign::Middle) y = box.y + (box.h - ts.h) * 0.5f;
        else if (v == VAlign::Bottom) y = box.y + box.h - ts.h;
        rt_->DrawTextLayout(D2D1::Point2F(x, y), dl.layout.Get(), Brush(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    Size MeasureText(TextLayout& layout) override { return static_cast<DWriteTextLayout&>(layout).size; }

    std::shared_ptr<Bitmap> CreateBitmap(const u8* bgra, u32 width, u32 height, u32 stride) override {
        if (!rt_ || !bgra || width == 0 || height == 0) return nullptr;

        auto out = std::make_shared<D2DBitmap>();
        // ALPHA_MODE_IGNORE：图像数据是不可见 alpha 的 BGR(A)，
        // 用 PREMULTIPLIED 会把半透明像素算成黑边（OpenCV 输出的 alpha 并未预乘）。
        const D2D1_BITMAP_PROPERTIES props =
            D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));

        const HRESULT hr = rt_->CreateBitmap(D2D1::SizeU(width, height), bgra, stride, props, out->bitmap.Put());
        if (FAILED(hr)) {
            LogInfo("[wp] CreateBitmap %ux%u failed 0x%08lX", width, height, static_cast<unsigned long>(hr));
            return nullptr;
        }
        out->size = Size{ static_cast<f32>(width), static_cast<f32>(height) };
        return out;
    }

    void DrawBitmap(Bitmap& bmp, const Rect& dest) override {
        if (!rt_ || dest.w <= 0.0f || dest.h <= 0.0f) return;
        auto& b = static_cast<D2DBitmap&>(bmp);
        if (!b.bitmap) return;
        rt_->DrawBitmap(b.bitmap.Get(), ToRect(dest), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

private:
    static D2D1_RECT_F ToRect(const Rect& r) { return D2D1::RectF(r.x, r.y, r.Right(), r.Bottom()); }

    ID2D1SolidColorBrush* Brush(const Color& c) {
        const u32 key = c.ToArgb();
        auto it = brushes_.find(key);
        if (it != brushes_.end()) return it->second.Get();
        ComPtr<ID2D1SolidColorBrush> b;
        const D2D1_COLOR_F cf = D2D1::ColorF(c.r, c.g, c.b, c.a);
        if (FAILED(rt_->CreateSolidColorBrush(cf, b.Put()))) return nullptr;
        ID2D1SolidColorBrush* raw = b.Get();
        brushes_.emplace(key, std::move(b));
        return raw;
    }

    ID2D1RenderTarget* rt_ = nullptr;
    ID2D1Factory* factory_ = nullptr;
    std::unordered_map<u32, ComPtr<ID2D1SolidColorBrush>> brushes_;
    std::vector<u8> clipKinds_;  // 与 D2D clip/layer 栈一一对应：0=AxisAlignedClip 1=Layer
    // 每个 Layer 入层前保存的文本抗锯齿模式（层内必须是 GRAYSCALE，见 PushRoundedClip 注释）
    std::vector<D2D1_TEXT_ANTIALIAS_MODE> textAa_;
};

} // namespace

ITextEngine& TextEngine() { return Engine(); }

// ------------------------- RenderHost -------------------------
struct RenderHost::Impl {
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1HwndRenderTarget> rt;
    D2DPainter painter;
    HWND hwnd = nullptr;
    f32 dpi = 96.0f;
    u32 pxW = 1;
    u32 pxH = 1;

    bool EnsureFactory() {
        if (factory) return true;
        HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.Put());
        if (FAILED(hr)) {
            LogInfo("[wp] D2D1CreateFactory failed 0x%08lX", static_cast<unsigned long>(hr));
            return false;
        }
        return true;
    }

    bool CreateTarget() {
        if (!EnsureFactory()) return false;
        rt.Reset();
        Engine().Init();

        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_UNKNOWN), dpi, dpi);
        D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProps = D2D1::HwndRenderTargetProperties(
            hwnd, D2D1::SizeU(pxW < 1 ? 1 : pxW, pxH < 1 ? 1 : pxH), D2D1_PRESENT_OPTIONS_IMMEDIATELY);

        HRESULT hr = factory->CreateHwndRenderTarget(props, hwndProps, rt.Put());
        if (FAILED(hr)) {
            // 无 GPU 环境回退到软件光栅（WARP 由系统内部处理）
            props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
            hr = factory->CreateHwndRenderTarget(props, hwndProps, rt.Put());
            if (FAILED(hr)) {
                LogInfo("[wp] CreateHwndRenderTarget failed 0x%08lX", static_cast<unsigned long>(hr));
                return false;
            }
        }
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        rt->SetDpi(dpi, dpi);
        painter.SetTarget(rt.Get(), factory.Get());
        return true;
    }
};

RenderHost::RenderHost() : impl_(std::make_unique<Impl>()) {}
RenderHost::~RenderHost() = default;

bool RenderHost::Attach(HWND hwnd, f32 dpi, u32 pixelWidth, u32 pixelHeight) {
    impl_->hwnd = hwnd;
    impl_->dpi = dpi;
    impl_->pxW = pixelWidth;
    impl_->pxH = pixelHeight;
    return impl_->CreateTarget();
}

void RenderHost::Detach() {
    impl_->painter.SetTarget(nullptr, nullptr);
    impl_->rt.Reset();
    impl_->hwnd = nullptr;
}

void RenderHost::Resize(u32 pixelWidth, u32 pixelHeight) {
    impl_->pxW = pixelWidth < 1 ? 1 : pixelWidth;
    impl_->pxH = pixelHeight < 1 ? 1 : pixelHeight;
    if (impl_->rt) impl_->rt->Resize(D2D1::SizeU(impl_->pxW, impl_->pxH));
}

void RenderHost::SetDpi(f32 dpi) {
    impl_->dpi = dpi <= 0.0f ? 96.0f : dpi;
    if (impl_->rt) impl_->rt->SetDpi(impl_->dpi, impl_->dpi);
}

Painter* RenderHost::GetPainter() const { return &impl_->painter; }
f32 RenderHost::GetDpi() const { return impl_->dpi; }
bool RenderHost::IsReady() const { return static_cast<bool>(impl_->rt); }

bool RenderHost::BeginFrame() {
    if (!impl_->rt) {
        if (!impl_->CreateTarget()) return false;
    }
    impl_->rt->BeginDraw();
    return true;
}

void RenderHost::EndFrame() {
    if (!impl_->rt) return;
    HRESULT hr = impl_->rt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        LogInfo("[wp] D2D target lost, recreating");
        impl_->painter.InvalidateBrushes();
        impl_->CreateTarget();
    }
}

} // namespace wp
