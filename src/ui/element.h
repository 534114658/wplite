// 元素树基类：无虚同步的"测量 → 排布 → 绘制"三段式骨架（WPF/Avalonia 的同一套思路，裁到最小）。
#pragma once

#include "core/base.h"
#include "meta/meta.h"
#include "meta/style.h"
#include <memory>
#include "paint/painter.h"
#include "theme/theme.h"

namespace wp {

class BindingExpression;

// 脏标记 → 立刻重绘的宿主钩子。
//
// 为什么需要它：Element::InvalidateVisual() 只是把 visualDirty_ 往上标，
// 真正让窗口重绘要调 InvalidateRect。原来只有"热重载轮询定时器"兜底触发，
// 而内嵌布局的窗口没有那个定时器 —— 于是 AppendLine / 属性赋值这类
// **纯代码驱动**的更新，界面永远不刷新（鼠标事件能动，是因为
// WM_MOUSEMOVE 处理里手工补了 InvalidateRect）。
//
// Window 创建时注册（user 传自己的 Impl*）；纯逻辑测试不注册则什么也不做。
using HostInvalidateFn = void (*)(void* user);
void SetHostInvalidate(HostInvalidateFn fn, void* user);

class Element : public Object {
public:
    Element();
    ~Element() override;

    // ---- 树 ----
    Element* parent = nullptr;
    std::vector<std::unique_ptr<Element>> ownedChildren;
    void Add(Element* child);
    void ClearChildren();
    // 移除并交出某个子元素的所有权（虚拟化容器回收入口）。没有这个子元素返回 nullptr。
    std::unique_ptr<Element> RemoveChild(Element* child);
    const std::vector<std::unique_ptr<Element>>& Children() const { return ownedChildren; }

    // ---- 属性（由元对象注册，XML 可写） ----
    std::string id;
    // 悬停提示（XML: tooltip="..."）。子元素没写时会沿父链向上找第一个有值的 ——
    // 这样给 GroupBox 写一次 tooltip，里面所有控件都共用。
    std::string tooltip;
    f32 width = kUndefined;  // <=0 表示由父布局决定
    f32 height = kUndefined;
    bool visible = true;

    // ---- 布局/绘制状态 ----
    Rect absBounds; // 屏幕坐标（DIP），已含父偏移
    Size desiredSize;

    void InvalidateMeasure();
    void InvalidateVisual();
    bool IsMeasureDirty() const { return measureDirty_; }
    bool IsVisualDirty() const { return visualDirty_; }
    void ClearVisualDirty() { visualDirty_ = false; }
    // 渲染完毕自顶向下清脏标记
    void ClearDirtyRecursive() {
        visualDirty_ = false;
        for (auto& c : ownedChildren) c->ClearDirtyRecursive();
    }

    Size Measure(Size available);
    virtual void Arrange(const Rect& finalRect);
    virtual void Render(Painter& p);

    // ---- 浮层（下拉列表 / 悬浮提示）----
    // 由根元素统一持有，绘制与命中测试都排在整棵树之上。
    // 否则弹出列表会被同级的后续兄弟元素盖住（ComboBox 下面还有 Slider）。
    std::vector<Element*> topLayer;
    Element* Root() const;
    Element* Parent() const { return parent; }
    void PushTopLayer();
    void PopTopLayer();
    void DismissTopLayers();
    void RenderTopLayers(Painter& p);
    virtual bool HitTestTopLayer(Point) const { return false; }
    // 浮层默认就画自己。原来这里是空实现，导致"进了 topLayer 却什么都不显示"——
    // 这个坑 Tooltip 和 ModalOverlay 各踩了一次。重写这个函数是为了做特别处理
    // （ComboBox 下拉要画在受控位置），而不是为了"什么都不画"。
    virtual void RenderTopLayer(Painter& p) { Render(p); }
    virtual void DismissTopLayer() {}

    // ---- 通用外观（容器/面板用）----
    // background 绑 CardBg 令牌、borderColor 绑 CardBorder：
    // 写 backgroundVisible="true" 就用主题色（切主题跟着变）；
    // 想写死颜色则在 XML 里给 background="#FFFFFF"（显式值优先于主题）。
    bool backgroundVisible = false;
    Color background = theme::Tok(ThemeToken::CardBg);
    Color borderColor = theme::Tok(ThemeToken::CardBorder);
    f32 borderWidth = 0.0f;
    f32 cornerRadius = 8.0f;

    // ---- 主题 ----
    // 切换主题后由宿主调用：刷新自身令牌属性（不含被显式覆盖的），并递归整棵子树
    void RefreshTheme();

