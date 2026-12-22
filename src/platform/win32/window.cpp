#include "platform/win32/window.h"

#include "core/base.h"
#include "markup/xml_loader.h"
#include "paint/painter.h"
#include "platform/win32/application.h"
#include "theme/theme.h"
#include "ui/controls/tooltip.h"
#include "ui/element.h"
#include "ui/register_builtin.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include "platform/win32/system_libs.h"   // 库对系统库的 #pragma comment 声明（必须在 windows.h 之前/之后均可）
#include <windows.h>
#include <dwmapi.h>     // 标题栏跟随主题（DWMWA_USE_IMMERSIVE_DARK_MODE）
#include <imm.h>       // IME 组字（中文/日文输入法）
#include <shellapi.h>   // HDROP / DragQueryFileW / DragAcceptFiles（拖放）
#include <windowsx.h>

namespace wp {

namespace {

// 把 IME 候选窗挪到焦点控件的插入点下方。
// 不做这一步，微软拼音的候选窗会停在窗口左上角 —— 用户根本不知道自己在打哪个字。
// 用 CFS_POINT（而不是 CFS_EXCLUDE）：Exclude 需要完整行矩形，我们对多行控件没有这个概念。
void UpdateImeWindow(HWND hwnd, Element* focused) {
    if (!focused) return;
    Rect caret;
    if (!focused->GetImeCaretRect(caret)) return;

    HIMC imc = ::ImmGetContext(hwnd);
    if (!imc) return;

    // 组字窗和候选窗是两个窗口、两套坐标系，混用会整体偏移：
    //   ImmSetCompositionWindow + CFS_POINT        → **客户区坐标**
    //   ImmSetCandidateWindow   + CFS_CANDIDATEPOS → **屏幕坐标**
    // 实测混用后候选窗比光标低 ~60px、右 ~80px（正好是标题栏 + 边框的量级）。
    const POINT clientPt{ static_cast<LONG>(caret.x), static_cast<LONG>(caret.y + caret.h) };
    POINT screenPt = clientPt;
    ::ClientToScreen(hwnd, &screenPt);

    COMPOSITIONFORM cf{};
    cf.dwStyle = CFS_POINT;
    cf.ptCurrentPos = clientPt;
    ::ImmSetCompositionWindow(imc, &cf);

    CANDIDATEFORM cand{};
    cand.dwIndex = 0;
    cand.dwStyle = CFS_CANDIDATEPOS;
    cand.ptCurrentPos = screenPt;
    ::ImmSetCandidateWindow(imc, &cand);

    // 字体：让组字串跟控件字号一致，否则候选框里的字号和输入框里差一截
    LOGFONTW lf{};
    lf.lfHeight = -14;
    lf.lfWeight = FW_NORMAL;
    ::ImmSetCompositionFontW(imc, &lf);

    ::ImmReleaseContext(hwnd, imc);
}

// 让标题栏跟随当前主题（深色主题 → 深色标题栏）。
//
// DWMWA_USE_IMMERSIVE_DARK_MODE 的属性号在不同系统上不一样：
//   Win10 1809~1909 = 19，Win10 20H1+ / Win11 = 20
// 两套 SDK 头文件里都没有对应的枚举名（微软一直没正式公开），所以直接写数字。
// 新系统只认 20、老系统只认 19，先试 20，失败再退回 19；都不支持就静默放弃
// （Win7/8 没有这个能力，标题栏保持系统默认，不影响其余功能）。
void ApplyDwmTitleBar(HWND hwnd) {
    if (!hwnd) return;
    const BOOL dark = theme::Current().dark ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)))) {
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    }
}

} // namespace

// ============================ Impl ============================
// 原 host.cpp 里的 AppContext，现在是每个窗口独立的一份。
struct Window::Impl {
    Window* self = nullptr; // 回指，WndProc 里要调 Closing/Closed 回调

    HWND hwnd = nullptr;
    RenderHost render;
    std::unique_ptr<Element> root;

    std::string layoutSource;
    std::string layoutPath;
    std::string title = "WpfLite";
    std::string lastError;

    f32 dpi = 96.0f;
    f32 preWidth = 620.0f;  // 创建窗口前从 XML 预读的尺寸
    f32 preHeight = 840.0f;

    Element* captured = nullptr;
    Element* rightCaptured = nullptr;
    Point rightCaptureStart{};       // 右键按下的 DIP 坐标（判定"点击 vs 拖动"用）
    bool rightCaptureMoved = false;  // 右键拖动超过阈值 = 拖动（画笔擦除等），抬起不补发 Click
    Element* hovered = nullptr;
    Element* focused = nullptr;
    u64 blinkPhase = 0;   // 上次画到的光标闪烁相位（定时器比对变化后重绘）

    Object* dataContext = nullptr;

    std::function<void(Element*)> layoutLoaded; // 布局每次重建后回调

    FILETIME lastWrite{};
    bool tracked = false;
    ULONGLONG pendingReloadAt = 0;

    bool loaded = false;
    bool shownOnce = false;
    bool closed = false;
    bool modalRunning = false; // ShowDialog 的嵌套循环正在跑
    bool modalDone = false;    // 本窗口已销毁，唤醒嵌套循环

    // ---- 无边框窗口（Show 时从 Window 属性拷入）----
    bool frameless = false;
    f32 resizeBorder = 5.0f;
    f32 cornerRadius = 0.0f;
};

