#include "meta/binding.h"

#include "core/base.h"

#include <algorithm>

namespace wp {

namespace {

std::string Trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string Lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));
    return s;
}

// "Camera.Exposure" → {"Camera", "Exposure"}。空段丢弃（"a..b" 当 "a.b"）。
std::vector<std::string> SplitPath(const std::string& path) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i <= path.size()) {
        const size_t dot = path.find('.', i);
        const std::string seg = Trim(path.substr(i, dot == std::string::npos ? std::string::npos : dot - i));
        if (!seg.empty()) out.push_back(seg);
        if (dot == std::string::npos) break;
        i = dot + 1;
    }
    return out;
}

}  // namespace

bool BindingExpression::IsBindingText(const std::string& text) {
    return text.size() > 2 && text.front() == '{' && text.back() == '}';
}

bool BindingExpression::Parse(const std::string& text, Spec& out) {
    if (!IsBindingText(text)) return false;
    std::string body = Trim(text.substr(1, text.size() - 2));
    if (body.compare(0, 7, "Binding") != 0) return false;
    body = Trim(body.substr(7));

    out = Spec{};

    size_t i = 0;
    while (i < body.size()) {
        const size_t next = body.find(',', i);
        const std::string part = Trim(body.substr(i, next == std::string::npos ? std::string::npos : next - i));
        i = (next == std::string::npos) ? body.size() : next + 1;
        if (part.empty()) continue;

        const size_t eq = part.find('=');
        if (eq == std::string::npos) {
            out.path = part;  // 裸值 = 路径简写：{Binding Exposure}
            continue;
        }
        const std::string key = Lower(Trim(part.substr(0, eq)));
        const std::string val = Trim(part.substr(eq + 1));
        if (key == "path") {
            out.path = val;
        } else if (key == "mode") {
            const std::string m = Lower(val);
            if (m == "twoway") out.mode = BindingMode::TwoWay;
            else if (m == "onetime") out.mode = BindingMode::OneTime;
            else out.mode = BindingMode::OneWay;
        } else if (key == "converter") {
            out.converter = val;
        } else if (key == "converterparameter") {
            out.converterParam = val;
        } else if (key == "updatesourcetrigger") {
            const std::string t = Lower(val);
            if (t == "lostfocus") out.trigger = UpdateSourceTrigger::LostFocus;
            else if (t == "explicit") out.trigger = UpdateSourceTrigger::Explicit;
            else out.trigger = UpdateSourceTrigger::PropertyChanged;
        }
        // 未识别的关键字（Converter 等）静默忽略：解析层不负责校验语义，
        // 否则加一个关键字就要改两处。
    }
    return !out.path.empty();
}

bool BindingExpression::Parse(const std::string& text, std::string& outPath, BindingMode& outMode) {
    Spec s;
    if (!Parse(text, s)) return false;
    outPath = s.path;
    outMode = s.mode;
    return true;
}

BindingExpression::BindingExpression(Object* target, const PropertyMeta* targetProp, std::string path,
                                     BindingMode mode, UpdateSourceTrigger trigger, std::string converter,
                                     std::string converterParam)
    : target_(target),
      targetProp_(targetProp),
      path_(std::move(path)),
      mode_(mode),
      trigger_(trigger),
      converterName_(std::move(converter)),
      converterParam_(std::move(converterParam)) {
    segments_ = SplitPath(path_);
    if (!converterName_.empty()) {
        converter_ = ConverterRegistry::Instance().Find(converterName_);
        if (!converter_) {
            LogInfo("[binding] 未注册的 Converter \"%s\"（路径 %s），按原值直通", converterName_.c_str(),
                    path_.c_str());
        }
    }
}

BindingExpression::~BindingExpression() { Release(); }

void BindingExpression::Release() {
    for (auto& l : links_) {
        if (l.obj && l.token != 0) l.obj->UnsubscribeChanged(l.token);
    }
    links_.clear();
}

void BindingExpression::ReleaseFrom(size_t segmentIndex) {
    if (segmentIndex >= links_.size()) return;
    for (size_t i = segmentIndex; i < links_.size(); ++i) {
        if (links_[i].obj && links_[i].token != 0) links_[i].obj->UnsubscribeChanged(links_[i].token);
    }
    links_.resize(segmentIndex);
}

void BindingExpression::SetDataContext(Object* dataContext) {
    if (dataContext_ == dataContext && !links_.empty()) return;
    dataContext_ = dataContext;
    Resolve();
}

void BindingExpression::Resolve() {
    Release();
    if (!dataContext_ || segments_.empty() || !target_ || !targetProp_) return;
    // OneTime 也要订阅（否则中间段换了会失效），只是不推值 —— 见下面 PushToTarget 的判断
    SubscribeFrom(0, dataContext_);
    PushToTarget();
}

