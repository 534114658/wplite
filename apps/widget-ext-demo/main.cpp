// 控件扩展验证：横向 ListBox / 文字按钮 ghost+selected / LogView 选中复制。
#include "platform/win32/application.h"
#include "platform/win32/message_box.h"
#include "platform/win32/window.h"
#include "ui/controls/button.h"
#include "ui/controls/date_picker.h"
#include "ui/controls/list_box.h"
#include "ui/controls/log_view.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"

#include <windows.h>

#include <string>

namespace {

const char* kXml = R"XML(
<Window title="控件扩展验证" width="760" height="880">
  <VStack padding="20" spacing="12">
    <TextBlock text="① 横向 ListBox（orientation=horizontal）" fontSize="13" bold="true"/>
    <ListBox id="navH" orientation="horizontal"
             itemHeight="34" spacing="6" padding="0"><Item text="① 设置频率"/><Item text="② 配置 NVIDIA"/><Item text="③ 重启"/></ListBox>

    <TextBlock text="② 文字按钮 ghost / selected（顶部 tab 效果）" fontSize="13" bold="true"/>
    <HStack spacing="6">
      <Button id="tab0" text="设置频率" ghost="true" selected="true"/>
      <Button id="tab1" text="配置 NVIDIA" ghost="true"/>
      <Button id="tab2" text="重启" ghost="true"/>
    </HStack>

    <TextBlock text="③ TextBlock valign（与旁边的按钮垂直对齐）" fontSize="13" bold="true"/>
    <HStack spacing="12">
      <Button text="设置 GPU 时钟频率" width="210" height="38"/>
      <TextBlock text="valign=center ← 应居中" fontSize="12.5" valign="center" foreground="#6E6E73"/>
      <TextBlock text="valign=top（默认）" fontSize="12.5" foreground="#AEAEB2"/>
      <TextBlock text="valign=bottom" fontSize="12.5" valign="bottom" foreground="#AEAEB2"/>
    </HStack>

    <TextBlock text="④ DatePicker：点击弹出日历浮层（今天描边 / 选中填充 / ‹ › 换月）" fontSize="13" bold="true"/>
    <HStack spacing="12">
      <DatePicker id="dpStart" caption="开始日期" value="2026-12-13" width="260"/>
      <DatePicker id="dpEnd" caption="结束日期" width="260"/>
      <TextBlock id="dpInfo" text="未选择" fontSize="12" valign="center" foreground="#6E6E73"/>
    </HStack>

    <TextBlock text="⑤ LogView：多行只读 + 鼠标拖选 + Ctrl+C 复制" fontSize="13" bold="true"/>
    <LogView id="log" width="720" height="180"/>

    <HStack spacing="8">
      <Button id="btnAppend" text="追加 5 行日志"/>
      <Button id="btnSelectAll" text="全选" ghost="true"/>
      <Button id="btnCopy" text="复制选区" ghost="true"/>
      <Button id="btnInfo" text="Info 提示" ghost="true"/>
      <Button id="btnConfirm" text="Confirm 确认" ghost="true"/>
    </HStack>
    <TextBlock text="⑥ background 渲染（任意容器/文本都能设底色）+ textWrapping / textTrimming" fontSize="13" bold="true"/>
    <VStack background="#0A0A0C" padding="12" spacing="8">
      <HStack spacing="8">
        <TextBlock text="内层 HStack 未设 background —— 必须透出深黑（画白就是 regression）" fontSize="12" foreground="#FFFFFF"/>
      </HStack>
      <TextBlock text="36,616" fontSize="44" bold="true" foreground="#FFFFFF" textWrapping="nowrap" width="180"/>
      <TextBlock background="#1C1C21" height="1"/>
      <TextBlock text="↑ 上面这条 1px 线是 TextBlock background，不是 Separator" fontSize="11" foreground="#8E8E93"/>
      <TextBlock text="134,366,755 元（宽 150，ellipsis）" fontSize="12" width="150" textTrimming="ellipsis" foreground="#E5E5EA"/>
      <TextBlock text="134,366,755 元（宽 150，nowrap 硬裁）" fontSize="12" width="150" textWrapping="nowrap" foreground="#8E8E93"/>
    </VStack>

    <TextBlock id="status" text="在日志区拖选，然后点复制（或 Ctrl+C）" fontSize="12" foreground="#6E6E73"/>
  </VStack>
</Window>
)XML";

