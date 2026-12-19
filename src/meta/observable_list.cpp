#include "meta/observable_list.h"

#include <algorithm>
#include <utility>

namespace wp {

void ObservableList::Subscribe(CollectionListener* l) {
    if (!l) return;
    if (std::find(subs_.begin(), subs_.end(), l) == subs_.end()) subs_.push_back(l);
}

void ObservableList::Unsubscribe(CollectionListener* l) {
    subs_.erase(std::remove(subs_.begin(), subs_.end(), l), subs_.end());
}

void ObservableList::Set(std::vector<std::string> items, std::vector<std::string> icons) {
    items_ = std::move(items);
    icons_ = std::move(icons);
    Notify();
}

    void ObservableList::Add(std::string text, std::string icon) {
        items_.push_back(std::move(text));
        icons_.push_back(std::move(icon));
        Notify();
    }

    bool ObservableList::SetItem(std::size_t index, std::string text) {
        if (index >= items_.size()) return false;
        if (items_[index] == text) return true;  // 没变就别惊动订阅者
        items_[index] = std::move(text);
        Notify();
        return true;
    }

void ObservableList::Clear() {
    items_.clear();
    icons_.clear();
    Notify();
}

void ObservableList::Notify() {
    // 拷贝一份再通知：回调里可能改订阅关系（比如控件重布局时又订阅了别的集合），
    // 直接遍历原容器会在中途失效。
    const std::vector<CollectionListener*> snapshot = subs_;
    for (auto* l : snapshot) {
        if (l) l->OnCollectionChanged();
    }
}

}  // namespace wp