void BindingExpression::SubscribeFrom(size_t segmentIndex, Object* obj) {
    if (!obj || segmentIndex >= segments_.size()) return;
    ReleaseFrom(segmentIndex);
    if (links_.size() < segmentIndex) links_.resize(segmentIndex);

    Object* cur = obj;
    for (size_t i = segmentIndex; i < segments_.size() && cur; ++i) {
        const std::string segName = segments_[i];
        const bool isLast = (i + 1 == segments_.size());

        // 属性必须存在，否则整条路径断开（后面的段无从谈起）
        if (!cur->GetTypeInfo().Find(segName)) {
            LogInfo("[binding] 路径 \"%s\" 在第 %d 段 \"%s\" 断开（目标属性 %s）", path_.c_str(),
                    static_cast<int>(i), segName.c_str(), targetProp_->name.c_str());
            return;
        }

        Link link;
        link.obj = cur;
        if (mode_ != BindingMode::OneTime || !isLast) {
            // 中间段无论如何都要订阅（否则 `${A}.B` 里 A 换了 B 就失效）；
            // OneTime 只省掉最后一段的推送订阅。
            const size_t idx = i;
            link.token = cur->SubscribeChanged([this, idx, segName](const std::string& changed) {
                if (pushing_) return;
                if (!changed.empty() && Lower(changed) != Lower(segName)) return;

                if (idx + 1 == segments_.size()) {
                    // 终值变了：直接推
                    PushToTarget();
                    return;
                }
                // 中间段变了：它指向的对象可能整体换掉，后续订阅必须迁移到新对象上
                Object* next = nullptr;
                if (auto* o = links_.size() > idx ? links_[idx].obj : nullptr) {
                    next = o->GetProperty(segName).ToObject();
                }
                SubscribeFrom(idx + 1, next);
                PushToTarget();
            });
        }
        links_.push_back(link);

        if (!isLast) {
            cur = cur->GetProperty(segName).ToObject();
            if (!cur) {
                LogInfo("[binding] 路径 \"%s\" 第 %d 段 \"%s\" 为 null，后续段未订阅", path_.c_str(),
                        static_cast<int>(i), segName.c_str());
                return;
            }
        }
    }
}

Object* BindingExpression::Walk(size_t count) const {
    Object* cur = dataContext_;
    for (size_t i = 0; i < count && cur && i < segments_.size(); ++i) {
        cur = cur->GetProperty(segments_[i]).ToObject();
    }
    return cur;
}

Object* BindingExpression::FinalParent() const {
    if (segments_.empty()) return nullptr;
    return Walk(segments_.size() - 1);
}

void BindingExpression::PushToTarget() {
    if (!target_ || !targetProp_ || !targetProp_->setter) return;
    Object* parent = FinalParent();
    if (!parent) return;
    Value v = parent->GetProperty(segments_.back());
    if (v.IsNone()) return;
    if (converter_) v = converter_->Convert(v, Value::From(converterParam_));
    pushing_ = true;
    targetProp_->setter(target_, v);
    pushing_ = false;
}

void BindingExpression::WriteBack(const Value& in) {
    Object* parent = FinalParent();
    if (!parent || in.IsNone()) return;
    // 反向转换：目标值 → 源值类型。没有 converter 时原样写回。
    Value v = in;
    if (converter_) {
        v = converter_->ConvertBack(v, Value::From(converterParam_));
        if (v.IsNone()) return;  // converter 明确表示"不写回"
    }
    // SetProperty 会触发源的变更广播 → 回调里 pushing_ 仍然为 true，回环被切断
    pushing_ = true;
    parent->SetProperty(segments_.back(), v);
    pushing_ = false;
}

void BindingExpression::OnTargetChanged(const std::string& propertyName) {
    if (pushing_) return;  // 源推下来的，别回写
    if (mode_ != BindingMode::TwoWay) return;
    if (!target_ || !targetProp_ || !targetProp_->getter) return;
    if (Lower(propertyName) != Lower(targetProp_->name)) return;
    // 时机不到就先不写：LostFocus 等失焦、Explicit 等代码显式调用
    if (trigger_ != UpdateSourceTrigger::PropertyChanged) return;
    WriteBack(targetProp_->getter(target_));
}

void BindingExpression::UpdateSource() {
    if (mode_ != BindingMode::TwoWay) return;
    if (!target_ || !targetProp_ || !targetProp_->getter) return;
    WriteBack(targetProp_->getter(target_));
}

}  // namespace wp
