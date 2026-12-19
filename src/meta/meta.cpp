#include "meta/meta.h"

#include "theme/theme.h"

#include <algorithm>

#include <cstdlib>

namespace wp {
namespace {

std::string Lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));
    return s;
}

// 全局类型表：key 为小写名
std::unordered_map<std::string, std::unique_ptr<TypeInfo>>& TypeTable() {
    static std::unordered_map<std::string, std::unique_ptr<TypeInfo>> table;
    return table;
}

} // namespace

// ---------------- Value ----------------
Value Value::From(bool v) {
    Value r;
    r.kind_ = Kind::Boolean;
    r.boolean_ = v;
    return r;
}

Value Value::From(i32 v) {
    Value r;
    r.kind_ = Kind::Number;
    r.number_ = v;
    return r;
}

Value Value::From(f32 v) {
    Value r;
    r.kind_ = Kind::Number;
    r.number_ = v;
    return r;
}

Value Value::From(double v) {
    Value r;
    r.kind_ = Kind::Number;
    r.number_ = v;
    return r;
}

Value Value::From(const char* v) {
    Value r;
    r.kind_ = Kind::Text;
    r.text_ = v ? v : "";
    return r;
}

Value Value::From(std::string v) {
    Value r;
    r.kind_ = Kind::Text;
    r.text_ = std::move(v);
    return r;
}

Value Value::From(const Color& c) {
    Value r;
    r.kind_ = Kind::Color;
    r.color_ = c;
    return r;
}

Value Value::From(Object* o) {
    Value r;
    r.kind_ = Kind::Object;
    r.object_ = o;
    return r;
}

const char* Value::KindName() const {
    switch (kind_) {
    case Kind::Boolean: return "bool";
    case Kind::Number: return "number";
    case Kind::Text: return "text";
    case Kind::Color: return "color";
    case Kind::Object: return "object";
    default: return "none";
    }
}

f32 Value::ToFloat(f32 def) const {
    switch (kind_) {
    case Kind::Number: return static_cast<f32>(number_);
    case Kind::Boolean: return boolean_ ? 1.0f : 0.0f;
    case Kind::Text: return std::strtof(text_.c_str(), nullptr);
    default: return def;
    }
}

i32 Value::ToInt(i32 def) const {
    switch (kind_) {
    case Kind::Number: return static_cast<i32>(std::llround(number_));
    case Kind::Boolean: return boolean_ ? 1 : 0;
    case Kind::Text: return static_cast<i32>(std::strtol(text_.c_str(), nullptr, 10));
    default: return def;
    }
}

bool Value::ToBool(bool def) const {
    switch (kind_) {
    case Kind::Boolean: return boolean_;
    case Kind::Number: return number_ != 0.0;
    case Kind::Text: {
        std::string s = Lower(text_);
        if (s == "true" || s == "1" || s == "yes") return true;
        if (s == "false" || s == "0" || s == "no" || s.empty()) return false;
        return def;
    }
    default: return def;
    }
}

std::string Value::ToText() const {
    switch (kind_) {
    case Kind::Number: {
        char buf[64];
        if (number_ == static_cast<double>(static_cast<long long>(number_))) {
            std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(number_));
        } else {
            std::snprintf(buf, sizeof(buf), "%.4g", number_);
        }
        return buf;
    }
    case Kind::Boolean: return boolean_ ? "true" : "false";
    case Kind::Text: return text_;
    case Kind::Color: {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "#%08X", color_.ToArgb());
        return buf;
    }
    default: return {};
    }
}

Color Value::ToColor() const {
    if (kind_ == Kind::Color) return color_;
    if (kind_ == Kind::Text) {
        // 文本颜色支持三写法：#RRGGBB / 令牌名（CardBg，跟随主题）/ 主题色名
        Color c;
        if (theme::TryParseColor(text_, c)) return c;
        return Color::Hex(text_);
    }
    return Color{};
}

Object* Value::ToObject() const { return kind_ == Kind::Object ? object_ : nullptr; }

// ---------------- TypeInfo ----------------
bool TypeInfo::IsA(const TypeInfo& other) const {
    for (const TypeInfo* t = this; t; t = t->base) {
        if (t == &other) return true;
    }
    return false;
}

const PropertyMeta* TypeInfo::Find(const std::string& propName) const {
    const std::string key = Lower(propName);
    for (const TypeInfo* t = this; t; t = t->base) {
        for (const auto& p : t->properties) {
            if (Lower(p->name) == key) return p.get();
        }
    }
    return nullptr;
}

std::vector<const PropertyMeta*> TypeInfo::AllProperties() const {
    std::vector<const PropertyMeta*> out;
    // 基类属性在前，派生类可覆盖同名（XML 解析按 Find 的派生优先规则，这里只做枚举展示）
    std::vector<const TypeInfo*> chain;
    for (const TypeInfo* t = this; t; t = t->base) chain.push_back(t);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        for (const auto& p : (*it)->properties) out.push_back(p.get());
    }
    return out;
}

