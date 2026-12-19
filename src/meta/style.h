// 样式系统：按类型/伪类匹配，成批设置属性。
//
// 优先级链（高 → 低）：
//   Local   XML 属性 / 代码 SetProperty        ← 永远赢，样式改不动
//   Style   <Style targetType="Button">…       ← 本文件
//   Theme   语义令牌解析出的颜色
//   Default 元数据里的默认值
//
// 为什么不抄 WPF 的四级（Animation 插在 Style 之上）：当前没有动画系统。
// 等 P8 加 Transition 时再在这一层插一级，链的位置已经留好了（见 Apply 的注释）。
#pragma once

#include "meta/meta.h"

#include <memory>
#include <string>
#include <vector>

namespace wp {

// 前置声明：style.h 只需要指针，完整定义在 ui/element.h。
// 不在这里 include 它 —— Element 已经间接依赖 meta，反向 include 会成环。
class Element;

// 一条设置：property 名 + 值。值用字符串存（和 XML 一致），应用时按属性的 Kind 解析 ——
// 这样 `<Style>` 和直接写 XML 属性的解析路径完全一样，不会出现"样式里能写 0.5、
// XML 里必须写 0.5f"这种不一致。
struct StyleSetter {
    std::string property;
    std::string value;
};

// 一条规则。classes 是预留：`<Style targetType="Button" classes="primary">`
// 只匹配 XML 里写了 class="primary" 的按钮。当前只有类型匹配是完整实现的。
struct StyleRule {
    std::string targetType;              // 空 = 匹配所有元素
    // 伪类：空 = 不限制；"hover" / "pressed" / "disabled" / "focused"
    // 对应 Element::visualState，由控件在状态变化时设置。
    std::string state;
    std::vector<std::string> classes;    // 预留：全部命中才算匹配
    std::vector<StyleSetter> setters;
    // 过渡：某属性变化时插值而不是瞬变。
    // 插在优先级链里 Style 之上、Local 之下 —— 用户显式写的值仍然立刻生效，
    // 只有"样式/主题推动的变化"才有过渡。
    struct Transition {
        std::string property;
        f32 durationMs = 160.0f;
    };
    std::vector<Transition> transitions;

    // 该元素是否命中这条规则
    bool Matches(const Element* el) const;
};

// 一个样式表（通常是 Window 下所有 <Style> 的集合）
class StyleSheet {
public:
    void Add(StyleRule rule);
    // 把命中 el 的规则按顺序应用。已被显式赋值的属性跳过（Local 优先）。
    void ApplyTo(Element* el) const;
    // 同一元素上，state 规则优先于非 state 规则（相当于 CSS 伪类更具体）。
    // 实现上就是按"先通用后具体"的顺序应用，具体的后写覆盖前面的。
    // 递归应用整棵树
    // self 用来挂到每个元素上（供 SetVisualState 重新应用）。
    // 传 nullptr 时只应用不挂载（一次性上样式，之后状态变化不再响应）。
    void ApplyToTree(Element* root, const std::shared_ptr<const StyleSheet>& self = nullptr) const;
    // 调试：有多少条规则
    size_t Count() const { return rules_.size(); }

private:
    std::vector<StyleRule> rules_;
};

}  // namespace wp
