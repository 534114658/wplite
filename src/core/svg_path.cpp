#include "core/svg_path.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace wp {

namespace {

// 解析器游标：SVG path 是紧凑的，数字间可能没有分隔符（"12-3" 要拆成 12 和 -3）
struct Cursor {
    const char* p = nullptr;
    const char* end = nullptr;

    void SkipSeparators() {
        while (p < end) {
            const char c = *p;
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',') {
                ++p;
            } else {
                break;
            }
        }
    }

    bool AtEnd() {
        SkipSeparators();
        return p >= end;
    }

    bool PeekIsNumber() {
        SkipSeparators();
        if (p >= end) return false;
        const char c = *p;
        return (c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.';
    }

    // 读一个浮点数；失败返回 false 且不推进游标
    bool Number(f32& v) {
        SkipSeparators();
        if (p >= end) return false;
        char* stop = nullptr;
        // strtof 需要 null 结尾：把剩余内容拷到栈缓冲（path 都很短）
        char buf[256];
        const size_t n = std::min(sizeof(buf) - 1, static_cast<size_t>(end - p));
        for (size_t i = 0; i < n; ++i) buf[i] = p[i];
        buf[n] = '\0';

        v = std::strtof(buf, &stop);
        if (stop == buf) return false; // 不是数字
        p += (stop - buf);
        return true;
    }

    // 读圆弧标志位：SVG 规定必须是单字符 '0'/'1'，不能带小数点
    bool Flag(bool& v) {
        SkipSeparators();
        if (p >= end) return false;
        if (*p == '0' || *p == '1') {
            v = (*p == '1');
            ++p;
            return true;
        }
        return false;
    }
};

} // namespace

