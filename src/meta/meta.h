// 元对象层：C++ 无反射，这里是整个框架的地基。
// 设计取向参考 RTTR / Boost.Describe / Qt moc，但只保留框架真正需要的部分：
//   类型名 + 基类链 + 属性表(名字/标志/默认值/读写闭包) + 按名创建实例。
// 注册时机：函数内 static 延迟注册（规避 C++ 静态初始化顺序问题），
// 类型首次被 StaticType() 访问时才建表，之后全局缓存。
#pragma once

#include "core/base.h"
#include "theme/tokens.h"

namespace wp {

struct TypeInfo;
class Object;

// ---------------- 属性值（类型擦除） ----------------
class Value {
public:
    enum class Kind : u8 { None, Boolean, Number, Text, Color, Object };

    Value() = default;
    Value::Kind kind() const { return kind_; }
    bool KindIs(Value::Kind k) const { return kind_ == k; }

    static Value From(bool v);
    static Value From(i32 v);
    static Value From(f32 v);
    static Value From(double v);
    static Value From(const char* v);
    static Value From(std::string v);
    static Value From(std::string_view v) { return From(std::string(v)); }
    static Value From(const Color& c);
    // 对象引用：绑定路径（model.exposure）逐级求值时，中间节点是对象
    static Value From(Object* o);

    Kind GetKind() const { return kind_; }
    bool IsNone() const { return kind_ == Kind::None; }
    const char* KindName() const;

    f32 ToFloat(f32 def = 0.0f) const;
    i32 ToInt(i32 def = 0) const;
    bool ToBool(bool def = false) const;
    std::string ToText() const;
    Color ToColor() const;
    Object* ToObject() const;

    // As<T>：if-constexpr 一个主模板搞定，不再逐个全特化。
    // 原来只对 7 个类型写了全特化，`WP_PROP` 里一旦出现 `Camera*` 这种 Object 派生类指针
    // 就直接链接失败（As<Camera*> 没有定义）。改成 constexpr 分派后，
    // 任何派生类指针都走 static_cast<T>(ToObject())，新增 ViewModel 类型不用回来补特化。
    template <class T>
    T As() const {
        if constexpr (std::is_same_v<T, bool>) {
            return ToBool();
        } else if constexpr (std::is_same_v<T, i32>) {
            return ToInt();
        } else if constexpr (std::is_same_v<T, f32>) {
            return ToFloat();
        } else if constexpr (std::is_same_v<T, double>) {
            return kind_ == Kind::Number ? number_ : static_cast<double>(ToFloat());
        } else if constexpr (std::is_same_v<T, std::string>) {
            return ToText();
        } else if constexpr (std::is_same_v<T, Color>) {
            return ToColor();
        } else if constexpr (std::is_pointer_v<T>) {
            // Object* 及所有派生类指针：底层是同一个句柄
            return static_cast<T>(ToObject());
        } else {
            static_assert(sizeof(T) == 0,
                          "Value::As<T>: 不支持的 T（标量见上面的分支，复杂类型请用 Converter）");
        }
    }

private:
    Kind kind_ = Kind::None;
    double number_ = 0.0;
    bool boolean_ = false;
    std::string text_;
    Color color_{};
    Object* object_ = nullptr;
};

// ---------------- 属性元数据 ----------------

// ---------------- 属性元数据 ----------------
// 标志位决定"改这个属性要重算什么"——WPF 用 metadata flags 做同样的事。
enum PropFlag : u32 {
    Prop_None = 0u,
    Prop_AffectsMeasure = 1u << 0, // 改值 → 布局失效
    Prop_AffectsRender = 1u << 1,  // 改值 → 重绘
    Prop_Inherits = 1u << 2,       // 预留：向子树继承（Foreground 之类）
    Prop_ReadOnly = 1u << 3,       // 只能来自代码，XML 不可写
};

struct PropertyMeta {
    std::string name;
    u32 flags = Prop_None;
    // 颜色属性可绑主题令牌：默认值来自当前主题，主题切换时未显式覆盖的会跟着变
    ThemeToken token = ThemeToken::None;
    Value defaultValue;
    std::function<Value(const Object*)> getter;
    std::function<void(Object*, const Value&)> setter;

    bool Themed() const { return token != ThemeToken::None; }
};

// ---------------- 类型元数据 ----------------
struct TypeInfo {
    std::string name;
    const TypeInfo* base = nullptr;
    std::function<Object*()> create;
    std::vector<std::unique_ptr<PropertyMeta>> properties;

    bool IsA(const TypeInfo& other) const;
    const PropertyMeta* Find(const std::string& propName) const; // 含基类链，名字大小写不敏感
    std::vector<const PropertyMeta*> AllProperties() const;     // 含基类链
};

TypeInfo* RegisterType(const std::string& name, const TypeInfo* base, std::function<Object*()> create);
const TypeInfo* FindType(const std::string& name);
std::vector<const TypeInfo*> AllTypes();

// ---------------- 元对象基类 ----------------
class Object {
public:
    virtual ~Object() = default;

