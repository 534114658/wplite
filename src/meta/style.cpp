#include "meta/style.h"

#include "core/base.h"
#include "ui/element.h"

#include <algorithm>

namespace wp {

bool StyleRule::Matches(const Element* el) const {
    if (!el) return false;
    if (!targetType.empty()) {
        // 按类型名精确匹配。不做基类匹配（targetType="Element" 会命中一切，
        // 那是个陷阱：用户写 Element 想要"所有元素"，但也会把容器一起匹配上）。
        if (el->GetTypeInfo().name != targetType) return false;
    }
    // 伪类：规则写了 state 时，元素当前状态必须一致
    if (!state.empty() && el->visualState != state) return false;
    // classes：全部命中才算匹配。当前 XML 侧还没有 class 属性，
    // 留空时等于"不限制"；等 class 机制进来再补 element->classes。
    for (const auto& c : classes) {
        (void)c;
        return false;  // 有 class 要求但元素还没 class 机制 → 不匹配（宁可不动，不要乱动）
    }
    return true;
}

void StyleSheet::Add(StyleRule rule) { rules_.push_back(std::move(rule)); }

void StyleSheet::ApplyTo(Element* el) const {
    if (!el) return;
    // 两遍：先应用不带 state 的通用规则，再应用命中当前状态的 ——
    // 后写的覆盖先写的，于是伪类自然赢过通用规则（和 CSS 的优先级直觉一致）。
    for (int pass = 0; pass < 2; ++pass) {
    for (const auto& rule : rules_) {
        if (pass == 0 ? !rule.state.empty() : rule.state.empty()) continue;
        if (!rule.Matches(el)) continue;
        for (const auto& s : rule.setters) {
            const PropertyMeta* p = el->GetTypeInfo().Find(s.property);
            if (!p || !p->setter) {
                LogInfo("[style] %s 没有可设置属性 \"%s\"", el->GetTypeInfo().name.c_str(), s.property.c_str());
                continue;
            }
            // 优先级：Local 永远赢。XML 里显式写了这个属性，样式就不碰它。
            // 这是"用户在元素上写了什么就该以他为准"的硬约束 —— 样式是批量默认，
            // 不是覆盖用户意图的东西。
            if (el->IsPropertyExplicit(p)) continue;
            // Transition：这条规则给该属性声明了过渡时长，就走插值而不是直接赋值。
            // TODO(P8+)：Animation 级将来插在这一行之前（Animation > Style，低于 Local）
            f32 dur = 0.0f;
            for (const auto& tr : rule.transitions) {
                if (tr.property == s.property) { dur = tr.durationMs; break; }
            }
            if (!rule.state.empty()) el->stateOwnedProps.push_back(p);
            if (dur > 1.0f && p->defaultValue.KindIs(wp::Value::Kind::Color)) {
                Color target{};
                if (theme::TryParseColor(s.value, target)) {
                    el->AnimateColor(p, target, dur);
                    continue;
                }
            }
            el->SetPropertyFromText(s.property, s.value);
        }
    }
    }
}

void StyleSheet::ApplyToTree(Element* root, const std::shared_ptr<const StyleSheet>& self) const {
    if (!root) return;
    if (self) root->styleSheet = self;
    ApplyTo(root);
    for (auto& c : root->ownedChildren) {
        if (c) ApplyToTree(c.get(), self);
    }
}

}  // namespace wp
