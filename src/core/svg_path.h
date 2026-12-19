// 极简 SVG path 解析器：只为把矢量图标画出来。
//
// 为什么需要它：C# 版用 WPF StreamGeometry 存图标（一行 path 字符串，如
//   Icon.Move = "M12 4v16 M4 12h16 M12 4l-2.6 2.6 ..."），
// 而 Direct2D 只能通过 ID2D1GeometrySink 逐段构造几何，没有"从字符串造形状"的入口。
// 与其为 8 个图标各手写一份 sink 调用（难维护、加图标就要改代码），
// 不如把 path 字符串解析成段序列，再统一喂给 sink。
//
// 支持的子集（覆盖 WPF 常用图标即可，不是完整 SVG 规范）：
//   M/m  L/l  H/h  V/v  C/c  Q/q  A/a  Z/z
// 不支持 S/s、T/t（平滑曲线）、多段参数列表的省略写法以外的花活。
// 遇到不认识的命令直接失败返回，不猜。
#pragma once

#include "core/base.h"

#include <string_view>
#include <vector>

namespace wp {

struct PathSeg {
    enum class Kind { Move, Line, Cubic, Quad, Arc, Close };

    Kind kind = Kind::Move;
    f32 x = 0.0f, y = 0.0f;    // 段终点（Move/Line/Cubic/Quad/Arc 都是"去哪"）
    f32 x1 = 0.0f, y1 = 0.0f;  // Cubic/Quad 控制点 1
    f32 x2 = 0.0f, y2 = 0.0f;  // Cubic 控制点 2

    // 椭圆弧参数（SVG 语义：radii + 旋转角 + 两标志）
    f32 rx = 0.0f, ry = 0.0f, rotDeg = 0.0f;
    bool largeArc = false;
    bool sweep = false;
};

// 解析成功返回 true，并把所有段追加到 out。
// 坐标系保持原样（SVG 视角，通常是 24×24 的图标网格），缩放交给绘制端。
bool ParseSvgPath(std::string_view path, std::vector<PathSeg>& out);

// 由段序列估算包围盒（贝塞尔用控制点包络近似，对图标够用）。
bool SvgPathBounds(const std::vector<PathSeg>& segs, f32& x0, f32& y0, f32& x1, f32& y1);

} // namespace wp
