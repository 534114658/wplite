// 图像解码：WIC（系统自带，零第三方）+ 剪贴板 DIB 解析 + base64/data URL。
// 输出格式与 Painter::DrawBgra / ImageView::SetPixels 一致：BGRA32（straight alpha）。
#pragma once
#include "core/base.h"
#include <cstddef>
#include <string>
#include <vector>
namespace wp {
struct ImageData {
    std::vector<u8> bgra;
    u32 width = 0;
    u32 height = 0;
    bool Empty() const { return bgra.empty() || width == 0 || height == 0; }
};
// 从文件解码（PNG / JPEG / BMP / GIF / TIFF，WIC 装了什么就能解什么）。
// maxDim > 0：按最长边等比缩小解码（缩略图场景省内存）。
bool DecodeImageFile(const std::string& path, ImageData& out, u32 maxDim = 0);
// 从内存字节解码（剪贴板以外的容器；base64 先解码成字节再进这里）。
bool DecodeImageMemory(const u8* data, size_t size, ImageData& out, u32 maxDim = 0);
// base64 → 字节。忽略空白/换行；支持 URL-safe 字母表；自动剥掉 "data:...;base64," 前缀。
std::vector<u8> Base64Decode(const std::string& text);
// data URL 或裸 base64 → 图像（模型输出的 base64 图片走这条）
bool DecodeImageBase64(const std::string& dataUrlOrBase64, ImageData& out, u32 maxDim = 0);
// 剪贴板图片（CF_DIBV5 / CF_DIB）。32bpp 但 alpha 全 0 的（微信截图等）强制不透明。
bool ClipboardGetImage(ImageData& out);
} // namespace wp
