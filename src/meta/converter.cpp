#include "meta/converter.h"

#include "core/base.h"

#include <cstdio>
#include <cstdlib>

namespace wp {

ConverterRegistry& ConverterRegistry::Instance() {
    static ConverterRegistry inst;
    return inst;
}

void ConverterRegistry::Register(const std::string& name, std::shared_ptr<IValueConverter> conv) {
    if (name.empty() || !conv) return;
    map_[name] = std::move(conv);
}

IValueConverter* ConverterRegistry::Find(const std::string& name) const {
    const auto it = map_.find(name);
    return it == map_.end() ? nullptr : it->second.get();
}

namespace {

// ---------------------------------------------------------------------------
// 内置转换器
// ---------------------------------------------------------------------------

// 浮点 ↔ 百分比文本。0.5 ↔ "50%"，2 ↔ "200%"。
// decimals 由 ConverterParameter 给（默认 0）：ConverterParameter="1" → "50.0%"
class PercentConverter : public IValueConverter {
public:
    Value Convert(const Value& v, const Value& param) const override {
        const int decimals = param.IsNone() ? 0 : param.ToInt(0);
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.*f%%", decimals, static_cast<double>(v.ToFloat() * 100.0f));
        return Value::From(std::string(buf));
    }
    Value ConvertBack(const Value& v, const Value&) const override {
        // 反向要容忍 "50%" / "50" / " 50 % "：先剥掉 % 再解析
        std::string s = v.ToText();
        const size_t pct = s.find('%');
        if (pct != std::string::npos) s = s.substr(0, pct);
        const auto a = s.find_first_not_of(" \t");
        const auto b = s.find_last_not_of(" \t");
        if (a == std::string::npos) return Value{};
        s = s.substr(a, b - a + 1);
        return Value::From(std::strtof(s.c_str(), nullptr) / 100.0f);
    }
};

// bool → 可见性。ConverterParameter="invert" 时反过来。
class BoolToVisibilityConverter : public IValueConverter {
public:
    Value Convert(const Value& v, const Value& param) const override {
        bool vis = v.ToBool();
        if (!param.IsNone() && param.ToText() == "invert") vis = !vis;
        return Value::From(vis);
    }
    Value ConvertBack(const Value& v, const Value& param) const override {
        return Convert(v, param);  // 对称
    }
};

// 取反（bool）。给"启用=不禁用"这类反向控件用。
class InvertConverter : public IValueConverter {
public:
    Value Convert(const Value& v, const Value&) const override { return Value::From(!v.ToBool()); }
    Value ConvertBack(const Value& v, const Value&) const override { return Value::From(!v.ToBool()); }
};

// 数值缩放：目标 = 源 * 参数（参数默认 1）。给"内部用弧度、界面用角度"这类场景。
class ScaleConverter : public IValueConverter {
public:
    Value Convert(const Value& v, const Value& param) const override {
        const f32 k = param.IsNone() ? 1.0f : param.ToFloat(1.0f);
        return Value::From(v.ToFloat() * k);
    }
    Value ConvertBack(const Value& v, const Value& param) const override {
        const f32 k = param.IsNone() ? 1.0f : param.ToFloat(1.0f);
        if (k == 0.0f) return Value{};
        return Value::From(v.ToFloat() / k);
    }
};

}  // namespace

// 显式注册入口：不依赖静态初始化顺序（mml 的静态初始化顺序在跨编译单元时不可靠）。
// Element 的写法是 RegisterBuiltinTypes()，这里保持一致。
void RegisterBuiltinConverters() {
    auto& r = ConverterRegistry::Instance();
    if (r.Find("Percent")) return;  // 幂等
    r.Register("Percent", std::make_shared<PercentConverter>());
    r.Register("BoolToVisibility", std::make_shared<BoolToVisibilityConverter>());
    r.Register("Invert", std::make_shared<InvertConverter>());
    r.Register("Scale", std::make_shared<ScaleConverter>());
}

}  // namespace wp
