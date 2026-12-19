#include "platform/win32/application.h"

#include "core/base.h"
#include "platform/win32/window.h"
#include "theme/theme.h"

#include <windows.h>

#include <algorithm>

namespace wp {

namespace {
// 断链保护：窗口对象在 SetTheme 遍历期间被销毁（回调里关窗），
// 后面的指针就可能悬垂。这里只做"跳过已注销窗口"，真正的解绑在 UnregisterWindow_。
bool Alive(Window* w) { return w != nullptr; }

// ---- Invoke 派发（放 cpp 匿名空间：不把 windows.h 类型泄漏进 application.h） ----
constexpr UINT kWMAppInvoke = WM_APP + 0x1F17;  // 框架内 WM_APP 段无其他占用
constexpr wchar_t kDispatchClassName[] = L"wpAppDispatchWnd";
HWND g_dispatchHwnd = nullptr;
std::mutex g_invokeMutex;
std::deque<std::function<void()>> g_invokeQueue;

LRESULT CALLBACK DispatchWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case kWMAppInvoke:
        // swap 出来再执行：任务里再 BeginInvoke 不会死锁（锁已释放），
        // 新任务会带一次新的 PostMessage → 消息循环再进来，不会漏。
        {
            std::deque<std::function<void()>> batch;
            {
                std::lock_guard<std::mutex> lock(g_invokeMutex);
                batch.swap(g_invokeQueue);
            }
            while (!batch.empty()) {
                auto task = std::move(batch.front());
                batch.pop_front();
                if (task) task();
            }
        }
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

// message-only 窗口（HWND_MESSAGE 父）：不进任务栏/枚举，只收自定义消息。
// 必须在 UI 线程创建（CreateWindow 线程亲和），唯一调用点是 Application 构造。
void EnsureDispatchWindow() {
    if (g_dispatchHwnd) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DispatchWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kDispatchClassName;
    RegisterClassExW(&wc);  // 已注册时失败 + ERROR_CLASS_ALREADY_EXISTS，无害
    g_dispatchHwnd = CreateWindowExW(0, kDispatchClassName, L"", 0, 0, 0, 0, 0,
                                     HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
}
} // namespace

Application* Application::current_ = nullptr;
std::vector<Window*> Application::windows_;

void Application::BeginInvoke(std::function<void()> task) {
    if (!task) return;
    {
        std::lock_guard<std::mutex> lock(g_invokeMutex);
        g_invokeQueue.push_back(std::move(task));
    }
    // g_dispatchHwnd 在 UI 线程的 Application 构造里创建后只增不减；
    // 极端情况（Application 未构造完就 BeginInvoke）任务留在队列，
    // 由构造完成后的下一条派发消息一起带走。
    if (g_dispatchHwnd) PostMessageW(g_dispatchHwnd, kWMAppInvoke, 0, 0);
}

Application::Application() {
    current_ = this;

    // Invoke 派发窗口：必须在这里（UI 线程）创建，线程亲和性见 EnsureDispatchWindow 注释
    EnsureDispatchWindow();

    // 启动打一行版本：调用方排查"用的哪版库"时直接看日志
    static bool versionLogged = false;
    if (!versionLogged) {
        versionLogged = true;
        LogInfo("[wp] %s", VersionString());
    }
}

Application::~Application() {
    windows_.clear();
    if (current_ == this) current_ = nullptr;
}

Application* Application::Current() { return current_; }

void Application::RegisterWindow_(Window* w) {
    if (!w) return;
    if (std::find(windows_.begin(), windows_.end(), w) == windows_.end()) windows_.push_back(w);
}

void Application::UnregisterWindow_(Window* w) {
    windows_.erase(std::remove(windows_.begin(), windows_.end(), w), windows_.end());
}

bool Application::SetTheme(const std::string& name) {
    // 先在令牌表上落地；名字不存在就整个不动（避免刷一半）
    if (!theme::Apply(name)) {
        if (auto* main = Current() ? Current()->MainWindow : nullptr) {
            (void)main; // 错误信息由 Window::LastError 记录，这里只返回 false
        }
        return false;
    }

    // 所有窗口立即跟上：RefreshTheme 重新取令牌 → 重排（字号/padding 可能随令牌变）→ 重绘
    for (Window* w : windows_) {
        if (Alive(w)) w->RefreshTheme();
    }
    LogInfo("[wp] 主题切换 → %s（%d 个窗口已刷新）", name.c_str(), static_cast<int>(windows_.size()));
    return true;
}

std::string Application::ThemeName() const { return theme::Current().name; }

int Application::Run() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

void Application::Shutdown(int exitCode) {
    exitCode_ = exitCode;
    PostQuitMessage(exitCode);
}

void Application::OnWindowDestroyed() {
    // 由 Window 在 WM_NCDESTROY 里调用，此时进程内已无存活窗口
    auto* app = Current();
    if (!app) {
        // 没有 Application 对象（老的 RunApp 路径）：直接退出
        PostQuitMessage(0);
        return;
    }
    switch (app->Mode) {
    case ShutdownMode::OnLastWindowClose:
        PostQuitMessage(app->exitCode_);
        break;
    case ShutdownMode::OnMainWindowClose:
        // 主窗口关掉就退出；这里只知道"全部窗口都没了"，同样该退
        PostQuitMessage(app->exitCode_);
        break;
    case ShutdownMode::OnExplicit:
        // 不自动退出，等 Shutdown()
        break;
    }
}

} // namespace wp