    // 元对象根类型（"Object"），所有元素类型都挂在它下面
    static const TypeInfo& StaticType();

    virtual const TypeInfo& GetTypeInfo() const = 0;

    Value GetProperty(const std::string& name) const;
    bool SetProperty(const std::string& name, const Value& v);
    // XML 用：按属性默认值的 Kind 决定怎么解析字符串
    bool SetPropertyFromText(const std::string& name, const std::string& text);
    // 把元数据里的默认值逐个写回实例（XML 未出现的属性由此保证有正确默认）
    void ApplyDefaultValues();
    std::vector<std::pair<std::string, Value>> Snapshot() const;

    // 该属性是否被显式赋值过（XML 属性 / 代码 SetProperty）——
    // 显式值优先于主题令牌，主题切换时不覆盖它
    bool IsPropertyExplicit(const PropertyMeta* meta) const;
    // 主题切换：只重算"绑了令牌且未被显式覆盖"的颜色属性
    void RefreshThemeTokens();

    // ---- 变更广播（绑定引擎订阅源对象的属性变化）----
    using ChangedHandler = std::function<void(const std::string&)>;
    u64 SubscribeChanged(ChangedHandler handler);
    void UnsubscribeChanged(u64 token);

    // 属性 setter 里调用（WP_PROP 宏已自动调用）；默认只广播，Element 覆写后追加失效传播
    virtual void OnPropertyChanged(const char* name);

    // ---- 命令（绑定模型）----
    // 用名字注册一个无参动作，Button 的 command="Apply" 就能调到它。
    // 不把 std::function 塞进 Value：Value 是"可序列化标量"，函数不是数据。
    // 也不做 ICommand 那样的 CanExecute 双接口：当前没有"按钮该灰掉的动态条件"需求，
    // 真需要时再在 enabled 上接绑定即可（已经支持）。
    void RegisterCommand(const std::string& name, std::function<void()> fn);
    bool InvokeCommand(const std::string& name);
    bool HasCommand(const std::string& name) const;

protected:
    void RaiseChanged(const std::string& name);

private:
    std::vector<const PropertyMeta*> explicitProps_;
    std::vector<std::pair<u64, ChangedHandler>> changedHandlers_;
    std::unordered_map<std::string, std::function<void()>> commands_;
    u64 nextHandlerToken_ = 1;
};

// ---------------- 注册宏 ----------------
// 每个可被 XML 实例化的类型都带这段体
#define WP_OBJECT_BODY(CLASS)                                                     \
public:                                                                           \
    static const wp::TypeInfo& StaticType();                                      \
    const wp::TypeInfo& GetTypeInfo() const override { return StaticType(); }     \
    static wp::Object* CreateNew() { return new CLASS(); }

// 声明一条属性：XML 里的名字、C++ 成员、默认值、失效标志。
// setter 里统一走 OnPropertyChanged(name)，由 Element 决定重算布局还是重绘。
#define WP_PROP(META, CLASS, NAME, MEMBER, DEFVAL, FLAGS)                                              \
    (META)->properties.push_back(std::make_unique<wp::PropertyMeta>(wp::PropertyMeta{                  \
        NAME, (FLAGS), wp::ThemeToken::None, (DEFVAL),                                                 \
        [](const wp::Object* o) { return wp::Value::From(static_cast<const CLASS*>(o)->MEMBER); },      \
        [](wp::Object* o, const wp::Value& v) {                                                        \
            auto* self = static_cast<CLASS*>(o);                                                       \
            self->MEMBER = v.As<std::decay_t<decltype(self->MEMBER)>>();                               \
            self->OnPropertyChanged(NAME);                                                             \
        } }))

// 颜色属性绑主题令牌：默认值来自当前主题，主题切换时自动跟随（除非被显式覆盖）
#define WP_PROP_THEME(META, CLASS, NAME, MEMBER, TOKEN, FLAGS)                                         \
    (META)->properties.push_back(std::make_unique<wp::PropertyMeta>(wp::PropertyMeta{                  \
        NAME, (FLAGS), (TOKEN), wp::Value::From(wp::Color{}),                                          \
        [](const wp::Object* o) { return wp::Value::From(static_cast<const CLASS*>(o)->MEMBER); },      \
        [](wp::Object* o, const wp::Value& v) {                                                        \
            auto* self = static_cast<CLASS*>(o);                                                       \
            self->MEMBER = v.As<std::decay_t<decltype(self->MEMBER)>>();                               \
            self->OnPropertyChanged(NAME);                                                             \
        } }))

#define WP_TYPE_BEGIN(CLASS, LABEL, BASE)                                                              \
    const wp::TypeInfo& CLASS::StaticType() {                                                          \
        static wp::TypeInfo* s_type = []() {                                                           \
            wp::TypeInfo* ti = wp::RegisterType(LABEL, &BASE::StaticType(), &CLASS::CreateNew);        \
            (void)ti;

#define WP_TYPE_END()                                                                                  \
            return ti;                                                                                 \
        }();                                                                                           \
        return *s_type;                                                                                \
    }

} // namespace wp