namespace {

constexpr UINT_PTR kReloadTimer = 1;
// 动画 tick：16ms ≈ 60fps。只在有过渡在跑时才实际重绘（TickTree 返回 false 时什么都不做），
// 所以常驻这个定时器的成本是每帧一次空遍历。
constexpr UINT_PTR kAnimTimer = 2;
constexpr UINT kAnimIntervalMs = 16;
constexpr UINT kReloadIntervalMs = 80;
constexpr ULONGLONG kReloadDebounceMs = 180;
constexpr wchar_t kClassName[] = L"WpfLiteHost";

int g_liveWindows = 0;

std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

Size ClientSizeDip(const Window::Impl& app) {
    // 窗口还没创建时（LoadXml 阶段）用 XML 里预读的尺寸做首次布局，
    // 这样 Content() 在 Show() 之前就可访问 —— 与 WPF 的 InitializeComponent 语义一致
    if (!app.hwnd) return Size{ app.preWidth, app.preHeight };
    RECT rc{};
    GetClientRect(app.hwnd, &rc);
    const f32 s = 96.0f / app.dpi;
    return Size{ static_cast<f32>(rc.right) * s, static_cast<f32>(rc.bottom) * s };
}

Point ClientToDip(const Window::Impl& app, LPARAM lp) {
    const f32 s = 96.0f / app.dpi;
    return Point{ static_cast<f32>(static_cast<short>(LOWORD(lp))) * s,
                  static_cast<f32>(static_cast<short>(HIWORD(lp))) * s };
}

void Relayout(Window::Impl& app) {
    if (!app.root) return;
    const Size sz = ClientSizeDip(app);
    app.root->Measure(sz);
    app.root->Arrange(Rect{ 0.0f, 0.0f, sz.w, sz.h });
}

void DumpTree(const Element* e, int depth) {
    char indent[64];
    const int n = depth * 2 < 60 ? depth * 2 : 60;
    for (int i = 0; i < n; ++i) indent[i] = ' ';
    indent[n] = '\0';
    if (LogEnabled("dumptree")) {
        LogInfo("%s%-12s (%.0f,%.0f) %.0fx%.0f", indent, e->GetTypeInfo().name.c_str(), e->absBounds.x, e->absBounds.y,
                e->absBounds.w, e->absBounds.h);
    }
    for (const auto& c : e->Children()) DumpTree(c.get(), depth + 1);
}

void PaintWindow(Window::Impl& app) {
    PAINTSTRUCT ps{};
    BeginPaint(app.hwnd, &ps);

    if (app.root && app.root->IsMeasureDirty()) Relayout(app);

    if (app.render.BeginFrame()) {
        Painter* p = app.render.GetPainter();
        const Size sz = ClientSizeDip(app);
        p->FillRect(Rect{ 0.0f, 0.0f, sz.w, sz.h }, theme::Tok(ThemeToken::WindowBg));
        if (app.root) {
            app.root->Render(*p);
            app.root->RenderTopLayers(*p);
        }
        app.render.EndFrame();
        if (app.root) app.root->ClearDirtyRecursive();
    }

    EndPaint(app.hwnd, &ps);
}

std::string ThemeNamesCsv() {
    std::string s;
    for (const auto& t : theme::All()) {
        if (!s.empty()) s += ", ";
        s += t.name;
    }
    return s;
}

bool LoadLayout(Window::Impl& app, bool reload) {
    std::string error;
    std::unique_ptr<Element> root;

    if (app.layoutPath.empty()) {
        root = XmlLoader::LoadFromSource(app.layoutSource, error);
    } else {
        root = XmlLoader::LoadFile(app.layoutPath, error);
    }

    if (!root) {
        app.lastError = error;
        LogInfo("[wp] 布局加载失败：%s", error.c_str());
        if (app.hwnd) SetWindowTextW(app.hwnd, Widen(app.title + "  |  XML 错误: " + error).c_str());
        return false;
    }

    // 热重载：新树建好后，把旧树里"用户交互产生的状态"按 id 搬过来。
    //
    // 之前是整树重建，选中项、滚动位置、文本框光标全部清零 —— 用户改一个数字存盘，
    // 界面上正在编辑的输入框丢了光标、滚到底的列表跳回顶部，痛感极强。
    //
    // 只搬同 id 同类型的运行时状态；XML 属性一律以新文件为准（否则改了值看不到变化）。
    if (reload && app.root) {
        const int moved = Element::CopyTreeRuntimeState(app.root.get(), root.get());
        if (moved > 0) LogInfo("[wp] 热重载继承 %d 个元素的运行时状态（按 id 匹配）", moved);
    }

    app.root = std::move(root);
    app.captured = nullptr;
    app.hovered = nullptr;
    app.focused = nullptr;
    app.lastError.clear();

    const std::string t = app.root->GetProperty("title").ToText();
    if (!t.empty()) app.title = t;
    if (app.hwnd) SetWindowTextW(app.hwnd, Widen(app.title).c_str());

    // 视图模型在"树建完、首次排布前"挂上
    if (app.dataContext) app.root->SetDataContext(app.dataContext);
    // 每次重建都通知（热重载后调用方要重新 FindById 挂事件）
    if (app.self && app.layoutLoaded) app.layoutLoaded(app.root.get());

    Relayout(app);
    if (app.hwnd) InvalidateRect(app.hwnd, nullptr, FALSE);
    DumpTree(app.root.get(), 0);
    LogInfo("[wp] %s：%s", reload ? "热重载完成" : "布局已加载",
            app.layoutPath.empty() ? "<内嵌布局>" : app.layoutPath.c_str());
    app.loaded = true;
    return true;
}

void PollHotReload(Window::Impl& app) {
    if (app.layoutPath.empty()) return;

    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExA(app.layoutPath.c_str(), GetFileExInfoStandard, &fad)) return;

    if (!app.tracked) {
        app.lastWrite = fad.ftLastWriteTime;
        app.tracked = true;
        return;
    }

    if (CompareFileTime(&fad.ftLastWriteTime, &app.lastWrite) != 0) {
        app.lastWrite = fad.ftLastWriteTime;
        app.pendingReloadAt = GetTickCount64();
        return;
    }

    if (app.pendingReloadAt != 0 && GetTickCount64() - app.pendingReloadAt >= kReloadDebounceMs) {
        app.pendingReloadAt = 0;
        LoadLayout(app, true);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lp);

} // namespace

