// OS 窗口对象，语义对齐 C# WPF 的 System.Windows.Window。
//
// 与 C# WPF 的对应关系：
//   WPF Window          →  wp::Window
//   InitializeComponent →  LoadXml(xml)
//   DataContext         →  SetDataContext(Object*) / DataContext()
//   Show()              →  Show()
//   ShowDialog()        →  ShowDialog(owner)
//   Close()             →  Close()
//   Owner               →  Owner
//   Loaded/Closing/Closed 事件  →  同名 std::function
//
// 注意：XML 里的 <Window> 标签映射到 wp::RootView（内容宿主），不是本类。
// 本类持有 RootView 树 + D2D 渲染宿主 + Win32 窗口状态，一个实例 = 一个 HWND。
#pragma once

#include "core/base.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace wp {

class Element;
class Object;

class Window {
public:
    Window();
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // ---------------- 内容 ----------------
    // 加载布局 XML 字符串（≈ InitializeComponent）。失败返回 false，错误见 LastError()。
    bool LoadXml(const std::string& xml);
    // 加载外部 XML 文件并启用热重载（开发期用）。空路径 = 关闭热重载。
    bool LoadXmlFile(const std::string& path);
    // 直接用代码构建的元素树作为内容（跳过 XML）。
    // 适合动态内容（提示框、按数据生成的界面）——省掉拼 XML 字符串和转义。
    void SetContent(std::unique_ptr<Element> root);
    // 根元素（RootView），可用于 FindById 查找控件
    Element* Content() const;
    // 同 Content()，语义更贴近"树的根"
    Element* Root() const { return Content(); }

    // ---------------- 数据上下文 ----------------
    // 挂 ViewModel；向下继承到所有子元素（WPF 的 DataContext 继承语义）
    void SetDataContext(Object* dc);
    Object* DataContext() const;

    // ---------------- 焦点 ----------------
    // 让 e 获得键盘焦点（对应 WPF 的 Keyboard.Focus(e)）。
    // 场景：程序化聚焦——比如 DataGrid 双击单元格后把焦点交给内嵌编辑框。
    // e 必须已在某个窗口的树里（沿 parent 链能走到该窗口的 Content），否则不动。
    // 点击驱动的焦点转移（窗口 WM_LBUTTONDOWN 沿命中链找 focusable）不受影响。
    static void RequestFocus(Element* e);

    // ---------------- 生命周期 ----------------
    void Show();                                    // 非模态
    bool ShowDialog(Window* owner = nullptr);       // 模态，阻塞到关闭；返回 DialogResult
    void Close();                                   // 触发 Closing（可取消）→ Closed
    void Hide();

    // ---------------- 属性 ----------------
    std::string Title;          // 空 = 取 XML 根节点 title
    f32 Width = 0.0f;           // 0 = 取 XML 根节点 width
    f32 Height = 0.0f;          // 0 = 取 XML 根节点 height
    Window* Owner = nullptr;    // 所有者窗口（跟随主窗口最小化/关闭）
    // 用户拖拽的最小尺寸（DIP）。主窗口默认 460×420 防止拖到看不清；
    // 小对话框（提示框等）请设成自己的实际尺寸或 0，否则会被撑大。
    f32 MinWidth = 460.0f;
    f32 MinHeight = 420.0f;

    // ---------------- 无边框窗口（自定义标题栏；WPF WindowStyle=None + WindowChrome 对应物）----
    // 需在 Show() 之前设置。设了之后：系统标题栏/边框去掉，客户区 = 整个窗口；
    // ResizeBorder 像素的边缘仍可拖拽缩放（WM_NCHITTEST）；自绘标题栏的 MouseDown 里调
    // BeginDragMove() 即可拖动窗口（等价 WPF Window.DragMove）。
    bool Frameless = false;
    f32 ResizeBorder = 5.0f;   // 无边框时可缩放边缘厚度（DIP）
    f32 CornerRadius = 0.0f;   // >0 时请求 DWM Win11 圆角（DIP）

    // ---------------- 窗口操作（等价 WPF WindowState / DragMove）----
    bool BeginDragMove();      // 开始系统拖动（直到松手/Alt+F4 等）；返回是否成功
    void Minimize();
    void Maximize();           // 切换 最大化 ↔ 还原
    void Restore();
    // 不能叫 IsMaximized：winuser.h 有同名宏（展开成 IsZoomed）
    bool IsMaximizedWindow() const;

    // ---------------- 事件 ----------------
    // 每次布局（重新）加载完成后触发，参数是新的根元素。
    // 热重载重建树后也会触发 —— 在这里重新 FindById 挂 clickHandler 才是对的。
    // 用方法而非裸 std::function：设置时若树已建好会立即补调一次，
    // 免得调用方踩"先 LoadXml 还是先挂回调"的顺序坑。
    void OnLayoutLoaded(std::function<void(Element* root)> cb);
    // 窗口首次显示后触发一次（对齐 WPF 的 Loaded）
    std::function<void()> Loaded;
    std::function<bool()> Closing;   // 返回 false 取消关闭（WPF 的 e.Cancel = true）
    std::function<void()> Closed;    // 窗口已销毁

    // ---------------- 拖放 ----------------
    // 文件/文件夹被拖进窗口时回调，路径已解析成 UTF-8 列表。
    // 每个路径可能是文件或目录，由调用方自己判断类型。
    // 省事版实现（WM_DROPFILES）：只支持文件系统路径（够绝大多数场景），
    // 不做 DragEnter 拖入高亮反馈——需要的话得换 RegisterDragDrop + IDropTarget。
    std::function<void(const std::vector<std::string>&)> FilesDropped;

    // ---------------- 访问 ----------------
    void* Handle() const;            // 实际类型 HWND；用 void* 避免头文件拉进 windows.h
    bool IsLoaded() const;
    bool IsClosed() const;
    const std::string& LastError() const;

    // 切换主题（进程级生效，本窗口立即刷新）。
    // 多窗口场景建议用 Application::SetTheme()，它会把所有窗口一起刷新。
    bool ApplyTheme(const std::string& name);
    // 按"当前"主题重新解析令牌并重绘本窗口（不改主题）。
    // 由 Application::SetTheme 在进程级切换后逐个窗口调用；宿主一般不需要直接调。
    void RefreshTheme();

    // 模态返回值（ShowDialog 期间由 Close(result) 设置）
    bool DialogResult = false;

    // ---------------- 内部（宿主 / Application 使用）----------------
    struct Impl;
    Impl* GetImpl() const { return impl_.get(); }

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace wp
