// 值转换器：绑定的源值和目标属性类型不一致时做转换。
//
// 典型用法（参数面板里到处都是）：
//   - 0.5 的浮点 ↔ "50%" 的文本（Percent）
//   - bool ↔ visible（BoolToVisibility）
//   - 枚举序号 ↔ 显示文本
//
// 设计取舍：
//   - **不进 Value 系统**。Converter 是"绑定管线上的一个函数"，不是可序列化的值。
//     把它做成属性只会让 Value 多一个 Kind，而 XML 里也写不出来（没法治）。
//   - **按名字注册**。XML 里只能写 Converter="Percent"，所以需要一个全局注册表。
//     注册发生在静态初始化期（WP_REGISTER_CONVERTER），不依赖任何初始化顺序。
#pragma once

#include "meta/meta.h"

#include <memory>
#include <string>
#include <unordered_map>

namespace wp {

class IValueConverter {
public:
    virtual ~IValueConverter() = default;
    // 源 → 目标。param 是 XML 里 ConverterParameter="..." 的原始文本。
    virtual Value Convert(const Value& v, const Value& param) const = 0;
    // 目标 → 源。默认原样返回（只读展示类转换不需要反向）。
    virtual Value ConvertBack(const Value& v, const Value& param) const {
        (void)v;
        (void)param;
        return Value{};
    }
};

// 全局注册表（进程级，线程不安全——绑定只在 UI 线程跑，加锁没意义）
class ConverterRegistry {
public:
    static ConverterRegistry& Instance();

    void Register(const std::string& name, std::shared_ptr<IValueConverter> conv);
    IValueConverter* Find(const std::string& name) const;

private:
    std::unordered_map<std::string, std::shared_ptr<IValueConverter>> map_;
};

// 注册用宏。放在 .cpp 的匿名命名空间里即可，静态初始化期自动执行。
struct ConverterRegistrar {
    ConverterRegistrar(const char* name, std::shared_ptr<IValueConverter> conv) {
        ConverterRegistry::Instance().Register(name, std::move(conv));
    }
};

#define WP_REGISTER_CONVERTER(NAME, TYPE)                                     \
    namespace {                                                               \
    const ::wp::ConverterRegistrar wp_conv_reg_##__LINE__((NAME),             \
                                                          std::make_shared<TYPE>()); \
    }

// 注册所有内置转换器。显式调用（不依赖静态初始化顺序）。
void RegisterBuiltinConverters();

}  // namespace wp