    // ---- 数据绑定（MVVM）----
    // dataContext：绑定源。子元素向上查找最近的非空 dataContext（继承语义）。
    Object* dataContext = nullptr;
    void SetDataContext(Object* dc); // 下发到自身与所有子元素
    Object* FindDataContext() const;
    void AddBinding(std::unique_ptr<BindingExpression> binding);
    void ClearBindings();
    size_t BindingCount() const { return bindings_.size(); }
    // 把本元素上所有 TwoWay 绑定立即回写到源。
    // UpdateSourceTrigger=LostFocus 的控件（TextBox）在自己的失焦路径里调用它。
    void UpdateSourceAll();

    // 按 id 在子树里查找（id 是 XML 里能写的属性）。T 默认为 Element。
    Element* FindById(const std::string& targetId);

    // ---- 交互 ----
    // 无边框窗口的自绘标题栏拖动（XML: dragWindow="true"）。标了这个的元素上按下左键时，
    // 宿主改发 WM_NCLBUTTONDOWN(HTCAPTION) 走系统拖动循环（贴边吸附/Win+方向键都由系统管）。
    // 按钮等交互子控件请放在没标记的兄弟/父容器里，否则它们的点击会被拖动吃掉。
    bool dragWindowOnPress = false;
    virtual Element* HitTest(Point p);
    virtual bool OnMouseDown(Point p);
    virtual void OnMouseMove(Point p, bool dragging);
    // 鼠标离开本元素（或被同级的另一个元素取代）。
    // 由 Window 在"命中目标变化"和 WM_MOUSELEAVE 时调用。
    // 悬停高亮必须在这里清除 —— 只靠 OnMouseMove 是不够的：
    // 鼠标移出后 WM_MOUSEMOVE 不再派发给本元素，高亮会一直亮着。
    virtual void OnMouseLeave();
    virtual void OnMouseUp(Point p);
    virtual bool OnMouseWheel(Point p, i32 delta); // 返回 true 表示已消费（不再向上冒泡）
    // 右键：返回 true 表示已处理（例如弹出菜单），宿主不再做默认行为
    virtual bool OnRightClick(Point p);

    // 右键按下。返回 true 表示"我要接管右键拖拽"：之后的移动继续走 OnMouseMove，
    // 抬起走 OnRightMouseUp，且不再触发 OnRightClick。
    // 用来做"右键按住涂抹/擦除"这类连续手势——只在抬起时才响应会完全没有拖动过程。
    virtual bool OnRightMouseDown(Point p);
    virtual void OnRightMouseUp(Point p);
    virtual bool WantsHandCursor(Point p) const;

    // ---- 视觉状态（伪类）----
    // 由控件在状态变化时设置：Button 在 hover/press 时改它，样式系统按它匹配
    // `<Style targetType="Button" state="hover">` 这类规则。
    // 空串 = 常态。
    std::string visualState;
    // 样式表由 loader 在整棵树建好后挂上；为空表示这个元素没参与样式系统
    // （代码里 new 出来的控件就是这种，一样能工作，只是不吃 <Style>）。
    std::shared_ptr<const StyleSheet> styleSheet;

    // 当前可视矩形（绝对坐标）。空矩形（h<=0）= 无限制，全部可见。
    //
    // 由滚动容器在 Render 前填好：ScrollViewer::Render 里 PushClip(vp) 之后、
    // 调子元素 Render 之前设上。自绘控件（ListBox/DataGrid）据此跳过滚出屏幕的行，
    // 否则 1000 行列表每帧要造 1000 个 DirectWrite 布局对象 —— 那是纯浪费。
    //
    // 为什么不放进 Painter 的 clip 栈去查：clip 是后端实现细节（D2D 有 clip 矩形的
    // 精确查询），换后端就查不到了；而这个值本来就在 ScrollViewer 手里，直接传最省。
    // ---- 颜色过渡（Transition）----
    // 一个正在跑的插值：from → to，t 从 0 走到 1。
    struct ColorAnim {
        Color from{};
        Color to{};
        f32 t = 1.0f;       // 1 = 已结束
        f32 durationMs = 0.0f;
        const PropertyMeta* prop = nullptr;
    };
    std::vector<ColorAnim> colorAnims;
    // 让属性 prop 从当前值平滑过渡到 target（durationMs <= 0 时直接赋值）。
    // 只处理颜色：数值属性的插值需要知道"这个属性是不是颜色"，
    // 而 Value 的类型信息在 meta 层，做统一插值会把两层的职责搅在一起。
    void AnimateColor(const PropertyMeta* prop, const Color& target, f32 durationMs);
    // 推进所有动画；返回 true 表示还有活的（需要继续重绘）
    bool TickAnimations(f32 dtMs);
    bool HasActiveAnimations() const;
    // 递归推进整棵子树；返回 true 表示还有活的（宿主据此保持动画定时器）
    static bool TickTree(Element* root, f32 dtMs);
    // 按 id 把 oldRoot 子树里的运行时状态搬到 newRoot 同 id 同类型的元素上。
    // 返回搬了几个。
    static int CopyTreeRuntimeState(Element* oldRoot, Element* newRoot);

