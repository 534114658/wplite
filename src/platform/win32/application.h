// 应用级对象，语义对齐 C# WPF 的 System.Windows.Application。
//
//   WPF Application.Run()        →  Run()
//   WPF Application.Shutdown()   →  Shutdown()
//   WPF ShutdownMode             →  ShutdownMode（默认 OnLastWindowClose）
//   WPF Application.MainWindow   →  MainWindow
//
// 主题（配色）也在这一层管理：主题是**进程级**的，切换后所有窗口一起变。
// 库不绑定任何快捷键、也不替你决定"下一个主题是谁"——想用 F2 循环是宿主自己的事：
//   Application::Current()->SetTheme("macos-dark");   // 指定主题（唯一入口）
#pragma once
#include <functional>
#include <string>
#include <vector>
#include <deque>
#include <mutex>

namespace wp {

class Window;

class Application {
public:
    enum class ShutdownMode {
        OnLastWindowClose,  // 最后一个窗口关闭才退出（WPF 默认）
        OnMainWindowClose,  // 主窗口关闭即退出
        OnExplicit,         // 只能显式 Shutdown()
    };

    Application();
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // 进程内当前实例（WPF 的 Application.Current）
    static Application* Current();

    // 跑消息循环，直到退出条件满足。返回退出码。
    // 调用前请把要显示的窗口 Show() 出来（或设好 MainWindow）。
    int Run();

    // 请求退出（PostQuitMessage）
    void Shutdown(int exitCode = 0);

    Window* MainWindow = nullptr;
    ShutdownMode Mode = ShutdownMode::OnLastWindowClose;

    // ---------------- 跨线程派发 ----------------
    // WPF Dispatcher.BeginInvoke 的最小等价物：把任务排进 UI 线程队列并唤醒消息循环。
    // 任意线程可调；任务在 UI 线程按排队顺序执行，未执行完不返回消息循环。
    // 典型场景：相机/网络采集线程拿到结果后刷界面。**工作线程更新 UI（写 WP_PROP /
    // InvalidateVisual / 改集合）必须先过这里**——元素树不是线程安全的。
    // Shutdown 时未执行的任务被丢弃（WPF 同语义）。
    static void BeginInvoke(std::function<void()> task);

    // ---------------- 主题 ----------------
    // 切换整个进程的主题：所有已创建的窗口立即重新解析令牌并重绘。
    // 名字不存在返回 false 且不改动当前主题。
    bool SetTheme(const std::string& name);

    // 当前主题名（进程级）
    std::string ThemeName() const;

    // 内部：窗口计数增减（Window 在 WM_NCDESTROY 里调）
    static void OnWindowDestroyed();

private:
    friend class Window;
    // 窗口登记：Window 构造时加、析构时移除。SetTheme 靠它遍历刷新。
    static void RegisterWindow_(Window* w);
    static void UnregisterWindow_(Window* w);
    static std::vector<Window*> windows_;

    static Application* current_;
    int exitCode_ = 0;
};

} // namespace wp
