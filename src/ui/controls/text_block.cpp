#include "ui/controls/text_block.h"

#include "theme/theme.h"
#include "ui/ui_util.h"

namespace wp {

// 布局宽度只在 Measure 阶段确定，之后不再变。
//
// 曾经的缺陷：Render 里又用 absBounds.w 调了一次 EnsureLayout。当父容器 Arrange 给的宽度
// 与 Measure 时的 available.w 不同（无约束容器、滚动条出现、flex 分配等都会），Render 会
// 用新宽度重建 layout —— 换行数变了、高度暴涨，但 absBounds.h 还是 Measure 时那一份，
// 结果多出来的行被裁掉。表现就是"多行文本只显示第一行"。
//
// 现在：Measure 是唯一建 layout 的地方；Arrange 只在宽度真的变了时重排**并请求父容器
// 重新布局**（高度变了必须让父容器知道，否则还是会被裁）。Render 绝不重建。
void TextBlock::EnsureLayout(f32 maxWidth) {
    const bool nowrap = (textWrapping == "nowrap");
    const bool ellipsis = (textTrimming == "ellipsis");
    if (layout_ && cachedText_ == text && cachedSize_ == fontSize && cachedBold_ == bold &&
        cachedWidth_ == maxWidth && cachedWrapping_ == textWrapping && cachedTrimming_ == textTrimming)
        return;
    // nowrap：传 0（不换行，超宽由父容器裁剪）。
    // ellipsis：必须传有限宽度——DWrite 的 trimming 只在 layout 有 MaxWidth 时生效，
    // 传 0 会变成"不限宽"从而永不触发省略号（实测踩过：文字原样溢出，没有 …）。
    layout_ = ui::MakeText(text, fontSize, bold, nowrap ? 0.0f : maxWidth, ellipsis);
    cachedText_ = text;
    cachedSize_ = fontSize;
    cachedBold_ = bold;
    cachedWidth_ = maxWidth;
    cachedWrapping_ = textWrapping;
    cachedTrimming_ = textTrimming;
}

Size TextBlock::MeasureOverride(Size available) {
    // available.w == 0 = 父容器在探测内容尺寸（Grid 的 Auto 列就是这么测的）。
    // 这时必须按"不限宽"排版来拿自然宽度：直接传 0 会退回 MakeText 的默认宽度，
    // 实测「预览」两个字把 Auto 列撑成了 240px。
    EnsureLayout(available.w > 0.0f ? available.w : 1.0e5f);
    measuredWidth_ = cachedWidth_;
    Size s = layout_ ? layout_->GetSize() : Size{};
    // nowrap / ellipsis 下自然宽度可能超出可用宽度：desiredSize 按可用宽度截住，
    // 否则 HStack 里的固定宽兄弟会被这行"撑破的文本"挤走（WPF 里 TextBlock 也是这么夹的）。
    if ((textWrapping == "nowrap" || textTrimming == "ellipsis") && available.w > 0.0f && s.w > available.w) {
        s.w = available.w;
    }
    return s;
}

void TextBlock::ArrangeOverride(Size finalSize) {
    // 最终宽度和 Measure 时一致（绝大多数情况）：什么都不用做。
    // 不一致（父容器给了不同宽度）：按最终宽度重排。若高度因此变大，必须让父容器知道，
    // 否则它仍按旧高度分配、多出来的行会被裁掉。
    const f32 w = finalSize.w > 0.0f ? finalSize.w : 0.0f;
    if (w == measuredWidth_) return;

    const f32 oldH = layout_ ? layout_->GetSize().h : 0.0f;
    EnsureLayout(w);
    measuredWidth_ = w; // 关键：记下已处理的宽度，下次 Arrange 同宽立即返回 → 不会反复触发
    const f32 newH = layout_ ? layout_->GetSize().h : 0.0f;

    // 只有"变高"才需要父容器重排（变矮的话旧空间仍然够用，重排反而会抖动）
    if (newH > oldH + 0.5f && parent) {
        for (Element* p = parent; p; p = p->parent) p->InvalidateMeasure();
    }
}

void TextBlock::Render(Painter& p) {
    // 防御：`tb->text = "..."` 是普通成员赋值，绕过属性系统、不会触发 InvalidateMeasure。
    // 这里发现内容和缓存不一致（说明有人绕过属性直接改了），补一次重排，并让父容器
    // 下一帧重新算高度 —— 否则父容器仍按旧高度分配，多行文字会被裁成只剩第一行。
    // 重排后 cachedText_ 就同步了，所以只会触发一次，不会无限重绘。
    if (cachedText_ != text || cachedSize_ != fontSize || cachedBold_ != bold ||
        cachedWrapping_ != textWrapping || cachedTrimming_ != textTrimming) {
        EnsureLayout(absBounds.w > 0.0f ? absBounds.w : 0.0f);
        measuredWidth_ = cachedWidth_;
        for (Element* e = parent; e; e = e->parent) e->InvalidateMeasure();
    }

    // 只用 Measure/Arrange 阶段定好的那份 layout。这里绝不按 absBounds.w 重排 —— 一旦在
    // 绘制时换宽度，换行结果就和父容器分配的高度对不上，多出来的行会被裁掉。
    if (!layout_) EnsureLayout(absBounds.w > 0.0f ? absBounds.w : 0.0f); // 从未 Measure 过的兜底
    if (!layout_) return;
    if (LogEnabled("layout") && text.find('\n') != std::string::npos) {
        const Size ls = layout_->GetSize();
        LogInfo("[textblock] box=%.1fx%.1f layout=%.1fx%.1f measuredW=%.1f lines=%d", absBounds.w, absBounds.h, ls.w,
                ls.h, measuredWidth_, static_cast<int>(std::count(text.begin(), text.end(), '\n')) + 1);
    }
    p.DrawText(*layout_, absBounds, foreground, ui::ParseAlign(align), ui::ParseVAlign(valign));
}

WP_TYPE_BEGIN(TextBlock, "TextBlock", Element)
    WP_PROP(ti, TextBlock, "text", text, wp::Value::From(std::string()), wp::Prop_AffectsMeasure);
    WP_PROP(ti, TextBlock, "fontSize", fontSize, wp::Value::From(14.0f), wp::Prop_AffectsMeasure);
    WP_PROP(ti, TextBlock, "bold", bold, wp::Value::From(false), wp::Prop_AffectsMeasure);
    WP_PROP_THEME(ti, TextBlock, "foreground", foreground, ThemeToken::TextPrimary, wp::Prop_AffectsRender);
    WP_PROP(ti, TextBlock, "align", align, wp::Value::From(std::string("left")), wp::Prop_AffectsRender);
    WP_PROP(ti, TextBlock, "valign", valign, wp::Value::From(std::string("top")), wp::Prop_AffectsRender);
    WP_PROP(ti, TextBlock, "textWrapping", textWrapping, wp::Value::From(std::string("wrap")),
            wp::Prop_AffectsMeasure);
    WP_PROP(ti, TextBlock, "textTrimming", textTrimming, wp::Value::From(std::string("none")),
            wp::Prop_AffectsMeasure);
WP_TYPE_END()

} // namespace wp
