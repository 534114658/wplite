// 可观察集合：数据变了通知订阅者，控件据此重新测量/绘制。
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace wp {

// 集合变更的订阅者（控件实现它）。
class CollectionListener {
public:
    virtual ~CollectionListener() = default;
    // 集合内容已变化。实现方自行决定 InvalidateMeasure 还是 InvalidateRender。
    virtual void OnCollectionChanged() = 0;
};

// 可观察字符串列表。
//
// 为什么不做成模板：当前所有列表类控件的项都是"一段文字 + 可选图标"，
// 模板只会让类型擦除的 Value 变复杂，收益为零。真要复杂项，走 XML 的 <Item> 子元素。
//
// 项与图标按下标对应；图标可以比项少（缺的就不画），也可以多（多余的忽略）。
class ObservableList {
public:
    void Subscribe(CollectionListener* l);
    void Unsubscribe(CollectionListener* l);

    const std::vector<std::string>& Items() const { return items_; }
    const std::vector<std::string>& Icons() const { return icons_; }
    std::size_t Count() const { return items_.size(); }
    bool Empty() const { return items_.empty(); }

    // 整体替换（最常见的场景：检测结果刷新）
    void Set(std::vector<std::string> items, std::vector<std::string> icons = {});
    void Add(std::string text, std::string icon = {});
    // 改单行文本并通知（DataGrid 单元格编辑回写路径）。越界返回 false。
    bool SetItem(std::size_t index, std::string text);
    void Clear();

private:
    std::vector<std::string> items_;
    std::vector<std::string> icons_;
    std::vector<CollectionListener*> subs_;

    void Notify();
};

}  // namespace wp
