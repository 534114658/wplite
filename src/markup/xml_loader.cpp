#include "markup/xml_loader.h"

#include "core/base.h"
#include "meta/binding.h"
#include "theme/theme.h"

#include <fstream>
#include <iterator>

namespace wp {

std::unique_ptr<Element> XmlLoader::Build(const XmlNode& node, std::string& error, StyleSheet* styles) {
    const TypeInfo* ti = FindType(node.name);
    if (!ti) {
        error = "第 " + std::to_string(node.line) + " 行：未知元素类型 <" + node.name + ">";
        return nullptr;
    }
    if (!ti->create) {
        error = "第 " + std::to_string(node.line) + " 行：类型 " + node.name + " 不可实例化";
        return nullptr;
    }

    Object* created = ti->create();
    auto* el = dynamic_cast<Element*>(created);
    if (!el) {
        delete created;
        error = "第 " + std::to_string(node.line) + " 行：类型 " + node.name + " 不是 Element";
        return nullptr;
    }

    el->ApplyDefaultValues();
    for (const auto& kv : node.attrs) {
        // theme 已在 LoadFromSource 里于实例化之前应用过（它决定控件默认取哪套配色），
        // 不是元素属性，这里跳过，否则会被报成"未知属性"。
        if (kv.first == "theme") continue;

        // {Binding Path=xxx, Mode=TwoWay} 不是字面值：转成绑定表达式挂到该属性上。
        // 此时 DataContext 通常还没设，真正的解析推迟到宿主 SetDataContext()。
        if (BindingExpression::IsBindingText(kv.second)) {
            BindingExpression::Spec spec;
            if (BindingExpression::Parse(kv.second, spec)) {
                const PropertyMeta* prop = el->GetTypeInfo().Find(kv.first);
                if (prop && prop->setter) {
                    el->AddBinding(std::make_unique<BindingExpression>(el, prop, spec.path, spec.mode, spec.trigger,
                                                                      spec.converter, spec.converterParam));
                } else {
                    LogInfo("[binding] 第 %d 行：%s 没有可绑定属性 \"%s\"", node.line, node.name.c_str(),
                            kv.first.c_str());
                }
                continue;
            }
            LogInfo("[binding] 第 %d 行：绑定语法错误 \"%s\"", node.line, kv.second.c_str());
        }
        el->ApplyAttribute(kv.first, kv.second);
    }
    for (const auto& childNode : node.children) {
        // <Style> 不是元素，收进样式表；不进 ownedChildren（不进布局/命中/渲染）。
        // 这是唯一一个"看起来像元素但不是元素"的节点 —— 多一个都不行，
        // 每加一个就要在 loader / 布局 / 命中测试里各开一次特例。
        if (childNode->name == "Style" && styles) {
            StyleRule rule;
            // 属性白名单。理由：`state` 那一行漏掉过一次，整个 `<Style state="hover">` 静默
            // 退化成"恒生效的通用规则"，不报错、不告警，只在特定组合下暴露（P6 那条 hover
            // 规则的值恰好和通用规则相同，于是谁都没发现）。漏一个属性就悄悄换一种语义，
            // 这类 bug 的排查成本极高 —— 所以这里宁可报错，也不静默忽略。
            static const char* const kStyleAttrs[] = { "targetType", "state", "class" };
            for (const auto& kv : childNode->attrs) {
                bool known = false;
                for (const char* a : kStyleAttrs) {
                    if (kv.first == a) { known = true; break; }
                }
                if (!known) {
                    error = "第 " + std::to_string(childNode->line) + " 行：<Style> 不认识的属性 \"" + kv.first +
                            "\"（只允许 targetType / state / class）";
                    delete el;
                    return nullptr;
                }
            }
            for (const auto& kv : childNode->attrs) {
                if (kv.first == "targetType") rule.targetType = kv.second;
                else if (kv.first == "state") rule.state = kv.second;
                else if (kv.first == "class") {
                    // class="primary secondary" → 两条要求
                    size_t i = 0;
                    while (i < kv.second.size()) {
                        const size_t sp = kv.second.find(' ', i);
                        const std::string one =
                            kv.second.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
                        if (!one.empty()) rule.classes.push_back(one);
                        if (sp == std::string::npos) break;
                        i = sp + 1;
                    }
                }
            }
            for (const auto& setterNode : childNode->children) {
                if (setterNode->name == "Transition") continue;  // 下面单独处理
                if (setterNode->name != "Setter") {
                    error = "第 " + std::to_string(setterNode->line) + " 行：<Style> 下只允许 <Setter> 和 <Transition>";
                    delete el;
                    return nullptr;
                }
                StyleSetter s;
                static const char* const kSetterAttrs[] = { "property", "value" };
                for (const auto& kv : setterNode->attrs) {
                    bool known = false;
                    for (const char* a : kSetterAttrs) {
                        if (kv.first == a) { known = true; break; }
                    }
                    if (!known) {
                        error = "第 " + std::to_string(setterNode->line) + " 行：<Setter> 不认识的属性 \"" +
                                kv.first + "\"（只允许 property / value）";
                        delete el;
                        return nullptr;
                    }
                    if (kv.first == "property") s.property = kv.second;
                    else s.value = kv.second;
                }
                if (s.property.empty()) {
                    error = "第 " + std::to_string(setterNode->line) + " 行：<Setter> 缺少 property";
                    delete el;
                    return nullptr;
                }
                rule.setters.push_back(std::move(s));
            }
            // <Transition property="background" duration="200"/>
            for (const auto& trNode : childNode->children) {
                if (trNode->name != "Transition") continue;
                static const char* const kTransitionAttrs[] = { "property", "duration" };
                for (const auto& kv : trNode->attrs) {
                    bool known = false;
                    for (const char* a : kTransitionAttrs) {
                        if (kv.first == a) { known = true; break; }
                    }
                    if (!known) {
                        error = "第 " + std::to_string(trNode->line) + " 行：<Transition> 不认识的属性 \"" +
                                kv.first + "\"（只允许 property / duration）";
                        delete el;
                        return nullptr;
                    }
                }
                const auto* pr = trNode->Attr("property");
                if (!pr || pr->empty()) {
                    error = "第 " + std::to_string(trNode->line) + " 行：<Transition> 需要 property";
                    delete el;
                    return nullptr;
                }
                StyleRule::Transition tr;
                tr.property = *pr;
                if (const auto* d = trNode->Attr("duration")) {
                    try {
                        tr.durationMs = std::stof(*d);
                    } catch (...) {
                        error = "第 " + std::to_string(trNode->line) + " 行：duration 不是合法数字 \"" + *d + "\"";
                        delete el;
                        return nullptr;
                    }
                }
                rule.transitions.push_back(std::move(tr));
            }
            LogInfo("[style] 规则 targetType=\"%s\" setters=%d", rule.targetType.c_str(),
                    static_cast<int>(rule.setters.size()));
            styles->Add(std::move(rule));
            continue;
        }
        auto child = Build(*childNode, error, styles);
        if (!child) {
            delete el;
            return nullptr;
        }
        el->Add(child.release());
    }

    return std::unique_ptr<Element>(el);
}

std::unique_ptr<Element> XmlLoader::LoadFromSource(const std::string& source, std::string& error) {
    if (source.empty()) {
        error = "XML 内容为空";
        return nullptr;
    }
    XmlDocument doc = ParseXml(source);
    if (!doc.ok()) {
        error = "第 " + std::to_string(doc.errorLine) + " 行：" + doc.error;
        return nullptr;
    }
    // 根节点的 theme 属性决定这一份界面用哪套配色（须在实例化之前生效，
    // 否则控件会先按旧主题拿到默认值）
    if (const auto* th = doc.root->Attr("theme")) {
        if (!theme::Apply(*th)) {
            LogInfo("[wp] 未知主题 \"%s\"，回退到 %s", th->c_str(), theme::DefaultName());
        }
    }
    auto styles = std::make_shared<StyleSheet>();
    auto root = Build(*doc.root, error, styles.get());
    if (!root) return nullptr;

    // 样式在整棵树建完之后统一应用：
    //   - 此时每个元素的 XML 显式属性已经写好了，IsPropertyExplicit 能正确判断
    //     "这条属性用户自己写了没有"，样式就只填那些没写的（Local 优先）
    //   - 一次性遍历比"边建边走"简单得多，也不用担心父元素样式影响子元素测量
    if (styles->Count() > 0) {
        LogInfo("[style] 应用 %d 条规则", static_cast<int>(styles->Count()));
        // 把 shared_ptr 挂到每个元素上：SetVisualState 靠它重新应用伪类规则
        styles->ApplyToTree(root.get(), styles);
    }
    return root;
}

std::unique_ptr<Element> XmlLoader::LoadFile(const std::string& path, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = "无法打开文件：" + path;
        return nullptr;
    }
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (src.empty()) {
        error = "文件为空：" + path;
        return nullptr;
    }
    return LoadFromSource(src, error);
}

} // namespace wp