bool ParseSvgPath(std::string_view path, std::vector<PathSeg>& out) {
    Cursor cur{ path.data(), path.data() + path.size() };

    f32 curX = 0.0f, curY = 0.0f;   // 当前点
    f32 startX = 0.0f, startY = 0.0f; // 子路径起点（Z 回到这里）
    char cmd = 0;
    char prevCmd = 0;

    while (!cur.AtEnd()) {
        const char c = *cur.p;

        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            cmd = c;
            ++cur.p;
        } else if (prevCmd == 0) {
            return false; // 一上来就该是命令
        } else if (prevCmd == 'M') {
            cmd = 'L'; // M 之后连续的坐标对视作 L
        } else if (prevCmd == 'm') {
            cmd = 'l';
        } else {
            cmd = prevCmd; // 其他命令隐式重复
        }

        const bool rel = (cmd >= 'a' && cmd <= 'z');
        const char up = static_cast<char>(rel ? (cmd - 32) : cmd);
        f32 a = 0, b = 0, cc = 0, d = 0, e = 0, f = 0;

        switch (up) {
        case 'M': {
            if (!cur.Number(a) || !cur.Number(b)) return false;
            const f32 x = rel ? curX + a : a;
            const f32 y = rel ? curY + b : b;
            PathSeg s;
            s.kind = PathSeg::Kind::Move;
            s.x = x;
            s.y = y;
            out.push_back(s);
            curX = startX = x;
            curY = startY = y;
            break;
        }
        case 'L': {
            if (!cur.Number(a) || !cur.Number(b)) return false;
            const f32 x = rel ? curX + a : a;
            const f32 y = rel ? curY + b : b;
            PathSeg s;
            s.kind = PathSeg::Kind::Line;
            s.x = x;
            s.y = y;
            out.push_back(s);
            curX = x;
            curY = y;
            break;
        }
        case 'H': {
            if (!cur.Number(a)) return false;
            const f32 x = rel ? curX + a : a;
            PathSeg s;
            s.kind = PathSeg::Kind::Line;
            s.x = x;
            s.y = curY;
            out.push_back(s);
            curX = x;
            break;
        }
        case 'V': {
            if (!cur.Number(a)) return false;
            const f32 y = rel ? curY + a : a;
            PathSeg s;
            s.kind = PathSeg::Kind::Line;
            s.x = curX;
            s.y = y;
            out.push_back(s);
            curY = y;
            break;
        }
        case 'C': {
            if (!cur.Number(a) || !cur.Number(b) || !cur.Number(cc) || !cur.Number(d) || !cur.Number(e) ||
                !cur.Number(f)) {
                return false;
            }
            PathSeg s;
            s.kind = PathSeg::Kind::Cubic;
            s.x1 = rel ? curX + a : a;
            s.y1 = rel ? curY + b : b;
            s.x2 = rel ? curX + cc : cc;
            s.y2 = rel ? curY + d : d;
            s.x = rel ? curX + e : e;
            s.y = rel ? curY + f : f;
            out.push_back(s);
            curX = s.x;
            curY = s.y;
            break;
        }
        case 'Q': {
            if (!cur.Number(a) || !cur.Number(b) || !cur.Number(cc) || !cur.Number(d)) return false;
            PathSeg s;
            s.kind = PathSeg::Kind::Quad;
            s.x1 = rel ? curX + a : a;
            s.y1 = rel ? curY + b : b;
            s.x = rel ? curX + cc : cc;
            s.y = rel ? curY + d : d;
            out.push_back(s);
            curX = s.x;
            curY = s.y;
            break;
        }
        case 'A': {
            // A rx ry rot large-arc-flag sweep-flag x y
            f32 rx = 0, ry = 0, rot = 0, px = 0, py = 0;
            bool large = false, sweep = false;
            if (!cur.Number(rx) || !cur.Number(ry) || !cur.Number(rot)) return false;
            if (!cur.Flag(large) || !cur.Flag(sweep)) return false;
            if (!cur.Number(px) || !cur.Number(py)) return false;

            PathSeg s;
            s.kind = PathSeg::Kind::Arc;
            s.rx = rx;
            s.ry = ry;
            s.rotDeg = rot;
            s.largeArc = large;
            s.sweep = sweep;
            s.x = rel ? curX + px : px;
            s.y = rel ? curY + py : py;
            out.push_back(s);
            curX = s.x;
            curY = s.y;
            break;
        }
        case 'Z': {
            PathSeg s;
            s.kind = PathSeg::Kind::Close;
            s.x = startX;
            s.y = startY;
            out.push_back(s);
            curX = startX;
            curY = startY;
            break;
        }
        default:
            return false; // 不认识的命令（S/T 等）不猜
        }

        prevCmd = cmd;
    }

    return !out.empty();
}

bool SvgPathBounds(const std::vector<PathSeg>& segs, f32& x0, f32& y0, f32& x1, f32& y1) {
    if (segs.empty()) return false;

    x0 = y0 = 1.0e9f;
    x1 = y1 = -1.0e9f;
    auto grow = [&](f32 x, f32 y) {
        x0 = std::min(x0, x);
        y0 = std::min(y0, y);
        x1 = std::max(x1, x);
        y1 = std::max(y1, y);
    };

    for (const auto& s : segs) {
        switch (s.kind) {
        case PathSeg::Kind::Move:
        case PathSeg::Kind::Line:
            grow(s.x, s.y);
            break;
        case PathSeg::Kind::Cubic:
            // 控制点包络近似（比真实曲线略大，图标场景无感）
            grow(s.x1, s.y1);
            grow(s.x2, s.y2);
            grow(s.x, s.y);
            break;
        case PathSeg::Kind::Quad:
            grow(s.x1, s.y1);
            grow(s.x, s.y);
            break;
        case PathSeg::Kind::Arc:
            // 圆弧真实包围盒要解方程，这里用半径外扩的粗估
            grow(s.x - s.rx, s.y - s.ry);
            grow(s.x + s.rx, s.y + s.ry);
            break;
        case PathSeg::Kind::Close:
            break;
        }
    }

    return x1 >= x0 && y1 >= y0;
}

} // namespace wp
