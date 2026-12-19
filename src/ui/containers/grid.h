// 网格布局：行列定义 + Auto/固定/星号三种尺寸 + 跨行跨列。
//
// 行列定义用字符串属性，不用 <Grid.RowDefinitions> 子元素：
//   rows="Auto,*,24"     cols="120,1.5*,*"
// 理由：RowDefinition 那种"不是视觉子元素的特殊子节点"要在 XML loader 里开特例
// （不能进 ownedChildren、不能参与命中测试、不能渲染），维护成本远大于写一行字符串。
// 与 DataGrid 的 colWidths="90,*,110" 语义一致，用户不用记两套。
//
// 子元素用附加属性定位（定义在 Element 上，见 element.h）：
//   <TextBox grid.row="1" grid.column="0" grid.columnSpan="2"/>
#pragma once

#include "ui/element.h"

#include <string>
#include <vector>

namespace wp {

class Grid : public Element {
public:
    std::string rows = "*";   // 默认单行
    std::string cols = "*";   // 默认单列
    f32 spacing = 0.0f;       // 行列间距（两个方向共用）
    f32 padding = 0.0f;

    void Render(Painter& p) override;

    // 线框调试：true 时画行列分隔线（定位布局问题时非常有用）
    bool showLines = false;

    WP_OBJECT_BODY(Grid)

protected:
    Size MeasureOverride(Size available) override;
    void ArrangeOverride(Size finalSize) override;

private:
    // 一段尺寸的定义
    struct Track {
        enum class Kind { Auto, Fixed, Star } kind = Kind::Star;
        f32 value = 1.0f;   // Fixed = 像素；Star = 权重
    };

    static std::vector<Track> ParseTracks(const std::string& spec);
    // 第 index 条轨道在窗口方向上的起点（含 spacing）
    static f32 TrackOffset(const std::vector<f32>& sizes, f32 spacing, i32 index, f32 origin);
    // 第 index 条轨道跨 span 条后的总长度（含内部 spacing）
    static f32 TrackSpan(const std::vector<f32>& sizes, f32 spacing, i32 index, i32 span);

    // 解析+缓存（rows/cols 只在字符串变化时重算）
    void EnsureTracks() const;

    mutable std::vector<Track> rowTracks_;
    mutable std::vector<Track> colTracks_;
    mutable std::string rowsFrom_;
    mutable std::string colsFrom_;

    // 测量阶段算出的实际尺寸，Arrange 阶段复用
    mutable std::vector<f32> rowSizes_;
    mutable std::vector<f32> colSizes_;
};

}  // namespace wp
