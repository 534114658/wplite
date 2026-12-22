#include "ui/element.h"
#include <vector>

#include "meta/binding.h"

namespace wp {

Element::Element() = default;
Element::~Element() = default;

void Element::Add(Element* child) {
    if (!child) return;
    child->parent = this;
    ownedChildren.emplace_back(child);
    InvalidateMeasure();
}

void Element::ClearChildren() {
    ownedChildren.clear();
    InvalidateMeasure();
}

std::unique_ptr<Element> Element::RemoveChild(Element* child) {
    for (auto it = ownedChildren.begin(); it != ownedChildren.end(); ++it) {
        if (it->get() == child) {
            std::unique_ptr<Element> out = std::move(*it);
            ownedChildren.erase(it);
            if (out) out->parent = nullptr;
            InvalidateMeasure();
            return out;
        }
    }
    return nullptr;
}

void Element::InvalidateMeasure() {
    measureDirty_ = true;
    visualDirty_ = true;
    for (Element* p = parent; p; p = p->parent) p->measureDirty_ = true;
}

namespace {
HostInvalidateFn g_hostInvalidate = nullptr;
void* g_hostInvalidateUser = nullptr;
} // namespace

void SetHostInvalidate(HostInvalidateFn fn, void* user) {
    g_hostInvalidate = fn;
    g_hostInvalidateUser = user;
}

void Element::InvalidateVisual() {
    visualDirty_ = true;
    // 向上传播：根节点的 IsVisualDirty() 即"整棵树需要重绘"
    for (Element* p = parent; p; p = p->parent) p->visualDirty_ = true;
    // 立刻通知宿主 InvalidateRect —— 否则纯代码驱动的更新（AppendLine / 属性赋值）
    // 要等热重载定时器才上屏，而内嵌布局的窗口根本没有那个定时器。
    if (g_hostInvalidate) g_hostInvalidate(g_hostInvalidateUser);
}

Size Element::Measure(Size available) {
    const bool sameAvail = (available.w == lastAvailable_.w && available.h == lastAvailable_.h);
    if (!measureDirty_ && sameAvail) return desiredSize;

    lastAvailable_ = available;
    Size childAvail = available;
    if (width > 0.0f) childAvail.w = width;
    if (height > 0.0f) childAvail.h = height;

    Size d = MeasureOverride(childAvail);
    if (width > 0.0f) d.w = width;
    if (height > 0.0f) d.h = height;
    d.w = std::max(0.0f, d.w);
    d.h = std::max(0.0f, d.h);

    desiredSize = d;
    measureDirty_ = false;
    return d;
}

void Element::Arrange(const Rect& finalRect) {
    absBounds = finalRect;
    ArrangeOverride(Size{ finalRect.w, finalRect.h });
    visualDirty_ = true;
}

void Element::Render(Painter&) {}

void Element::SetDataContext(Object* dc) {
    dataContext = dc;
    Object* eff = FindDataContext();
    for (auto& b : bindings_) {
        if (b) b->SetDataContext(eff);
    }
    for (auto& c : ownedChildren) {
        if (c) c->SetDataContext(dc);
    }
}

Object* Element::FindDataContext() const {
    for (const Element* e = this; e; e = e->parent) {
        if (e->dataContext) return e->dataContext;
    }
    return nullptr;
}

void Element::AddBinding(std::unique_ptr<BindingExpression> binding) {
    if (!binding) return;
    // 立刻用当前（可能是继承来的）dataContext 解析一次；之后 SetDataContext 会重解析
    binding->SetDataContext(FindDataContext());
    bindings_.push_back(std::move(binding));
}

void Element::RenderBackground(Painter& p) const {
    if (backgroundVisible && background.a > 0.001f) {
        if (cornerRadius > 0.5f) {
            p.FillRoundRect(absBounds, cornerRadius, background);
        } else {
            p.FillRect(absBounds, background);
        }
    }
    if (borderWidth > 0.0f && borderColor.a > 0.001f) {
        p.StrokeRoundRect(absBounds, cornerRadius, borderColor, borderWidth);
    }
}

void Element::ClearBindings() { bindings_.clear(); }

void Element::AnimateColor(const PropertyMeta* prop, const Color& target, f32 durationMs) {
    if (!prop || !prop->setter) return;
    if (durationMs <= 1.0f) {
        // 零时长 = 不要动画，直接落值（也顺手清掉同属性的在跑动画）
        for (auto it = colorAnims.begin(); it != colorAnims.end();) {
            if (it->prop == prop) it = colorAnims.erase(it); else ++it;
        }
        prop->setter(this, Value::From(target));
        return;
    }
    Color cur{};
    // 当前值：先看有没有动画在跑（取插值中间值），否则读属性
    bool found = false;
    for (const auto& a : colorAnims) {
        if (a.prop == prop) { cur = Mix(a.from, a.to, a.t); found = true; break; }
    }
    if (!found) {
        const Value v = prop->getter ? prop->getter(this) : Value{};
        cur = v.ToColor();
    }
    // 同属性的旧动画直接替换（用户连续改值时不排队，否则会看到"追不上"的延迟）
    for (auto it = colorAnims.begin(); it != colorAnims.end();) {
        if (it->prop == prop) it = colorAnims.erase(it); else ++it;
    }
    ColorAnim a;
    a.from = cur;
    a.to = target;
    a.t = 0.0f;
    a.durationMs = durationMs;
    a.prop = prop;
    colorAnims.push_back(a);
    LogInfo("[anim] 起 %s: from=(%.2f,%.2f,%.2f,a=%.2f) to=(%.2f,%.2f,%.2f,a=%.2f) dur=%.0f%s",
            prop->name.c_str(), a.from.r, a.from.g, a.from.b, a.from.a, a.to.r, a.to.g, a.to.b, a.to.a,
            a.durationMs, found ? "（承前帧）" : "（读属性）");
    InvalidateVisual();
}

bool Element::TickAnimations(f32 dtMs) {
    bool alive = false;
    for (auto& a : colorAnims) {
        if (a.t >= 1.0f) continue;
        a.t = std::min(1.0f, a.t + dtMs / std::max(1.0f, a.durationMs));
        const Color v = Mix(a.from, a.to, a.t);
        a.prop->setter(this, Value::From(v));
        if (a.t < 1.0f) alive = true;
    }
    if (alive) InvalidateVisual();
    return alive;
}

bool Element::HasActiveAnimations() const {
    for (const auto& a : colorAnims) {
        if (a.t < 1.0f) return true;
    }
    return false;
}

bool Element::TickTree(Element* root, f32 dtMs) {
    if (!root) return false;
    bool alive = root->TickAnimations(dtMs);
    for (auto& c : root->ownedChildren) {
        if (c && TickTree(c.get(), dtMs)) alive = true;
    }
    return alive;
}

namespace {
void CollectById(Element* el, std::unordered_map<std::string, Element*>& out) {
    if (!el) return;
    const std::string& id = el->id;
    if (!id.empty()) out.emplace(id, el);   // 同名只认第一个
    for (auto& c : el->ownedChildren) CollectById(c.get(), out);
}
void ApplyById(Element* el, const std::unordered_map<std::string, Element*>& old, int& count) {
    if (!el) return;
    if (!el->id.empty()) {
        auto it = old.find(el->id);
        // 类型必须一致：同一个 id 从 Button 改成 Slider 时硬搬状态是没意义的
        if (it != old.end() && it->second->GetTypeInfo().name == el->GetTypeInfo().name) {
            el->CopyRuntimeStateFrom(it->second);
            ++count;
        }
    }
    for (auto& c : el->ownedChildren) ApplyById(c.get(), old, count);
}
}  // namespace

int Element::CopyTreeRuntimeState(Element* oldRoot, Element* newRoot) {
    if (!oldRoot || !newRoot) return 0;
    std::unordered_map<std::string, Element*> old;
    CollectById(oldRoot, old);
    if (old.empty()) return 0;
    int count = 0;
    ApplyById(newRoot, old, count);
    return count;
}

void Element::SetVisualState(const std::string& s) {
    if (visualState == s) return;
    const bool leavingState = !visualState.empty() && s.empty();
    visualState = s;
    if (leavingState) {
        // 伪类设过的属性要有人负责撤销：回到该属性的默认值（WP_PROP_THEME 的默认值
        // 来自主题令牌，所以"回到默认"就是"回到主题色"）。
        // 派发的抽象做法是维护完整的"样式来源栈"，但那会把属性系统改造成 CSS 引擎，
        // 对这个规模的框架不划算 —— 记录 + 复位足够覆盖 hover/pressed/disabled。
        for (const auto* p : stateOwnedProps) {
            if (p && p->setter) p->setter(this, p->defaultValue);
        }
        stateOwnedProps.clear();
    }
    // 状态一变就重跑样式：这样 `<Style state="hover">` 才能生效。
    // 代价是每次 hover 进出都要遍历一遍规则 —— 规则数量是个位数，
    // 而唯一的替代方案是给每个属性维护"样式来源"栈（复杂度高一个数量级）。
    if (styleSheet) {
        styleSheet->ApplyTo(this);
        InvalidateVisual();
    }
}

void Element::UpdateSourceAll() {
    for (auto& b : bindings_) {
        if (b) b->UpdateSource();
    }
}

Element* Element::FindById(const std::string& targetId) {
    if (targetId.empty()) return nullptr;
    if (id == targetId) return this;
    for (auto& c : ownedChildren) {
        if (!c) continue;
        if (Element* found = c->FindById(targetId)) return found;
    }
    return nullptr;
}

void Element::RefreshTheme() {
    RefreshThemeTokens();
    InvalidateVisual();
    for (auto& c : ownedChildren) {
        if (c) c->RefreshTheme();
    }
}

Element* Element::Root() const {    Element* e = const_cast<Element*>(this);
    while (e->parent) e = e->parent;
    return e;
}

void Element::PushTopLayer() {
    Element* r = Root();
    if (std::find(r->topLayer.begin(), r->topLayer.end(), this) == r->topLayer.end()) {
        r->topLayer.push_back(this);
    }
}

void Element::PopTopLayer() {
    Element* r = Root();
    r->topLayer.erase(std::remove(r->topLayer.begin(), r->topLayer.end(), this), r->topLayer.end());
}

void Element::DismissTopLayers() {
    // Dismiss 内部会 PopTopLayer 修改容器，先拷贝一份
    const std::vector<Element*> snapshot = Root()->topLayer;
    for (Element* e : snapshot) {
        if (e) e->DismissTopLayer();
    }
}

void Element::RenderTopLayers(Painter& p) {
    const std::vector<Element*> snapshot = topLayer;
    for (Element* e : snapshot) {
        if (e) e->RenderTopLayer(p);
    }
}

Element* Element::HitTest(Point p) {    if (!visible || !absBounds.Contains(p)) return nullptr;
    for (auto it = ownedChildren.rbegin(); it != ownedChildren.rend(); ++it) {
        if (Element* hit = (*it)->HitTest(p)) return hit;
    }
    return this;
}

bool Element::OnMouseDown(Point) { return false; }
void Element::OnMouseMove(Point, bool) {}
void Element::OnMouseLeave() {}
void Element::OnMouseUp(Point) {}
bool Element::OnMouseWheel(Point, i32) { return false; }
bool Element::OnRightClick(Point) { return false; }
bool Element::OnRightMouseDown(Point) { return false; }
void Element::OnRightMouseUp(Point) {}
bool Element::WantsHandCursor(Point) const { return false; }

void Element::SetFocused(bool f) {
    if (focused_ == f) return;
    focused_ = f;
    InvalidateVisual();
}

bool Element::OnKeyDown(i32) { return false; }
bool Element::OnChar(u32) { return false; }

Size Element::MeasureOverride(Size) { return Size{}; }
void Element::ArrangeOverride(Size) {}

// XML 属性 → 元对象属性。属性名大小写不敏感，未注册的属性打印警告而不是静默丢弃。
void Element::ApplyAttribute(const std::string& key, const std::string& val) {
    // tooltip / id 这类"所有元素都有、但不是属性系统注册的"走特判。
    // 注册成属性的做法行不通：WP_PROP 是每个类型各注册一份，给 Element 注册的话
    // 子类型要重写一遍才继承得到。
    if (key == "tooltip") {
        tooltip = val;
        return;
    }
    if (!SetPropertyFromText(key, val)) {
        LogInfo("[wp] 未知属性 <%s %s=\"%s\">", GetTypeInfo().name.c_str(), key.c_str(), val.c_str());
    }
}

void Element::OnPropertyChanged(const char* name) {
    const PropertyMeta* p = GetTypeInfo().Find(name);
    const u32 flags = p ? p->flags : 0u;
    // WPF 语义：显式设了 Background 就该画出来（WPF 里 Background=null 才是"不画"）。
    // 本框架的 background 默认值就是主题 CardBg（不透明），所以不能靠 alpha 判断
    // "用户设没设"——必须看元数据里的 explicit 标记。
    //
    // **必须用 IsPropertyExplicit**：ResetToDefaults / RefreshThemeTokens 也会走 setter
    // 给元素设主题默认值，如果无条件置 true，所有未设 background 的容器都会画上
    // CardBg，把父层的深色底盖掉（实测：深色面板整体变白）。
    const PropertyMeta* bg = GetTypeInfo().Find("background");
    if (name && std::strcmp(name, "background") == 0 && bg && IsPropertyExplicit(bg) &&
        background.a > 0.001f) {
        backgroundVisible = true;
    }
    if (flags & Prop_AffectsMeasure) {
        InvalidateMeasure();
    } else if (flags & Prop_AffectsRender) {
        InvalidateVisual();
    }
    // Prop_None：纯数据属性（如 id），不触发重排/重绘

    // 双向绑定回写（内部按属性名过滤，且推送期间会自行跳过）
    const std::string propName = name ? name : "";
    for (auto& b : bindings_) {
        if (b) b->OnTargetChanged(propName);
    }

    // 广播给订阅者（其它绑定 / 宿主监听）
    Object::OnPropertyChanged(name);
}

WP_TYPE_BEGIN(Element, "Element", Object)
    WP_PROP(ti, Element, "id", id, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, Element, "width", width, wp::Value::From(-1.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Element, "height", height, wp::Value::From(-1.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Element, "visible", visible, wp::Value::From(true), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Element, "dragWindow", dragWindowOnPress, wp::Value::From(false), wp::Prop_None);
    // Grid 附加属性：只有元素是 Grid 的直接子元素时才生效（别的容器不读它们）
    WP_PROP(ti, Element, "grid.row", gridRow, wp::Value::From(i32{ 0 }), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Element, "grid.column", gridColumn, wp::Value::From(i32{ 0 }), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Element, "grid.rowSpan", gridRowSpan, wp::Value::From(i32{ 1 }), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Element, "grid.columnSpan", gridColumnSpan, wp::Value::From(i32{ 1 }), wp::Prop_AffectsMeasure);
    WP_PROP(ti, Element, "backgroundVisible", backgroundVisible, wp::Value::From(false), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Element, "background", background, ThemeToken::CardBg, wp::Prop_AffectsRender);
    WP_PROP(ti, Element, "borderWidth", borderWidth, wp::Value::From(0.0f), wp::Prop_AffectsRender);
    WP_PROP_THEME(ti, Element, "borderColor", borderColor, ThemeToken::CardBorder, wp::Prop_AffectsRender);
    WP_PROP(ti, Element, "cornerRadius", cornerRadius, wp::Value::From(8.0f), wp::Prop_AffectsRender);
WP_TYPE_END()

} // namespace wp