// 模拟 nvidia-smi 的输出片段，验证等宽对齐 + 中文混排
const char* kSampleLog[] = {
    "==============NVSMI LOG==============",
    "Driver Version      : 610.88",
    "Attached GPUs       : 1",
    "GPU 00000000:01:00.0",
    "    Supported Clocks",
    "        Memory      : 8501 MHz",
    "            Graphics: 3105 MHz   <- 最高配对",
    "        Memory      : 8101 MHz",
    "            Graphics: 3105 MHz",
    "中文混排测试：显存 8501 / 核心 3105，配对共 12 组",
};

void SetStatus(wp::Window& w, const std::string& s) {
    if (!w.Content()) return;
    if (auto* tb = dynamic_cast<wp::TextBlock*>(w.Content()->FindById("status"))) tb->text = s;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    wp::Application app;

    wp::Window main;
    main.LoadXml(kXml);

    main.OnLayoutLoaded([&main](wp::Element* root) {
        auto* log = dynamic_cast<wp::LogView*>(root->FindById("log"));
        if (!log) return;

        log->Clear();
        for (const char* line : kSampleLog) log->AppendLine(line);


        // 横向 ListBox 的选中回调
        if (auto* nav = dynamic_cast<wp::ListBox*>(root->FindById("navH"))) {
            nav->onSelectionChanged = [&main](int i) {
                SetStatus(main, "横向 ListBox 选中第 " + std::to_string(i) + " 项");
            };
        }

        // 三个 ghost 文字按钮互斥选中（模拟 tab）
        const char* tabIds[] = { "tab0", "tab1", "tab2" };
        for (int i = 0; i < 3; ++i) {
            if (auto* b = dynamic_cast<wp::Button*>(root->FindById(tabIds[i]))) {
                b->clickHandler = [&main, root, tabIds, i]() {
                    for (int j = 0; j < 3; ++j) {
                        if (auto* t = dynamic_cast<wp::Button*>(root->FindById(tabIds[j]))) t->selected = (j == i);
                    }
                    main.Content()->InvalidateVisual();
                    SetStatus(main, std::string("文字按钮 tab 切到：") + tabIds[i]);
                };
            }
        }

        // DatePicker：选日期 → 状态栏 + 日志（含联动：结束日期自动 ≥ 开始日期不校验，只记录）
        auto setDateInfo = [root](const char* which, const std::string& d) {
            if (auto* info = dynamic_cast<wp::TextBlock*>(root->FindById("dpInfo"))) {
                info->text = std::string(which) + " = " + d;
            }
        };
        if (auto* dp = dynamic_cast<wp::DatePicker*>(root->FindById("dpStart"))) {
            dp->onDateChanged = [setDateInfo](const std::string& d) { setDateInfo("开始", d); };
        }
        if (auto* dp = dynamic_cast<wp::DatePicker*>(root->FindById("dpEnd"))) {
            dp->onDateChanged = [setDateInfo](const std::string& d) { setDateInfo("结束", d); };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnAppend"))) {
            b->clickHandler = [&main, log]() {
                static int n = 0;
                for (int k = 0; k < 5; ++k) {
                    log->AppendLine("[" + std::to_string(++n) + "] 执行步骤：nvidia-smi -ac 8501,3105");
                }
                SetStatus(main, "已追加 5 行，自动滚到底部");
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnSelectAll"))) {
            b->clickHandler = [&main, log]() {
                log->SelectAll();
                SetStatus(main, "已全选，共 " + std::to_string(log->SelectedText().size()) + " 字节");
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnCopy"))) {
            b->clickHandler = [&main, log]() {
                const bool ok = log->CopySelection();
                SetStatus(main, ok ? "已复制到剪贴板" : "没有选区可复制");
            };
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnInfo"))) {
            b->clickHandler = [&main]() {
                wp::MsgBox::Info(&main, "提示", "持久模式已开启。");
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnConfirm"))) {
            b->clickHandler = [&main]() {
                const bool yes = wp::MsgBox::Confirm(
                    &main, "确认", "将把 GPU 核心频率锁定到 3105 MHz，确定继续吗？\n\n"
                                   "该操作会修改驱动持久模式，重启后失效。");
                SetStatus(main, yes ? "Confirm 返回：是" : "Confirm 返回：否 / 关闭");
            };
        }
    });

    main.Show();

    app.MainWindow = &main;
    return app.Run();
}
