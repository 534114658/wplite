// 数据绑定：把元素属性接到一个数据源（DataContext / ViewModel）的属性上。
//
// 设计约束（与依赖属性优先级链对齐）：
//   - 绑定推送的值**不**记入显式值，所以主题切换照样能改它（WPF 里绑定级也低于本地值，
//     但高于样式，这里简化成"绑定只覆盖 Default 级"）。
//   - 目标属性被本地 SetProperty 覆盖时，绑定仍然存在但会被本地值压住 —— 实际表现是
//     下一次源变更会重新夺回控制权。要彻底解绑用 Element::ClearBindings()。
//
// 路径支持（2026-12-09 起）：
//   单级   Path=exposure
//   多级   Path=Camera.Exposure     ← 逐段求值 + 逐段订阅
//   多级路径的**中间段也是订阅的**：`Camera` 被整个换掉时，后续段的订阅会迁移到新对象上。
//   不做这件事的话，`model.Camera = otherCamera` 之后绑定就永远停在旧对象上（静默失效）。
#pragma once

#include "meta/converter.h"
#include "meta/meta.h"

#include <memory>
#include <string>
#include <vector>

namespace wp {

enum class BindingMode : u8 {
    OneWay,  // 源 → 目标
    TwoWay,  // 双向（目标被用户交互改动时回写源）
    OneTime, // 只在建立时同步一次
};

// 目标 → 源的时机。决定"控件交互后什么时候回写 ViewModel"。
enum class UpdateSourceTrigger : u8 {
    PropertyChanged, // 每次目标属性一变就回写（滑块、勾选框的默认行为）
    LostFocus,       // 失焦才回写（文本框的默认行为，避免每敲一个字符就重跑算法）
    Explicit,        // 只能由代码 UpdateSource() 触发
};

class BindingExpression {
public:
    BindingExpression(Object* target, const PropertyMeta* targetProp, std::string path, BindingMode mode,
                      UpdateSourceTrigger trigger = UpdateSourceTrigger::PropertyChanged,
                      std::string converter = {}, std::string converterParam = {});

    ~BindingExpression();
    BindingExpression(const BindingExpression&) = delete;
    BindingExpression& operator=(const BindingExpression&) = delete;

    // 数据上下文变化：重建源订阅并首次同步
    void SetDataContext(Object* dataContext);
    // 目标属性被改动（TwoWay 时回写源）
    void OnTargetChanged(const std::string& propertyName);
    // 立即回写（UpdateSourceTrigger=Explicit 时由代码调用；LostFocus 时由失焦事件调用）
    void UpdateSource();

    const std::string& Path() const { return path_; }
    BindingMode Mode() const { return mode_; }
    UpdateSourceTrigger Trigger() const { return trigger_; }
    bool IsBound() const { return !links_.empty() && FinalParent() != nullptr; }

    // XML 里 "{Binding Path=Exposure, Mode=TwoWay, UpdateSourceTrigger=LostFocus}" → 解析
    struct Spec {
        std::string converter;       // Converter="Percent"
        std::string converterParam;  // ConverterParameter="1"
        std::string path;
        BindingMode mode = BindingMode::OneWay;
        UpdateSourceTrigger trigger = UpdateSourceTrigger::PropertyChanged;
    };
    static bool Parse(const std::string& text, Spec& out);
    // 兼容旧签名
    static bool Parse(const std::string& text, std::string& outPath, BindingMode& outMode);
    static bool IsBindingText(const std::string& text);

private:
    void Resolve();
    void Release();
    void ReleaseFrom(size_t segmentIndex);
    // 从第 segmentIndex 段开始，以 obj 为持有者重新订阅后续所有段
    void SubscribeFrom(size_t segmentIndex, Object* obj);
    // 沿路径走 count 段，返回第 count 段之后的持有者对象（count=0 返回 dataContext_）
    Object* Walk(size_t count) const;
    // 最后一段的父对象（回写、取值都用它）
    Object* FinalParent() const;
    void PushToTarget();
    void WriteBack(const Value& v);

    Object* target_ = nullptr;
    const PropertyMeta* targetProp_ = nullptr;
    std::string path_;
    BindingMode mode_ = BindingMode::OneWay;
    UpdateSourceTrigger trigger_ = UpdateSourceTrigger::PropertyChanged;

    Object* dataContext_ = nullptr;

    std::vector<std::string> segments_;      // 路径分段
    struct Link {
        Object* obj = nullptr;               // 这段的持有者
        u64 token = 0;                       // 变更订阅句柄
    };
    std::vector<Link> links_;                // links_[i] 监听 segments_[i]

    // ---- 值转换 ----
    std::string converterName_;
    std::string converterParam_;
    const IValueConverter* converter_ = nullptr;  // 注册表里的实例，生命周期 = 进程

    bool pushing_ = false;                   // 正在"源 → 目标"推送，抑制反向回写形成回环
};

}  // namespace wp