TypeInfo* RegisterType(const std::string& name, const TypeInfo* base, std::function<Object*()> create) {
    auto& table = TypeTable();
    const std::string key = Lower(name);
    auto it = table.find(key);
    if (it != table.end()) return it->second.get(); // 幂等

    auto ti = std::make_unique<TypeInfo>();
    ti->name = name;
    ti->base = base;
    ti->create = std::move(create);
    TypeInfo* raw = ti.get();
    table.emplace(key, std::move(ti));
    return raw;
}

const TypeInfo* FindType(const std::string& name) {
    auto& table = TypeTable();
    auto it = table.find(Lower(name));
    return it == table.end() ? nullptr : it->second.get();
}

const TypeInfo& Object::StaticType() {
    static TypeInfo* t = []() { return RegisterType("Object", nullptr, nullptr); }();
    return *t;
}

std::vector<const TypeInfo*> AllTypes() {
    std::vector<const TypeInfo*> out;
    for (const auto& kv : TypeTable()) out.push_back(kv.second.get());
    std::sort(out.begin(), out.end(), [](const TypeInfo* a, const TypeInfo* b) { return a->name < b->name; });
    return out;
}

// ---------------- Object ----------------
Value Object::GetProperty(const std::string& name) const {
    const auto& ti = GetTypeInfo();
    const PropertyMeta* p = ti.Find(name);
    if (!p || !p->getter) return Value{};
    return p->getter(this);
}

bool Object::SetProperty(const std::string& name, const Value& v) {
    const auto& ti = GetTypeInfo();
    const PropertyMeta* p = ti.Find(name);
    if (!p || !p->setter) return false;
    // 先标记"显式赋值"再走 setter：setter 会调 OnPropertyChanged，其中可能有
    // "用户设过这个属性吗"的判断（Element::OnPropertyChanged 的 background 就依赖它）。
    // 之前是先 setter 后标记，导致 OnPropertyChanged 期间 IsPropertyExplicit 永远 false。
    if (!IsPropertyExplicit(p)) explicitProps_.push_back(p);
    p->setter(this, v);
    return true;
}

bool Object::SetPropertyFromText(const std::string& name, const std::string& text) {
    const auto& ti = GetTypeInfo();
    const PropertyMeta* p = ti.Find(name);
    if (!p || !p->setter) return false;

    Value v;
    switch (p->defaultValue.GetKind()) {
    case Value::Kind::Boolean: v = Value::From(Value::From(text).ToBool()); break;
    case Value::Kind::Number: v = Value::From(static_cast<f32>(std::strtod(text.c_str(), nullptr))); break;
    case Value::Kind::Color: v = Value::From(Color::Hex(text)); break;
    case Value::Kind::Text:
    default: v = Value::From(text); break;
    }
    if (!IsPropertyExplicit(p)) explicitProps_.push_back(p);
    p->setter(this, v);
    return true;
}

bool Object::IsPropertyExplicit(const PropertyMeta* meta) const {
    return std::find(explicitProps_.begin(), explicitProps_.end(), meta) != explicitProps_.end();
}

void Object::ApplyDefaultValues() {
    for (const PropertyMeta* p : GetTypeInfo().AllProperties()) {
        if (!p->setter) continue;
        // 绑了主题令牌的颜色属性：默认值来自当前主题
        p->setter(this, p->Themed() ? Value::From(theme::Tok(p->token)) : p->defaultValue);
    }
}

void Object::RefreshThemeTokens() {
    for (const PropertyMeta* p : GetTypeInfo().AllProperties()) {
        if (!p->setter || !p->Themed()) continue;
        if (IsPropertyExplicit(p)) continue; // 显式值优先于主题
        p->setter(this, Value::From(theme::Tok(p->token)));
    }
}

u64 Object::SubscribeChanged(ChangedHandler handler) {
    const u64 token = nextHandlerToken_++;
    changedHandlers_.emplace_back(token, std::move(handler));
    return token;
}

void Object::UnsubscribeChanged(u64 token) {
    changedHandlers_.erase(
        std::remove_if(changedHandlers_.begin(), changedHandlers_.end(),
                       [token](const auto& kv) { return kv.first == token; }),
        changedHandlers_.end());
}

void Object::OnPropertyChanged(const char* name) {
    RaiseChanged(name ? std::string(name) : std::string());
}

void Object::RegisterCommand(const std::string& name, std::function<void()> fn) {
    if (name.empty() || !fn) return;
    commands_[name] = std::move(fn);
}

bool Object::InvokeCommand(const std::string& name) {
    const auto it = commands_.find(name);
    if (it == commands_.end() || !it->second) {
        LogInfo("[command] 找不到命令 \"%s\"", name.c_str());
        return false;
    }
    it->second();
    return true;
}

bool Object::HasCommand(const std::string& name) const { return commands_.count(name) != 0; }

void Object::RaiseChanged(const std::string& name) {
    // 复制一份再遍历：回调里可能新增/移除订阅（绑定重解析会走这条路）
    const auto snapshot = changedHandlers_;
    for (const auto& [token, handler] : snapshot) {
        if (handler) handler(name);
    }
}

std::vector<std::pair<std::string, Value>> Object::Snapshot() const {    std::vector<std::pair<std::string, Value>> out;
    for (const PropertyMeta* p : GetTypeInfo().AllProperties()) {
        if (p->getter) out.emplace_back(p->name, p->getter(this));
    }
    return out;
}

} // namespace wp
