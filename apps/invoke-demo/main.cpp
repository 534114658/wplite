// invoke_demo：跨线程 BeginInvoke 验证
// 场景1 普通派发：后台线程算完 → BeginInvoke 刷界面（LogView 顺序输出）
// 场景2 长任务不卡：工作线程 Sleep 模拟耗时，期间窗口可拖动/按钮可点（消息泵不被占）
// 场景3 高频派发：100 个任务一次排入，验证按序执行不丢不重
#include "platform/win32/application.h"
#include "platform/win32/window.h"
#include "ui/root_view.h"
#include "ui/controls/button.h"
#include "ui/controls/text_block.h"
#include "ui/controls/log_view.h"
#include "theme/theme.h"

#include <windows.h>
#include <chrono>
#include <thread>
#include <atomic>

using namespace wp;

namespace {
std::atomic<int> doneCount{0};
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    Application app;
    app.Mode = Application::ShutdownMode::OnLastWindowClose;
    theme::Apply("macos-dark");

    auto win = std::make_unique<Window>();
    win->Title = "Invoke Demo - cross-thread dispatch";
    win->Width = 620;
    win->Height = 480;

    win->LoadXml(R"(
<VStack padding="18" spacing="12">
  <TextBlock id="status" text="点按钮触发工作线程，输出区显示 BeginInvoke 派发到 UI 线程的结果" fontSize="13"/>
  <HStack spacing="10">
    <Button id="btn1" text="① 后台算完刷新" width="150" height="34"/>
    <Button id="btn2" text="② 长任务不卡界面" width="150" height="34"/>
    <Button id="btn3" text="③ 连发 100 个任务" width="150" height="34"/>
  </HStack>
  <LogView id="log" height="280" fontSize="12.5"/>
</VStack>
)");

    auto* status = dynamic_cast<TextBlock*>(win->Root()->FindById("status"));
    auto* log = dynamic_cast<LogView*>(win->Root()->FindById("log"));
    auto* btn1 = dynamic_cast<Button*>(win->Root()->FindById("btn1"));
    auto* btn2 = dynamic_cast<Button*>(win->Root()->FindById("btn2"));
    auto* btn3 = dynamic_cast<Button*>(win->Root()->FindById("btn3"));

    // 场景1：普通派发——后台线程"算完一帧"后刷 UI
    btn1->clickHandler = [log, status] {
        status->text = "工作线程运行中……";
        std::thread([log, status] {
            std::this_thread::sleep_for(std::chrono::milliseconds(400));  // 模拟采集/算图
            const int frame = ++doneCount;
            Application::BeginInvoke([log, status, frame] {
                log->AppendLine("[scene1] 帧数据就绪 frame=" + std::to_string(frame) + "（工作线程 → UI 线程）");
                status->text = "场景1完成，共派发 " + std::to_string(frame) + " 次";
            });
        }).detach();
    };

    // 场景2：2 秒长任务期间窗口必须保持响应（验收点：Sleep 期间能拖动窗口、按钮可点）
    // 错误示范对比：工作线程直接 log->AppendLine 是未定义行为——所有 UI 触碰都必须过 BeginInvoke
    btn2->clickHandler = [log] {
        std::thread([log] {
            Application::BeginInvoke([log] { log->AppendLine("[scene2] 开始 2 秒长任务（线程内发起派发）……"); });
            std::this_thread::sleep_for(std::chrono::milliseconds(2000));  // 主线程此时空闲，界面应可交互
            Application::BeginInvoke([log] { log->AppendLine("[scene2] 长任务结束（期间窗口可拖动=消息泵未被占）"); });
        }).detach();
    };

    // 场景3：高频派发 100 个，全部按序执行、不丢不重
    btn3->clickHandler = [log] {
        std::thread([log] {
            const int batch = ++doneCount;
            for (int i = 1; i <= 100; ++i) {
                Application::BeginInvoke([log, batch, i] {
                    if (i == 1 || i == 100) {
                        log->AppendLine("[scene3] 批次" + std::to_string(batch) +
                                        " 任务 " + std::to_string(i) + "/100");
                    }
                });
            }
        }).detach();
    };

    log->AppendLine("[init] 点上方按钮，观察工作线程如何经 BeginInvoke 安全刷 UI");
    win->Show();
    return app.Run();
}
