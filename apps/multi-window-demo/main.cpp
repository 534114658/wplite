// 多窗口 / 模态对话框验证程序。
//
// 这个 demo 的目的不是展示控件，而是验证 API 形态：
//   wp::Window 对象可以 new/栈分配多个实例
//   Show() 非模态、ShowDialog(owner) 模态阻塞、Close() 触发 Closing 可取消
//   Application::Run() 在最后一个窗口关闭后返回
//
// 对应 C# WPF：
//   var main = new MainWindow(); main.Show();
//   var dlg = new DialogWindow { Owner = main }; dlg.ShowDialog();
#include "platform/win32/application.h"
#include "platform/win32/window.h"
#include "common/theme_hotkey.h"
#include "ui/controls/button.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"

#include <windows.h>

#include <memory>
#include <string>

namespace {

const char* kMainXml = R"XML(
<Window title="多窗口示例" width="480" height="360">
  <VStack padding="24" spacing="14">
    <TextBlock text="多窗口 / 模态对话框" fontSize="18" bold="true"/>
    <TextBlock text="① 点按钮打开模态窗口，主窗口会被禁用" fontSize="12" foreground="#86868B"/>
    <TextBlock text="② 关掉对话框后主窗口恢复可交互" fontSize="12" foreground="#86868B"/>
    <Separator/>
    <Button id="btnDialog" text="打开模态对话框"/>
    <Button id="btnSecond" text="再开一个独立窗口（非模态）"/>
    <TextBlock id="status" text="等待操作…" fontSize="12"/>
  </VStack>
</Window>
)XML";

const char* kDialogXml = R"XML(
<Window title="模态对话框" width="400" height="220">
  <VStack padding="24" spacing="14">
    <TextBlock text="这是一个模态窗口" fontSize="16" bold="true"/>
    <TextBlock text="Owner 指向主窗口，打开期间主窗口被禁用。" fontSize="12" foreground="#86868B"/>
    <Separator/>
    <HStack spacing="10">
      <Button id="btnOk" text="确定"/>
      <Button id="btnCancel" text="取消"/>
    </HStack>
  </VStack>
</Window>
)XML";

void SetStatus(wp::Window& w, const std::string& text) {
    if (!w.Content()) return;
    if (auto* tb = dynamic_cast<wp::TextBlock*>(w.Content()->FindById("status"))) {
        tb->text = text;
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    wp::Application app;

    wp::Window main;
    main.LoadXml(kMainXml);

    // 布局每次（重新）加载后触发 —— 热重载会重建树，必须在这里重新挂事件
    main.OnLayoutLoaded([&main](wp::Element* root) {
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnDialog"))) {
            b->clickHandler = [&main]() {
                // 模态：栈上创建，ShowDialog 阻塞到关闭
                wp::Window dlg;
                dlg.LoadXml(kDialogXml);
                dlg.Owner = &main;
                demo::InstallThemeHotkeyF2(dlg); // 模态窗口也要挂（F2 只到有焦点的窗口）
                dlg.DialogResult = false;

                // 注意：LoadXml 已建树，Content() 现在可用（WPF InitializeComponent 语义）
                if (auto* ok = dynamic_cast<wp::Button*>(dlg.Content()->FindById("btnOk"))) {
                    ok->clickHandler = [&dlg]() {
                        dlg.DialogResult = true;
                        dlg.Close();
                    };
                }
                if (auto* cancel = dynamic_cast<wp::Button*>(dlg.Content()->FindById("btnCancel"))) {
                    cancel->clickHandler = [&dlg]() {
                        dlg.DialogResult = false;
                        dlg.Close();
                    };
                }

                const bool ok = dlg.ShowDialog(&main);
                SetStatus(main, ok ? "对话框返回：确定" : "对话框返回：取消");
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnSecond"))) {
            b->clickHandler = [&main]() {
                // 非模态：必须堆分配（Show 立即返回，栈对象会立刻析构）
                auto* second = new wp::Window();
                second->LoadXml(kDialogXml);
                second->Title = "独立窗口";
                second->Owner = &main;
                second->Closed = [second]() { delete second; };
                second->Show();
                demo::InstallThemeHotkeyF2(*second); // demo 自己的 F2 绑定（库不含快捷键）
                SetStatus(main, "已打开一个独立窗口");
            };
        }
    });

    main.Show();
    demo::InstallThemeHotkeyF2(main);

    app.MainWindow = &main;
    // WPF 默认：最后一个窗口关闭才退出
    app.Mode = wp::Application::ShutdownMode::OnLastWindowClose;

    return app.Run();
}