    // 热重载重建树时，把"用户交互产生的状态"从旧元素搬过来。
    //
    // 边界很清楚：只搬**不是 XML 属性**的东西（选中项、滚动位置、光标）。
    // XML 里写了的属性一律以新文件为准 —— 否则改个 width 存盘却看到控件还停在旧位置，
    // 用户会以为热重载坏了。
    //
    // src 的类型已经由调用方（CopyTreeRuntimeState）校验过同 id 同名类型，
    // 但子类实现里仍建议 dynamic_cast 一次，防御性更强。
    virtual void CopyRuntimeStateFrom(const Element* src) { (void)src; }

    // 不参与布局的附属元素（目前只有 Tooltip）：不进 ownedChildren，
    // 因为进了就会被 Measure/Arrange/Render 当成正式内容，把真内容挤掉
    // （实测：Tooltip 一 Add 到 Window，整窗白屏 —— Window 有两个子元素时布局语义变了）。
    // 所有权仍归本元素，随本元素析构。
    std::unique_ptr<Element> accessory;

    Rect visibleRect{};
    bool HasVisibleRect() const { return visibleRect.h > 0.0f; }  // 共享持有：StyleSheet 由 loader 创建，寿命要跟元素树一样长
    void SetVisualState(const std::string& s);
    // 当前被伪类规则占用的属性。state 变回常态时要把它们恢复，
    // 否则 hover 设的底色会永久留在元素上（实测过：鼠标移开按钮还是深蓝）。
    std::vector<const PropertyMeta*> stateOwnedProps;

    // ---- Grid 附加属性（任何元素都能用，只有放在 Grid 里才生效）----
    // 属性名带 `grid.` 前缀，避免和控件自己的 row/column 概念冲突
    // （DataGrid 有 selectedIndex，Slider 有 value，将来某个控件也可能有 column）。
    i32 gridRow = 0;
    i32 gridColumn = 0;
    i32 gridRowSpan = 1;
    i32 gridColumnSpan = 1;

    // ---- 焦点与键盘 ----
    // focusable=true 的元素被点击后获得键盘输入；宿主负责在点击时转移焦点
    bool focusable = false;
    bool IsFocused() const { return focused_; }
    virtual void SetFocused(bool f);
    virtual bool OnKeyDown(i32 vk);    // VK_* 虚拟键码
    virtual bool OnChar(u32 codepoint); // 已翻译的字符（UTF-32）

    // ---- IME 组字（中文/日文输入法）----
    // 默认实现 = 不支持 IME。只有需要接收文本的元素（TextBox）才重写。
    // 分工：控件负责"组字串画在哪、上屏后怎么插入"，窗口负责跟 IMM32 打交道
    // （取组字串、定位候选窗）。反过来做会让每个控件都依赖 <imm.h>。
    //
    // 插入点矩形：客户端坐标（左上角 + 宽高）。候选窗定位和组字串绘制都用它。
    // 返回 false = 现在没有插入点（没焦点 / 只读），窗口应放弃 IME 交互。
    virtual bool GetImeCaretRect(Rect& out) const {
        (void)out;
        return false;
    }
    // ---- 光标闪烁 ----
    // 返回"光标闪烁相位编号"：每次显↔隐切换后值会变（≥1）；0 = 不闪 / 不需要光标。
    // 宿主动画定时器（16ms）每帧查一次并与上次比对：变了才重绘一次（约 530ms 一次）。
    // （★ 不能返回"下次切换的绝对时刻"再用 now>=next 判断：相位已翻过之后
    //   再查会返回再下一个边界，条件永远不成立 → 光标不闪，实测踩过。）
    virtual u64 CaretBlinkPhase() const { return 0; }
    // 组字进行中（用户还没确认）。text 是当前组字串，caret 是光标在其中的字符下标。
    virtual void OnImeComposition(const std::wstring& text, i32 caret) {
        (void)text;
        (void)caret;
    }
    // 组字上屏（用户按空格/回车确认）。
    virtual void OnImeResult(const std::wstring& text) { (void)text; }
    // 组字取消（用户按 Esc，或输入法被切走）。
    virtual void OnImeCancel() {}

    virtual void OnPropertyChanged(const char* name);
    void ApplyAttribute(const std::string& key, const std::string& val);

    WP_OBJECT_BODY(Element)

protected:
    virtual Size MeasureOverride(Size available);
    virtual void ArrangeOverride(Size finalSize);

    // 容器渲染开头调用：画统一背景/边框（透明则跳过）
    void RenderBackground(Painter& p) const;

    bool measureDirty_ = true;
    bool visualDirty_ = true;
    Size lastAvailable_{ -1.0f, -1.0f };

private:
    std::vector<std::unique_ptr<BindingExpression>> bindings_;
    bool focused_ = false;
};

} // namespace wp
