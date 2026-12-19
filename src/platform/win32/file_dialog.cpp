#include "platform/win32/file_dialog.h"

#include "core/base.h"
#include "platform/win32/window.h"

#include <string>
#include <vector>

#include <windows.h>
#include <shobjidl.h>
#include <wrl/client.h>

namespace wp {

namespace {

// COM 初始化。宿主（D2D/WIC）通常已经 CoInitializeEx 过，但模式可能是 MTA；
// IFileDialog 要求 STA，MTA 下会 CoCreateInstance 失败。
// 这里按需补一个 STA，并且容错 RPC_E_CHANGED_MODE（已在别的模式初始化过）。
class ComScope {
public:
    ComScope() {
        hr_ = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (hr_ == RPC_E_CHANGED_MODE) {
            // 已经是 MTA：不能改，但 IFileDialog 可能在 MTA 下仍能工作（实测多数情况可以），
            // 继续尝试；真失败就返回空串，调用方会当作"用户取消"。
            ok_ = true;
        } else {
            ok_ = SUCCEEDED(hr_);
            owned_ = ok_;
        }
    }
    ~ComScope() {
        if (owned_) ::CoUninitialize();
    }
    bool ok() const { return ok_; }

private:
    HRESULT hr_ = S_OK;
    bool ok_ = false;
    bool owned_ = false;
};

std::wstring WidenFile(const std::string& s) {
    if (s.empty()) return {};
    const int n = ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// "名称|*.jpg;*.png|名称2|*.*" → COMDLG_FILTERSPEC 数组（含存储，必须比 spec 活得久）
struct FilterSpec {
    std::vector<std::wstring> store;   // 先存起来保证生命周期
    std::vector<COMDLG_FILTERSPEC> spec;

    explicit FilterSpec(const std::string& filter) {
        if (filter.empty()) return;
        std::vector<std::string> parts;
        std::string cur;
        for (char c : filter) {
            if (c == '|') {
                parts.push_back(cur);
                cur.clear();
            } else {
                cur.push_back(c);
            }
        }
        if (!cur.empty()) parts.push_back(cur);

        // 成对消费：名称, 通配符。落单的最后一段忽略。
        for (size_t i = 0; i + 1 < parts.size(); i += 2) {
            store.push_back(WidenFile(parts[i]));
            store.push_back(WidenFile(parts[i + 1]));
        }
        // store 会扩容，指针必须在扩容全部结束后再取
        spec.reserve(store.size() / 2);
        for (size_t i = 0; i + 1 < store.size(); i += 2) {
            spec.push_back(COMDLG_FILTERSPEC{ store[i].c_str(), store[i + 1].c_str() });
        }
    }
};

// 从 IFileDialog 取结果路径（UTF-8）；取消返回空串
std::string PathFromDialog(IFileDialog* dlg) {
    if (!dlg) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (FAILED(dlg->GetResult(item.GetAddressOf())) || !item) return {};

    PWSTR raw = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) || !raw) return {};
    std::wstring w(raw);
    ::CoTaskMemFree(raw);
    return ToUtf8(w);
}

} // namespace

std::string FileDialog::OpenFile(Window* owner, const std::string& title, const std::string& filter) {
    ComScope com;
    if (!com.ok()) {
        LogInfo("[wp] FileDialog::OpenFile 失败：COM 初始化失败");
        return {};
    }

    Microsoft::WRL::ComPtr<IFileOpenDialog> dlg;
    if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) || !dlg) {
        LogInfo("[wp] FileDialog: CoCreateInstance(CLSID_FileOpenDialog) 失败");
        return {};
    }

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM);
    }
    if (!title.empty()) dlg->SetTitle(WidenFile(title).c_str());

    FilterSpec fs(filter);
    if (!fs.spec.empty()) dlg->SetFileTypes(static_cast<UINT>(fs.spec.size()), fs.spec.data());

    HWND ownerHwnd = (owner && owner->Handle()) ? static_cast<HWND>(owner->Handle()) : nullptr;
    if (FAILED(dlg->Show(ownerHwnd))) return {}; // 取消也走这里（HRESULT_FROM_WIN32(ERROR_CANCELLED)）

    return PathFromDialog(dlg.Get());
}

std::string FileDialog::PickFolder(Window* owner, const std::string& title, const std::string& initialDir) {
    ComScope com;
    if (!com.ok()) {
        LogInfo("[wp] FileDialog::PickFolder 失败：COM 初始化失败");
        return {};
    }

    Microsoft::WRL::ComPtr<IFileOpenDialog> dlg;
    if (FAILED(::CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) || !dlg) {
        return {};
    }

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        // FOS_PICKFOLDERS：唯一正规的"选目录"。加 PATHMUSTEXIST 防止用户手打出不存在的路径。
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM);
    }
    if (!title.empty()) dlg->SetTitle(WidenFile(title).c_str());

    // 起始目录（可选）
    if (!initialDir.empty()) {
        Microsoft::WRL::ComPtr<IShellItem> startItem;
        if (SUCCEEDED(::SHCreateItemFromParsingName(WidenFile(initialDir).c_str(), nullptr, IID_PPV_ARGS(&startItem))) &&
            startItem) {
            dlg->SetFolder(startItem.Get());
        }
    }

    HWND ownerHwnd = (owner && owner->Handle()) ? static_cast<HWND>(owner->Handle()) : nullptr;
    if (FAILED(dlg->Show(ownerHwnd))) return {};

    return PathFromDialog(dlg.Get());
}

std::string FileDialog::SaveFile(Window* owner, const std::string& title, const std::string& filter,
                                 const std::string& defaultName) {
    ComScope com;
    if (!com.ok()) {
        LogInfo("[wp] FileDialog::SaveFile 失败：COM 初始化失败");
        return {};
    }

    Microsoft::WRL::ComPtr<IFileSaveDialog> dlg;
    if (FAILED(::CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) || !dlg) {
        return {};
    }

    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        // 保存不要求文件已存在，但要求路径合法、且有覆盖提示（系统默认行为）
        dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT);
    }
    if (!title.empty()) dlg->SetTitle(WidenFile(title).c_str());

    FilterSpec fs(filter);
    if (!fs.spec.empty()) {
        dlg->SetFileTypes(static_cast<UINT>(fs.spec.size()), fs.spec.data());
        dlg->SetFileTypeIndex(1); // 默认选第一个过滤器
    }
    if (!defaultName.empty()) dlg->SetFileName(WidenFile(defaultName).c_str());

    HWND ownerHwnd = (owner && owner->Handle()) ? static_cast<HWND>(owner->Handle()) : nullptr;
    if (FAILED(dlg->Show(ownerHwnd))) return {};

    return PathFromDialog(dlg.Get());
}

} // namespace wp