// ============================ 消息处理 ============================
namespace {

LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lp) {
    auto* app = reinterpret_cast<Window::Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_NCCREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        auto* impl = static_cast<Window::Impl*>(cs->lpCreateParams);
        if (impl) {
            impl->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(impl));
            ++g_liveWindows;
        }
        return DefWindowProcW(hwnd, msg, wparam, lp);
    }

    case WM_NCCALCSIZE:
        if (app && app->frameless) {
            // 无边框：客户区 = 整窗。
            // ★ wparam 的两种形态都要处理：只处理 TRUE 时，CreateWindow/ShowWindow 过程中的
            //   FALSE（lParam=RECT*，进=拟议窗口矩形、出=客户区屏幕坐标）会落到 DefWindowProc，
            //   它按 WS_CAPTION|WS_THICKFRAME 把帧扣回去 → 系统标题栏+边框又回来了
            //   （实测 client 964x621 vs window 980x660，顶着一条系统标题栏，双标题栏）。
            // 最大化时按显示器工作区收边，否则内容会盖住任务栏。
            if (wparam) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                if (IsZoomed(hwnd)) {
                    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi{};
                    mi.cbSize = sizeof(mi);
                    if (GetMonitorInfoW(mon, &mi)) params->rgrc[0] = mi.rcWork;
                }
                return 0;
            }
            if (IsZoomed(hwnd)) {
                auto* rc = reinterpret_cast<RECT*>(lp);
                HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(mon, &mi)) *rc = mi.rcWork;
            }
            return 0;   // 矩形保持"拟议窗口矩形"不改 = 客户区占满整窗
        }
        break;

    case WM_NCHITTEST:
        if (app && app->frameless) {
            if (IsZoomed(hwnd)) return HTCLIENT;
            const POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            RECT wr{};
            GetWindowRect(hwnd, &wr);
            const LONG b = static_cast<LONG>(app->resizeBorder * app->dpi / 96.0f + 0.5f);
            const bool left = pt.x < wr.left + b;
            const bool right = pt.x >= wr.right - b;
            const bool top = pt.y < wr.top + b;
            const bool bottom = pt.y >= wr.bottom - b;
            if (top && left) return HTTOPLEFT;
            if (top && right) return HTTOPRIGHT;
            if (bottom && left) return HTBOTTOMLEFT;
            if (bottom && right) return HTBOTTOMRIGHT;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
            if (top) return HTTOP;
            if (bottom) return HTBOTTOM;
            return HTCLIENT;
        }
        break;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        if (app) {
            PaintWindow(*app);
        } else {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
        }
        return 0;

    case WM_SIZE:
        if (app) {
            app->render.Resize(static_cast<u32>(LOWORD(lp)), static_cast<u32>(HIWORD(lp)));
            Relayout(*app);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;

    case WM_DPICHANGED:
        if (app) {
            app->dpi = static_cast<f32>(LOWORD(wparam));
            app->render.SetDpi(app->dpi);
            const RECT* sug = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd, nullptr, sug->left, sug->top, sug->right - sug->left, sug->bottom - sug->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;

    case WM_GETMINMAXINFO: {
        // 注意：本消息在 WM_NCCREATE 之前发送，此时 GWLP_USERDATA 还没设，
        // app == nullptr。这时必须用系统默认值，否则 MessageBox 这类按内容
        // 算出的小窗口会被默认下限（460×420）撑大。
        if (!app || !app->self) return DefWindowProcW(hwnd, msg, wparam, lp);

        auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
        const f32 minW = app->self->MinWidth;
        const f32 minH = app->self->MinHeight;
        const f32 dpi = app->dpi > 0.0f ? app->dpi : 96.0f;
        mmi->ptMinTrackSize.x = static_cast<LONG>(minW * dpi / 96.0f);
        mmi->ptMinTrackSize.y = static_cast<LONG>(minH * dpi / 96.0f);
        return 0;
    }

    case WM_TIMER:
        if (app && wparam == kAnimTimer) {
            // 推进所有颜色过渡；有活的就要求下一帧。
            // 不动画时这里就是一次空遍历，不触发任何重绘。
            if (app->root && Element::TickTree(app->root.get(), static_cast<f32>(kAnimIntervalMs))) {
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            // 悬停提示也必须靠定时器驱动：鼠标停住不动时不会有新的 WM_MOUSEMOVE，
            // 光靠消息的话"停够 600ms 就弹"永远等不到（实测：移上去不动，提示不出现）。
            if (app->root) {
                POINT pt{};
                if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) {
                    RECT rc{};
                    GetClientRect(hwnd, &rc);
                    if (pt.x >= 0 && pt.y >= 0 && pt.x < rc.right && pt.y < rc.bottom) {
                        const f32 s = 96.0f / app->dpi;
                        const Point p{ static_cast<f32>(pt.x) * s, static_cast<f32>(pt.y) * s };
                        if (Tooltip::UpdateHover(app->root.get(), p, GetTickCount64())) {
                            InvalidateRect(hwnd, nullptr, FALSE);
                        }
                    }
                }
            }
            // 光标闪烁：聚焦控件返回相位编号（TextBox 才会非 0），相位变了才重绘一次（~530ms）。
            {
                const u64 phase = app->focused ? app->focused->CaretBlinkPhase() : 0;
                if (phase != app->blinkPhase) {
                    app->blinkPhase = phase;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        if (app && wparam == kReloadTimer) {
            PollHotReload(*app);
            if (app->root && (app->root->IsVisualDirty() || app->root->IsMeasureDirty())) {
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && app && app->root) {
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            const f32 s = 96.0f / app->dpi;
            const Point p{ static_cast<f32>(pt.x) * s, static_cast<f32>(pt.y) * s };
            Element* hit = app->root->HitTest(p);
            SetCursor(LoadCursorW(nullptr, (hit && hit->WantsHandCursor(p)) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;

    case WM_MOUSEMOVE:
        if (app && app->root) {
            const Point p = ClientToDip(*app, lp);
            if (app->captured) {
                app->captured->OnMouseMove(p, true);
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (app->rightCaptured) {
                // 位移超 4 DIP 视为拖动：画笔右键擦除这类"按下即生效"的操作
                // 抬起时不能再补发 OnRightClick，否则擦完还弹右键菜单。
                const f32 dx = p.x - app->rightCaptureStart.x;
                const f32 dy = p.y - app->rightCaptureStart.y;
                if (dx * dx + dy * dy > 16.0f) app->rightCaptureMoved = true;
                app->rightCaptured->OnMouseMove(p, true);
                InvalidateRect(hwnd, nullptr, FALSE);
            } else {
                Element* top = nullptr;
                for (Element* o : app->root->topLayer) {
                    if (o && o->HitTestTopLayer(p)) {
                        top = o;
                        break;
                    }
                }
                if (top) {
                    if (app->hovered != top) {
                        if (app->hovered) app->hovered->OnMouseLeave();  // 旧目标清高亮
                        app->hovered = top;
                    }
                    top->OnMouseMove(p, false);
                } else {
                    Element* hit = app->root->HitTest(p);
                    if (app->hovered != hit) {
                        if (app->hovered) app->hovered->OnMouseLeave();  // 旧目标清高亮
                        app->hovered = hit;
                    }
                    if (hit) hit->OnMouseMove(p, false);
                    // 悬停反馈必须立刻重绘。不能依赖热重载定时器兜底 ——
                    // 那个定时器只在 SetTimer 成功后才有，而内嵌布局的窗口同样需要悬停反馈。
                    if (app->root->IsVisualDirty()) InvalidateRect(hwnd, nullptr, FALSE);

                    // 悬停提示：600ms 后弹，跟手移动。放在这里而不是 OnMouseMove 里，
                    // 是因为"悬停多久"是宿主的时间概念，元素自己不该知道 GetTickCount。
                    if (Tooltip::UpdateHover(app->root.get(), p, GetTickCount64())) {
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
            }

            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
        }
        return 0;

    case WM_MOUSELEAVE:
        if (app) {
            if (app->hovered) {
                app->hovered->OnMouseLeave();  // 鼠标彻底离开窗口：清掉悬停高亮
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            app->hovered = nullptr;
        }
        return 0;

    case WM_LBUTTONDOWN:
        if (app && app->root) {
            const Point p = ClientToDip(*app, lp);

            Element* top = nullptr;
            for (Element* o : app->root->topLayer) {
                if (o && o->HitTestTopLayer(p)) {
                    top = o;
                    break;
                }
            }
            if (top) {
                if (LogEnabled("hit")) LogInfo("[hit] 点击 (%.1f, %.1f) -> 浮层 %s", p.x, p.y, top->GetTypeInfo().name.c_str());
                top->OnMouseDown(p);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (!app->root->topLayer.empty()) {
                app->root->DismissTopLayers();
                InvalidateRect(hwnd, nullptr, FALSE);
            }

            Element* hit = app->root->HitTest(p);
            if (LogEnabled("hit")) LogInfo("[hit] 点击 (%.1f, %.1f) -> %s", p.x, p.y, hit ? hit->GetTypeInfo().name.c_str() : "(null)");

            // 无边框窗口：自绘标题栏拖动。命中的元素（或祖先）标了 dragWindow → 发起系统拖动。
            if (app->frameless && !IsZoomed(hwnd)) {
                for (Element* e = hit; e; e = e->parent) {
                    if (e->dragWindowOnPress) {
                        ReleaseCapture();
                        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                        return 0;
                    }
                }
            }

            Element* focusTarget = nullptr;
            for (Element* e = hit; e; e = e->parent) {
                if (e->focusable) {
                    focusTarget = e;
                    break;
                }
            }
            if (app->focused != focusTarget) {
                if (app->focused) app->focused->SetFocused(false);
                app->focused = focusTarget;
                if (focusTarget) focusTarget->SetFocused(true);
                InvalidateRect(hwnd, nullptr, FALSE);
            }

            if (hit && hit->OnMouseDown(p)) {
                app->captured = hit;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;

    case WM_LBUTTONUP:
        if (app) {
            const Point p = ClientToDip(*app, lp);
            // 抬起也打 hit 日志：排查"点了没反应"时，Down/Up 两条对照能一眼看出
            // 坐标错位（Down 命中 Button、Up 却在别的元素上）或捕获丢失。
            if (LogEnabled("hit")) {
                LogInfo("[hit] 抬起 (%.1f, %.1f) -> %s", p.x, p.y,
                        app->captured ? app->captured->GetTypeInfo().name.c_str() : "(无捕获——Down 未命中可捕获元素)");
            }
            if (app->captured) {
                app->captured->OnMouseUp(p);
                app->captured = nullptr;
                ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;

    case WM_RBUTTONDOWN:
        if (app && app->root) {
            const Point p = ClientToDip(*app, lp);
            Element* hit = app->root->HitTest(p);
            Element* focusTarget = nullptr;
            for (Element* e = hit; e; e = e->parent) {
                if (e->focusable) {
                    focusTarget = e;
                    break;
                }
            }
            if (app->focused != focusTarget) {
                if (app->focused) app->focused->SetFocused(false);
                app->focused = focusTarget;
                if (focusTarget) focusTarget->SetFocused(true);
            }

            if (hit && hit->OnRightMouseDown(p)) {
                app->rightCaptured = hit;
                app->rightCaptureStart = p;
                app->rightCaptureMoved = false;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;

    case WM_RBUTTONUP:
        if (app && app->root) {
            const Point p = ClientToDip(*app, lp);

            if (app->rightCaptured) {
                Element* target = app->rightCaptured;
                app->rightCaptured = nullptr;
                target->OnRightMouseUp(p);
                ReleaseCapture();
                // 松开仍在同一元素（或其后代）上、且期间没拖动 = 一次"右键点击" → 补发 OnRightClick。
                // 之前这里发完 MouseUp 就返回，任何在 OnRightMouseDown 里返回 true 的元素
                // （DataGrid 行、画笔擦除）的 OnRightClick 永远到不了——右键菜单打不开就是这个 bug。
                // 拖动的情况（画笔擦除）不补发，否则擦完还会弹菜单。
                if (!app->rightCaptureMoved) {
                    Element* up = app->root->HitTest(p);
                    for (Element* e = up; e; e = e->parent) {
                        if (e == target) {
                            target->OnRightClick(p);
                            break;
                        }
                    }
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            Element* target = nullptr;
            for (Element* o : app->root->topLayer) {
                if (o && o->HitTestTopLayer(p)) {
                    target = o;
                    break;
                }
            }
            if (!target) target = app->root->HitTest(p);
            if (target && target->OnRightClick(p)) {
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;

    case WM_MOUSEWHEEL: {
        if (!app || !app->root) return 0;
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(hwnd, &pt);
        const Point p = ClientToDip(*app, MAKELPARAM(pt.x, pt.y));
        const i32 delta = GET_WHEEL_DELTA_WPARAM(wparam);

        Element* hit = app->root->HitTest(p);
        for (Element* e = hit; e; e = e->parent) {
            if (e->OnMouseWheel(p, delta)) {
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        return 0;
    }

    // ---- IME 组字（中文/日文输入法）----
    // 分工：窗口跟 IMM32 打交道（取组字串、定位候选窗），控件只管"画在哪、插到哪"。
    // 反过来做会让每个控件都依赖 <imm.h>，而真正需要 IME 的只有文本框。
    case WM_IME_SETCONTEXT:
        if (wparam == TRUE) {
            // 聚焦时确保 IME 上下文已关联 —— 这是「首字母丢失」的根因。
            // 不关联时消息顺序变成：WM_KEYDOWN → WM_CHAR(第一个字母，直接插进文本)
            // → WM_IME_STARTCOMPOSITION → WM_IME_COMPOSITION("剩下的字母")。
            // 实测 ceshi 打出 eshi、且 c 被插进原文，就是这个顺序。
            const BOOL assoc = ::ImmAssociateContextEx(hwnd, nullptr, IACE_DEFAULT);
            LogInfo("[ime] SETCONTEXT wparam=TRUE associate=%d", static_cast<int>(assoc));
        }
        // 只清组字窗那一位（0x2），保留候选窗位（0x1）——两个独立位，一起清就没候选窗了。
        // 组字串由控件自己画在光标处，再让系统画一遍会重影。
        lp &= ~static_cast<LPARAM>(ISC_SHOWUICOMPOSITIONWINDOW);
        return DefWindowProcW(hwnd, msg, wparam, lp);

    case WM_IME_STARTCOMPOSITION:
        LogInfo("[ime] STARTCOMPOSITION");
        UpdateImeWindow(hwnd, app ? app->focused : nullptr);
        return 0;

    case WM_IME_NOTIFY:
        // 候选窗开关通知。系统候选窗自己会显示，这里只记日志 ——
        // 用户报「候选窗完全不出现」时需要靠这条日志判断是没收到通知，还是收到了但没显示。
        LogInfo("[ime] NOTIFY cmd=%d", static_cast<int>(wparam));
        break;

    case WM_IME_COMPOSITION: {
        if (!app || !app->focused) return 0;
        HIMC imc = ::ImmGetContext(hwnd);
        if (!imc) return 0;
        LogInfo("[ime] COMPOSITION flags=0x%04X", static_cast<unsigned>(lp & 0x7FF));

        // 先取"上屏结果"。注意：bytes <= 0 时**不能** return ——
        // 同一条消息可能同时带 RESULTSTR 和 COMPSTR，提前返回会把组字串一起吞掉。
        if (lp & GCS_RESULTSTR) {
            const LONG bytes = ::ImmGetCompositionStringW(imc, GCS_RESULTSTR, nullptr, 0);
            LogInfo("[ime]   RESULTSTR bytes=%d", static_cast<int>(bytes));
            if (bytes > 0) {
                std::wstring w(static_cast<size_t>(bytes) / sizeof(wchar_t), L'\0');
                ::ImmGetCompositionStringW(imc, GCS_RESULTSTR, w.data(), bytes);
                app->focused->OnImeResult(w);
            }
        }
        if (lp & GCS_COMPSTR) {
            const LONG bytes = ::ImmGetCompositionStringW(imc, GCS_COMPSTR, nullptr, 0);
            std::wstring w;
            if (bytes > 0) {
                w.resize(static_cast<size_t>(bytes) / sizeof(wchar_t));
                ::ImmGetCompositionStringW(imc, GCS_COMPSTR, w.data(), bytes);
            }
            const LONG caret = ::ImmGetCompositionStringW(imc, GCS_CURSORPOS, nullptr, 0);
            LogInfo("[ime]   COMPSTR bytes=%d caret=%d", static_cast<int>(bytes), static_cast<int>(caret));
            app->focused->OnImeComposition(w, static_cast<i32>(caret));
        }
        ::ImmReleaseContext(hwnd, imc);
        UpdateImeWindow(hwnd, app ? app->focused : nullptr);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }

    case WM_IME_ENDCOMPOSITION:
        if (app && app->focused) app->focused->OnImeCancel();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_CHAR: {
        const u32 cp = static_cast<u32>(wparam);
        if (app && app->focused && (cp < 0xD800 || cp > 0xDFFF) && app->focused->OnChar(cp)) {
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        break;
    }

    case WM_KEYDOWN:
        // 不内置任何全局快捷键（包括 F2 切主题）：快捷键是宿主的交互决策。
        // 宿主想加就在自己的 WNDPROC 子类化里处理，再调 Application::SetTheme(name)。
        if (app && app->focused && app->focused->OnKeyDown(static_cast<i32>(wparam))) {
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        break;

    case WM_DROPFILES: {
        // 省事版拖放：只用 DragQueryFileW 解出路径（文件/文件夹都支持），
        // 不做拖入高亮（要那个得换 RegisterDragDrop + IDropTarget）。
        // 注意：取消对话框里"文件必须存在"，拖放路径要自己判断类型。
        auto drop = reinterpret_cast<HDROP>(wparam);
        if (app && app->self && app->self->FilesDropped) {
            const UINT count = ::DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            std::vector<std::string> paths;
            paths.reserve(count);
            for (UINT i = 0; i < count; ++i) {
                const UINT len = ::DragQueryFileW(drop, i, nullptr, 0);
                if (len == 0) continue;
                std::wstring w(static_cast<size_t>(len) + 1, L'\0');
                const UINT got = ::DragQueryFileW(drop, i, w.data(), len + 1);
                if (got == 0) continue;
                w.resize(got);
                paths.push_back(ToUtf8(w));
            }
            ::DragFinish(drop);
            if (!paths.empty()) app->self->FilesDropped(paths);
            return 0;
        }
        ::DragFinish(drop);
        return 0;
    }

    case WM_CLOSE:        // WPF 语义：Closing 返回 false 可取消关闭
        if (app && app->self && app->self->Closing) {
            if (!app->self->Closing()) return 0;
        }
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        // 不在 WM_DESTROY 里退出程序：多窗口时要等最后一个。
        // 真正的退出判定在 WM_NCDESTROY（窗口彻底销毁后）。
        return 0;

    case WM_NCDESTROY: {
        if (app) {
            app->closed = true;
            app->modalDone = true; // 唤醒 ShowDialog 的嵌套循环
            KillTimer(hwnd, kReloadTimer);
            app->render.Detach();
            // 故意不在这里 root.reset()：元素树里可能正有回调在执行
            //（比如按钮 clickHandler 里调 Close()），销毁树会连带销毁正在跑的 lambda。
            // 树由 Window 析构统一释放，生命周期更清楚。
            app->hwnd = nullptr;
            if (app->self && app->self->Closed) app->self->Closed();
        }
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        if (--g_liveWindows <= 0) {
            g_liveWindows = 0;
            Application::OnWindowDestroyed();
        }
        return DefWindowProcW(hwnd, msg, wparam, lp);
    }

    default:
        break;
    }

    return DefWindowProcW(hwnd, msg, wparam, lp);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lp) {
    return HandleMessage(hwnd, msg, wparam, lp);
}

// 真正的窗口类注册（放在 WndProc 定义之后）
bool RegisterHostClass() {
    static bool registered = false;
    if (registered) return true;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;

    if (!RegisterClassExW(&wc)) {
        // ERROR_CLASS_ALREADY_EXISTS 也算成功
        if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    }
    registered = true;
    return true;
}

// 从 XML 预读根节点尺寸与标题（创建窗口前需要）
void PreParseRoot(Window::Impl& app) {
    std::string src = app.layoutSource;
    if (src.empty() && !app.layoutPath.empty()) {
        std::ifstream f(app.layoutPath, std::ios::binary);
        if (f) src.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    if (src.empty()) return;

    XmlDocument doc = ParseXml(src);
    if (!doc.ok()) return;
    if (const auto* w = doc.root->Attr("width")) app.preWidth = static_cast<f32>(std::atof(w->c_str()));
    if (const auto* h = doc.root->Attr("height")) app.preHeight = static_cast<f32>(std::atof(h->c_str()));
    if (const auto* t = doc.root->Attr("title")) app.title = *t;
}

// 代码构建树时从元素自身读尺寸/标题（SetContent 用）
void PreParseRootFromTree(Window::Impl& app) {
    if (!app.root) return;
    if (app.root->width > 0.0f) app.preWidth = app.root->width;
    if (app.root->height > 0.0f) app.preHeight = app.root->height;
    const std::string t = app.root->GetProperty("title").ToText();
    if (!t.empty()) app.title = t;
}

} // namespace

// ============================ Window ============================
Window::Window() : impl_(std::make_unique<Impl>()) {
    impl_->self = this;

    // 登记到 Application：SetTheme 靠这个列表把所有窗口一起刷新
    Application::RegisterWindow_(this);

    // 元对象表必须先于任何 XML 加载填充好（延迟注册的坑）
    static bool typesRegistered = false;
    if (!typesRegistered) {
        RegisterBuiltinTypes();
        typesRegistered = true;
    }

    // 进程级 DPI 感知只需设一次
    static bool dpiSet = false;
    if (!dpiSet) {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        dpiSet = true;
    }
}

Window::~Window() {
    Application::UnregisterWindow_(this);
    if (impl_ && impl_->hwnd) {
        // 析构即关闭（WPF 里 Window 关闭后对象也就没用了）
        SetWindowLongPtrW(impl_->hwnd, GWLP_USERDATA, 0);
        DestroyWindow(impl_->hwnd);
    }
}

bool Window::LoadXml(const std::string& xml) {
    if (xml.empty()) {
        impl_->lastError = "布局 XML 为空";
        return false;
    }
    impl_->layoutSource = xml;
    impl_->layoutPath.clear();
    impl_->tracked = false;
    impl_->pendingReloadAt = 0;
    PreParseRoot(*impl_);

    // 立即建树（不等 Show）：WPF 里 InitializeComponent() 之后 Content 就能用。
    // 窗口未创建时 LoadLayout 用 preWidth/preHeight 做首次布局，不会碰 HWND。
    return LoadLayout(*impl_, false);
}

bool Window::LoadXmlFile(const std::string& path) {
    if (path.empty()) {
        impl_->layoutPath.clear();
        impl_->tracked = false;
        return true;
    }
    impl_->layoutPath = path;
    impl_->layoutSource.clear();
    impl_->tracked = false;
    impl_->pendingReloadAt = 0;
    PreParseRoot(*impl_);

    return LoadLayout(*impl_, false);
}

Element* Window::Content() const { return impl_ ? impl_->root.get() : nullptr; }

void Window::SetContent(std::unique_ptr<Element> root) {
    if (!impl_ || !root) return;

    impl_->layoutSource.clear();
    impl_->layoutPath.clear();
    impl_->tracked = false;
    impl_->pendingReloadAt = 0;

    impl_->root = std::move(root);
    impl_->captured = nullptr;
    impl_->hovered = nullptr;
    impl_->focused = nullptr;
    impl_->lastError.clear();

    // 树自带 title / width / height 时以它为准（和 XML 路径一致）
    PreParseRootFromTree(*impl_);
    if (impl_->hwnd) SetWindowTextW(impl_->hwnd, Widen(impl_->title).c_str());

    if (impl_->dataContext) impl_->root->SetDataContext(impl_->dataContext);
    if (impl_->layoutLoaded) impl_->layoutLoaded(impl_->root.get());

    Relayout(*impl_);
    if (impl_->hwnd) InvalidateRect(impl_->hwnd, nullptr, FALSE);
    impl_->loaded = true;
}

void Window::OnLayoutLoaded(std::function<void(Element*)> cb) {
    impl_->layoutLoaded = std::move(cb);
    // 树已经建好（LoadXml 早于本调用）→ 立即补调一次
    if (impl_->layoutLoaded && impl_->root) impl_->layoutLoaded(impl_->root.get());
}

void Window::SetDataContext(Object* dc) {
    impl_->dataContext = dc;
    if (impl_->root) impl_->root->SetDataContext(dc);
}

Object* Window::DataContext() const { return impl_ ? impl_->dataContext : nullptr; }

// 程序化焦点转移（WPF Keyboard.Focus）。点击驱动的焦点在 WM_LBUTTONDOWN 里
// 沿命中链找 focusable，那条路径不变；这里补的是"代码想主动聚焦某个控件"（如
// DataGrid 双击后把焦点交给内嵌编辑框）——否则 WM_CHAR/WM_KEYDOWN 不会流过去。
void Window::RequestFocus(Element* e) {
    if (!e) return;
    // 沿 parent 链找到树根，匹配到所属窗口（多窗口下焦点各自独立，不能只改当前窗口）
    Element* rootEl = e;
    while (rootEl->parent) rootEl = rootEl->parent;
    for (Window* w : Application::windows_) {
        if (!w || !w->impl_ || w->Content() != rootEl) continue;
        Impl* app = w->impl_.get();
        if (app->focused != e) {
            if (app->focused) app->focused->SetFocused(false);
            app->focused = e;
            e->SetFocused(true);
        }
        if (app->hwnd) InvalidateRect(app->hwnd, nullptr, FALSE);
        return;
    }
}

void Window::Show() {
    if (!impl_) return;
    if (impl_->closed) return;

    if (!impl_->hwnd) {
        if (!RegisterHostClass()) {
            impl_->lastError = "窗口类注册失败";
            return;
        }

        // 尺寸：显式属性优先，否则用 XML 根节点的
        f32 wDip = Width > 0.0f ? Width : impl_->preWidth;
        f32 hDip = Height > 0.0f ? Height : impl_->preHeight;
        // 下限用窗口自己的设置（提示框会比主窗口的 460×420 小）
        if (wDip < MinWidth) wDip = MinWidth;
        if (hDip < MinHeight) hDip = MinHeight;

        const UINT systemDpi = GetDpiForSystem();
        impl_->dpi = static_cast<f32>(systemDpi);

        // WP_DESIGN_DPI=144 可强制按 150% 渲染（验证高 DPI 用）
        {
            char dpiBuf[16]{};
            if (GetEnvironmentVariableA("WP_DESIGN_DPI", dpiBuf, sizeof(dpiBuf)) > 0) {
                const int forced = std::atoi(dpiBuf);
                if (forced >= 96 && forced <= 480) impl_->dpi = static_cast<f32>(forced);
            }
        }
        const UINT effectiveDpi = static_cast<UINT>(impl_->dpi);

        RECT rc{ 0, 0, static_cast<LONG>(wDip * static_cast<f32>(effectiveDpi) / 96.0f),
                 static_cast<LONG>(hDip * static_cast<f32>(effectiveDpi) / 96.0f) };
        // 无边框窗口：窗口尺寸 = 客户区尺寸（WM_NCCALCSIZE 已把边框吃成 0，不能再用 AdjustWindowRect 加边）
        impl_->frameless = Frameless;
        impl_->resizeBorder = ResizeBorder;
        impl_->cornerRadius = CornerRadius;
        if (!impl_->frameless) {
            AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, effectiveDpi);
        }

        if (LogEnabled("window")) LogInfo("[win] create dlg: wDip=%.1f hDip=%.1f dpi=%u -> window=%ldx%ld (Min=%.0fx%.0f)", wDip, hDip,
                effectiveDpi, rc.right - rc.left, rc.bottom - rc.top, MinWidth, MinHeight);

        if (!Title.empty()) impl_->title = Title;

        // Owner 作为 hWndParent 传入 → 形成 owner 关系（非 WS_CHILD，仍是顶层窗口）
        HWND ownerHwnd = nullptr;
        if (Owner && Owner->Handle()) ownerHwnd = static_cast<HWND>(Owner->Handle());

        impl_->hwnd = CreateWindowExW(0, kClassName, Widen(impl_->title).c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                      CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, ownerHwnd, nullptr,
                                      GetModuleHandleW(nullptr), impl_.get());
        if (!impl_->hwnd) {
            impl_->lastError = "窗口创建失败";
            LogInfo("[wp] CreateWindowExW 失败，GetLastError=%lu", GetLastError());
            return;
        }

        // 接受拖放（WM_DROPFILES + DragQueryFileW，见 WndProc 里的处理）
        ::DragAcceptFiles(impl_->hwnd, TRUE);

        // 标题栏跟随主题（深色主题 → 深色标题栏），否则深色窗口顶着一条白标题栏
        ApplyDwmTitleBar(impl_->hwnd);
        if (impl_->frameless && impl_->cornerRadius > 0.5f) {
            // Win11 圆角（DWMWA_WINDOW_CORNER_PREFERENCE = 33；2 = DWMWCP_ROUND）
            const DWORD cornerPref = 2;
            DwmSetWindowAttribute(impl_->hwnd, 33, &cornerPref, sizeof(cornerPref));
        }

        if (impl_->frameless) {
            // 创建后强制重算一次非客户区（WM_NCCALCSIZE），让"客户区=整窗"立刻落到窗口上，
            // 否则 CreateWindow 期间系统算出的边框/标题栏会留到第一次 Show（双标题栏）。
            ::SetWindowPos(impl_->hwnd, nullptr, 0, 0, 0, 0,
                           SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }

        RECT client{};
        GetClientRect(impl_->hwnd, &client);
        if (!impl_->render.Attach(impl_->hwnd, impl_->dpi, static_cast<u32>(client.right),
                                  static_cast<u32>(client.bottom))) {
            impl_->lastError = "Direct2D 初始化失败（显卡驱动或远程桌面限制）";
            MessageBoxA(impl_->hwnd, "Direct2D 初始化失败（显卡驱动或远程桌面限制）", "WpfLite", MB_ICONERROR);
            return;
        }

        if (!impl_->root) {
            LoadLayout(*impl_, false); // 失败时仍显示空窗口，错误见 LastError()
        } else {
            Relayout(*impl_); // 树已在 LoadXml 阶段建好，按真实客户区重排
        }
        SetTimer(impl_->hwnd, kReloadTimer, kReloadIntervalMs, nullptr);
        SetTimer(impl_->hwnd, kAnimTimer, kAnimIntervalMs, nullptr);

        // 把"脏标记 → InvalidateRect"接上：AppendLine / 属性赋值这类纯代码驱动的
        // 更新要立刻上屏，不能指望热重载定时器（内嵌布局的窗口它照样会跑，
        // 但那是 200ms 延迟，而且关掉热重载后就没有了）。
        SetHostInvalidate(
            +[](void* user) {
                auto* self = static_cast<Impl*>(user);
                if (self && self->hwnd) InvalidateRect(self->hwnd, nullptr, FALSE);
            },
            impl_.get());
    }

    ShowWindow(impl_->hwnd, SW_SHOW);
    UpdateWindow(impl_->hwnd);
    SetFocus(impl_->hwnd);

    // WPF 语义：Loaded 在首次显示后触发一次
    if (!impl_->shownOnce) {
        impl_->shownOnce = true;
        if (Loaded) Loaded();
    }
}

bool Window::ShowDialog(Window* owner) {
    Owner = owner;
    if (owner && owner->Handle()) EnableWindow(static_cast<HWND>(owner->Handle()), FALSE);

    Show();

    // 创建失败时绝不能进消息循环（modalDone 永远不会被置真 → 死锁）
    if (!impl_->hwnd || !IsWindow(static_cast<HWND>(impl_->hwnd))) {
        LogInfo("[wp] ShowDialog 失败：%s", impl_->lastError.c_str());
        if (owner && owner->Handle()) EnableWindow(static_cast<HWND>(owner->Handle()), TRUE);
        return false;
    }

    impl_->modalRunning = true;
    impl_->modalDone = false;
    MSG msg{};
    while (!impl_->modalDone && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    impl_->modalRunning = false;

    if (owner && owner->Handle()) {
        EnableWindow(static_cast<HWND>(owner->Handle()), TRUE);
        SetActiveWindow(static_cast<HWND>(owner->Handle()));
    }
    return DialogResult;
}

void Window::Close() {
    if (!impl_ || !impl_->hwnd) return;
    // 走 WM_CLOSE 的统一路径（含 Closing 可取消）
    SendMessageW(impl_->hwnd, WM_CLOSE, 0, 0);
}

void Window::Hide() {
    if (impl_ && impl_->hwnd) ShowWindow(impl_->hwnd, SW_HIDE);
}

void* Window::Handle() const { return impl_ ? impl_->hwnd : nullptr; }

bool Window::IsLoaded() const { return impl_ && impl_->loaded; }

bool Window::IsClosed() const { return impl_ && impl_->closed; }

const std::string& Window::LastError() const {
    static const std::string kEmpty;
    return impl_ ? impl_->lastError : kEmpty;
}

bool Window::ApplyTheme(const std::string& name) {
    if (!theme::Apply(name)) {
        impl_->lastError = "未知主题：" + name;
        return false;
    }
    RefreshTheme();
    return true;
}

void Window::RefreshTheme() {
    // 只按"当前"主题重新解析令牌，不切换主题（切换由 Application::SetTheme / ApplyTheme 做）
    if (impl_->root) {
        impl_->root->RefreshTheme();
        Relayout(*impl_);
    }
    if (impl_->hwnd) {
        ApplyDwmTitleBar(impl_->hwnd);   // 标题栏也跟着换，否则深色窗口顶一条白条
        InvalidateRect(impl_->hwnd, nullptr, FALSE);
    }
}

// ============================ 无边框窗口 / 窗口操作 ============================
// 自绘标题栏的 MouseDown 回调里调 BeginDragMove()：走系统拖拽循环，
// 因此贴边吸附、Win+方向键、双屏拖动都是系统行为（与 WPF DragMove 等价）。
bool Window::BeginDragMove() {
    if (!impl_ || !impl_->hwnd || !impl_->frameless) return false;
    if (IsZoomed(impl_->hwnd)) return false;   // 最大化状态拖动无意义（与 WPF 一致）
    ::ReleaseCapture();
    ::SendMessageW(impl_->hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    return true;
}

void Window::Minimize() {
    if (impl_ && impl_->hwnd) ::ShowWindow(impl_->hwnd, SW_MINIMIZE);
}

void Window::Maximize() {
    if (!impl_ || !impl_->hwnd) return;
    ::ShowWindow(impl_->hwnd, ::IsZoomed(impl_->hwnd) ? SW_RESTORE : SW_MAXIMIZE);
}

void Window::Restore() {
    if (!impl_ || !impl_->hwnd) return;
    if (::IsZoomed(impl_->hwnd) || ::IsIconic(impl_->hwnd)) ::ShowWindow(impl_->hwnd, SW_RESTORE);
}

bool Window::IsMaximizedWindow() const {
    return impl_ && impl_->hwnd && ::IsZoomed(impl_->hwnd) != 0;
}

} // namespace wp
