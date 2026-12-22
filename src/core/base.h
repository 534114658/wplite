// WpfLite - 只服务「参数配置面板 / 数据仪表盘」两类界面的声明式 UI 框架
// 基础类型：几何 / 颜色 / 日志。无任何平台依赖。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace wp {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i32 = std::int32_t;
using i64 = std::int64_t;
using f32 = float;

// 设备无关像素（DIP），96 DIP = 1 英寸
constexpr f32 kUndefined = -1.0f;

struct Size {
    f32 w = 0.0f;
    f32 h = 0.0f;
};

struct Point {
    f32 x = 0.0f;
    f32 y = 0.0f;
};

struct Rect {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 w = 0.0f;
    f32 h = 0.0f;

    f32 Right() const { return x + w; }
    f32 Bottom() const { return y + h; }
    bool Contains(Point p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
    Rect Deflate(f32 d) const { return Rect{ x + d, y + d, std::max(0.0f, w - 2 * d), std::max(0.0f, h - 2 * d) }; }
};

struct Thickness {
    f32 l = 0.0f, t = 0.0f, r = 0.0f, b = 0.0f;

    static Thickness All(f32 v) { return Thickness{ v, v, v, v }; }
    f32 Horizontal() const { return l + r; }
    f32 Vertical() const { return t + b; }
};

struct Color {
    f32 r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;

    constexpr Color() = default;
    constexpr Color(f32 R, f32 G, f32 B, f32 A = 1.0f) : r(R), g(G), b(B), a(A) {}

    static Color Hex(std::string_view s);
    u32 ToArgb() const;
    Color WithAlpha(f32 na) const { return Color{ r, g, b, na }; }
};

inline Color Mix(const Color& x, const Color& y, f32 t) {
    return Color{ x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, x.a + (y.a - x.a) * t };
}

// 交互态底色派生：**亮底压暗、暗底提亮**。
//
// 为什么不能一律混白：`Mix(bg, white, t)` 的差值是 `(255 - c) * t`，上限就是 `255 * t`。
// t = 0.14 时绝对值上限 35.7/255，**纯黑底才勉强够，浅色底几乎为 0**
// （`#E1E1E1` 只有 4/255，肉眼完全看不出——实测过）。而框架的主力主题
// （macos-light / material-light / csharp-default）底色都是浅色，正好落在无效区。
//
// 判据（readme00「验证方法论」②）：相邻状态差值 ≥12/255 才看得出来，≥40 才明显。
// 单方向混白违反这条，且**数学上不可能修复**（只能调大 t，但暗底会过曝、亮底仍不够）。
//
// 按感知亮度选方向后，两侧都能拿到足够对比：
//   #FFFFFF → 混黑 0.08 → 差值 20/255
//   #E1E1E1 → 混黑 0.08 → 差值 18/255
//   #12558F → 混白 0.14 → 差值 26/255（感知）
//   #0078D4 → 混白 0.14 → 差值 23/255（感知）
// 阈值 0.55 落在"灰"的两侧，中灰偏暗的 #6C757D（luma 0.45）走提亮，符合预期。
//
// ---- 两个系数不等（down=0.08 / up=0.14）是设计取向，不是疏漏，**别"统一成 0.11"** ----
//
// 差值公式两侧不对称：压暗差值 = c × down（只作用在 c>140 的亮区，最大 255×down）；
// 提亮差值 = (255-c) × up（只作用在 c≤140 的暗区，最大 255×up）。两侧系数各自独立地
// 决定"该侧最强时的强度"：
//   down=0.08 → 亮区差值 11~20：浅色主题是框架主力，hover 要克制（20 已过"可见"线，
//               再重会显笨重，Mac/Win11 的浅色 hover 都是这种幅度）
//   up=0.14   → 暗区差值 16~36：深色背景整体对比度低，且 sRGB gamma 编码下暗区
//               相同码值差对应的相对亮度变化更小，需要更大的 Δ 才看得出来
// 若统一成 0.11：亮区差值升到 ≤28（浅色 UI 过重）、暗区降到 ≤28（深色 UI 偏轻）——
// **两侧同时变差**。这个组合是在 11 种底色上实测选定的（2026-12-13），动之前先跑 build/tinttest。
inline Color StateTint(const Color& bg, f32 up = 0.14f, f32 down = 0.08f) {
    const f32 luma = 0.299f * bg.r + 0.587f * bg.g + 0.114f * bg.b;
    if (luma > 0.55f) return Mix(bg, Color{ 0.0f, 0.0f, 0.0f, bg.a }, down);
    return Mix(bg, Color{ 1.0f, 1.0f, 1.0f, bg.a }, up);
}

inline f32 Clamp01(f32 v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// ---------------- 文本编码 ----------------
// 输入来自 Win32（UTF-16），内部一律 UTF-8（std::string）。
std::string ToUtf8(const std::wstring& w);
std::wstring ToWide(const std::string& s);

// UTF-8 码点边界移动（文本框光标/删除用，避免把一个中文字拆成两半）
// UTF-8 字节偏移处的码点值（越界返回 0）。与 NextCodepoint 配套做码点遍历。
u32 DecodeAt(const std::string& s, size_t pos);
size_t PrevCodepoint(const std::string& s, size_t pos);
size_t NextCodepoint(const std::string& s, size_t pos);

// 日志：输出到调试器 + stderr（Debug 构建同时写 %TEMP%\wpflite.log）
void LogInfo(const char* fmt, ...);

// 日志分类开关（默认全关）。
// 设环境变量 WP_LOG 才输出诊断类日志，避免刷屏淹没调用方自己的 stdout
// （典型：调用方 AllocConsole 接住第三方 DLL 的日志时，我们的布局转储/命中测试会把关键错误冲掉）。
//   WP_LOG=1              全开
//   WP_LOG=hit,layout     只开指定类别
// 类别名见各处 LogEnabled("xxx")：
//   hit      每次点击的命中测试结果（最吵）
//   layout   TextBlock 多行排版诊断
//   dumptree 布局树坐标转储
//   window   窗口创建尺寸
bool LogEnabled(const char* category);

// 库版本字符串："WpfLite 0.2.0 (Sep 18 2026 14:22:07)"
// 调用方启动时打一行日志，排查"链接的是哪一版库"（拿旧 lib 会导致
// "明明源码有这个功能却编译不过/行为不对"，这类问题已经踩过两次）。
const char* VersionString();

} // namespace wp
