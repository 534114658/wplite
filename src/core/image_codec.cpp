#include "core/image_codec.h"

#include <windows.h>
#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <cstring>

namespace wp {

namespace {

// 极简 COM 持有器（框架零第三方依赖，不引 wrl）
template <class T>
struct ComHolder {
    T* p = nullptr;
    ~ComHolder() {
        if (p) p->Release();
    }
    T** Put() { return &p; }
    T* Get() const { return p; }
};

IWICImagingFactory* WicFactory() {
    static IWICImagingFactory* s_factory = nullptr;
    if (s_factory) return s_factory;
    // WIC 基于 COM：已初始化过（换模式返回 RPC_E_CHANGED_MODE）时都无妨
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IWICImagingFactory* raw = nullptr;
    const HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(&raw));
    if (FAILED(hr) || !raw) {
        LogInfo("[img] WIC 工厂创建失败 0x%08lX", static_cast<unsigned long>(hr));
        return nullptr;
    }
    s_factory = raw;
    return s_factory;
}

// 帧/源 → BGRA32。可选缩放（maxDim：按最长边等比）。
bool DecodeFromSource(IWICImagingFactory* fac, IWICBitmapSource* src, ImageData& out, u32 maxDim) {
    if (!fac || !src) return false;
    UINT w = 0, h = 0;
    if (FAILED(src->GetSize(&w, &h)) || w == 0 || h == 0) return false;

    ComHolder<IWICBitmapScaler> scaler;
    IWICBitmapSource* cur = src;
    if (maxDim > 0 && (w > maxDim || h > maxDim)) {
        const f32 scale = static_cast<f32>(maxDim) / static_cast<f32>(std::max(w, h));
        const UINT nw = std::max<UINT>(1, static_cast<UINT>(w * scale + 0.5f));
        const UINT nh = std::max<UINT>(1, static_cast<UINT>(h * scale + 0.5f));
        if (SUCCEEDED(fac->CreateBitmapScaler(scaler.Put())) &&
            SUCCEEDED(scaler.Get()->Initialize(src, nw, nh, WICBitmapInterpolationModeFant))) {
            cur = scaler.Get();
            w = nw;
            h = nh;
        }
    }

    ComHolder<IWICFormatConverter> conv;
    if (FAILED(fac->CreateFormatConverter(conv.Put()))) return false;
    if (FAILED(conv.Get()->Initialize(cur, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                      WICBitmapPaletteTypeCustom))) {
        return false;
    }

    ImageData tmp;
    tmp.width = w;
    tmp.height = h;
    tmp.bgra.resize(static_cast<size_t>(w) * h * 4);
    const UINT stride = w * 4;
    if (FAILED(conv.Get()->CopyPixels(nullptr, stride, static_cast<UINT>(tmp.bgra.size()), tmp.bgra.data()))) {
        return false;
    }
    out = std::move(tmp);
    return true;
}

} // namespace

bool DecodeImageFile(const std::string& path, ImageData& out, u32 maxDim) {
    IWICImagingFactory* fac = WicFactory();
    if (!fac) return false;
    const std::wstring wpath = ToWide(path);
    if (wpath.empty()) return false;
    ComHolder<IWICBitmapDecoder> dec;
    if (FAILED(fac->CreateDecoderFromFilename(wpath.c_str(), nullptr, GENERIC_READ,
                                              WICDecodeMetadataCacheOnDemand, dec.Put()))) {
        LogInfo("[img] 解码失败（文件）: %s", path.c_str());
        return false;
    }
    ComHolder<IWICBitmapFrameDecode> frame;
    if (FAILED(dec.Get()->GetFrame(0, frame.Put()))) return false;
    return DecodeFromSource(fac, frame.Get(), out, maxDim);
}

bool DecodeImageMemory(const u8* data, size_t size, ImageData& out, u32 maxDim) {
    IWICImagingFactory* fac = WicFactory();
    if (!fac || !data || size == 0) return false;
    HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!hmem) return false;
    void* p = GlobalLock(hmem);
    if (!p) {
        GlobalFree(hmem);
        return false;
    }
    std::memcpy(p, data, size);
    GlobalUnlock(hmem);
    ComHolder<IStream> stream;
    // fDeleteOnRelease=TRUE：流释放时自动 GlobalFree(hmem)
    if (FAILED(CreateStreamOnHGlobal(hmem, TRUE, stream.Put()))) {
        GlobalFree(hmem);
        return false;
    }
    ComHolder<IWICBitmapDecoder> dec;
    if (FAILED(fac->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, dec.Put()))) {
        return false;
    }
    ComHolder<IWICBitmapFrameDecode> frame;
    if (FAILED(dec.Get()->GetFrame(0, frame.Put()))) return false;
    return DecodeFromSource(fac, frame.Get(), out, maxDim);
}

