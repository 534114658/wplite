#include "core/geom3d.h"

#include <array>

namespace wp {

// 4x4 求逆：高斯-约当消元（[A | I] → [I | A^-1]）。
// 求逆前先复制；主元接近 0 视为奇异，返回单位阵（调用方传入的都是刚体变换，
// 实际不会走到这个分支；保底是为了不让 NaN 悄悄扩散）。
Mat4 Mat4::Inverted() const {
    std::array<std::array<f64, 8>, 4> a{};
    for (i32 r = 0; r < 4; ++r) {
        for (i32 c = 0; c < 4; ++c) {
            a[r][c] = static_cast<f64>(m[r * 4 + c]);
            a[r][c + 4] = (r == c) ? 1.0 : 0.0;
        }
    }
    for (i32 col = 0; col < 4; ++col) {
        // 选主元
        i32 pivot = col;
        for (i32 r = col + 1; r < 4; ++r) {
            if (std::abs(a[r][col]) > std::abs(a[pivot][col])) pivot = r;
        }
        if (std::abs(a[pivot][col]) < 1.0e-12) return Mat4{}; // 奇异 → 单位阵
        if (pivot != col) std::swap(a[pivot], a[col]);
        const f64 d = a[col][col];
        for (i32 c = 0; c < 8; ++c) a[col][c] /= d;
        for (i32 r = 0; r < 4; ++r) {
            if (r == col) continue;
            const f64 f = a[r][col];
            if (f == 0.0) continue;
            for (i32 c = 0; c < 8; ++c) a[r][c] -= f * a[col][c];
        }
    }
    Mat4 inv;
    for (i32 r = 0; r < 4; ++r) {
        for (i32 c = 0; c < 4; ++c) inv.m[r * 4 + c] = static_cast<f32>(a[r][c + 4]);
    }
    return inv;
}

} // namespace wp