std::vector<u8> Base64Decode(const std::string& text) {
    std::string s = text;
    // data URL 前缀：data:image/png;base64,xxxx
    if (s.rfind("data:", 0) == 0) {
        const size_t comma = s.find(',');
        if (comma != std::string::npos) s = s.substr(comma + 1);
    }
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+' || c == '-') return 62;
        if (c == '/' || c == '_') return 63;
        return -1;
    };
    std::vector<u8> out;
    out.reserve(s.size() * 3 / 4 + 4);
    int buf = 0;
    int bits = 0;
    for (char c : s) {
        if (c == '=') break;
        const int v = val(c);
        if (v < 0) continue; // 空白 / 换行
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<u8>((buf >> bits) & 0xFF));
        }
    }
    return out;
}

bool DecodeImageBase64(const std::string& dataUrlOrBase64, ImageData& out, u32 maxDim) {
    const std::vector<u8> bytes = Base64Decode(dataUrlOrBase64);
    if (bytes.empty()) return false;
    return DecodeImageMemory(bytes.data(), bytes.size(), out, maxDim);
}

bool ClipboardGetImage(ImageData& out) {
    if (!::OpenClipboard(nullptr)) return false;
    // CF_DIBV5 = 17（winuser.h 里在旧 SDK 可能不定义，直接写数）
    constexpr UINT kCfDibV5 = 17;
    UINT fmt = 0;
    if (::IsClipboardFormatAvailable(kCfDibV5)) fmt = kCfDibV5;
    else if (::IsClipboardFormatAvailable(CF_DIB)) fmt = CF_DIB;
    if (fmt == 0) {
        ::CloseClipboard();
        return false;
    }
    HANDLE h = ::GetClipboardData(fmt);
    if (!h) {
        ::CloseClipboard();
        return false;
    }
    const auto* bih = static_cast<const BITMAPINFOHEADER*>(::GlobalLock(h));
    if (!bih) {
        ::CloseClipboard();
        return false;
    }

    bool ok = false;
    const u32 w = static_cast<u32>(std::abs(static_cast<int>(bih->biWidth)));
    const int rawH = static_cast<int>(bih->biHeight);
    const u32 hgt = static_cast<u32>(std::abs(rawH));
    const bool topDown = rawH < 0;
    const u32 bpp = static_cast<u32>(bih->biBitCount);
    if (w > 0 && hgt > 0 && (bpp == 32 || bpp == 24)) {
        // 头 + 调色板（24/32bpp 只有 biClrUsed>0 时才有调色板）
        size_t hdrBytes = bih->biSize;
        if (bih->biClrUsed > 0) hdrBytes += static_cast<size_t>(bih->biClrUsed) * 4;
        const u8* bits = reinterpret_cast<const u8*>(bih) + hdrBytes;
        const size_t srcStride = ((static_cast<size_t>(w) * bpp + 31) / 32) * 4;

        ImageData tmp;
        tmp.width = w;
        tmp.height = hgt;
        tmp.bgra.resize(static_cast<size_t>(w) * hgt * 4);

        // 32bpp 且 alpha 全 0（微信截图/办公软件复制图）→ 视为不透明，否则整张黑
        bool anyAlpha = false;
        if (bpp == 32) {
            for (u32 y = 0; y < hgt && !anyAlpha; ++y) {
                const u8* row = bits + static_cast<size_t>(y) * srcStride;
                for (u32 x = 0; x < w; ++x) {
                    if (row[x * 4 + 3] != 0) {
                        anyAlpha = true;
                        break;
                    }
                }
            }
        }
        for (u32 y = 0; y < hgt; ++y) {
            const u8* row = bits + static_cast<size_t>(y) * srcStride;
            const u32 dy = topDown ? y : (hgt - 1 - y); // 自底向上存储 → 翻转
            u8* dst = tmp.bgra.data() + static_cast<size_t>(dy) * w * 4;
            if (bpp == 32) {
                std::memcpy(dst, row, static_cast<size_t>(w) * 4);
                if (!anyAlpha) {
                    for (u32 x = 0; x < w; ++x) dst[x * 4 + 3] = 255;
                }
            } else {
                for (u32 x = 0; x < w; ++x) {
                    dst[x * 4 + 0] = row[x * 3 + 0];
                    dst[x * 4 + 1] = row[x * 3 + 1];
                    dst[x * 4 + 2] = row[x * 3 + 2];
                    dst[x * 4 + 3] = 255;
                }
            }
        }
        out = std::move(tmp);
        ok = true;
    }
    ::GlobalUnlock(h);
    ::CloseClipboard();
    return ok;
}

} // namespace wp
