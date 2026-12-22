// ChatKit 演示：验证本轮补齐的能力。
//   - 无边框窗口（自绘标题栏 / 拖动 / 最小化 / 最大化 / 关闭 / Win11 圆角）
//   - 多行 TextBox（Enter 换行、Ctrl+Enter 提交、maxHeight 内部滚动、只读、密码遮罩）
//   - 变高虚拟化列表 VirtualListView（XML 项模板 + 模板选择器 + 实测高度回写 + 语义锚定 + 滚动条）
//   - Expander / ToggleButton / Border 圆角裁切 / ImageView stretch
//   - WIC 图像解码（base64 data URL）+ 剪贴板图片读取
//   - 长 Tooltip 换行、ContextMenu 分隔线 / 禁用 / 勾选
#include "common/app_args.h"
#include "common/theme_hotkey.h"
#include "core/image_codec.h"
#include "meta/meta.h"
#include "platform/win32/application.h"
#include "platform/win32/window.h"
#include "ui/controls/button.h"
#include "ui/containers/expander.h"
#include "ui/controls/context_menu.h"
#include "ui/controls/image_view.h"
#include "ui/controls/text_block.h"
#include "ui/controls/text_box.h"
#include "ui/controls/toggle_button.h"
#include "ui/controls/virtual_list_view.h"
#include "ui/element.h"

#include <windows.h>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

// ---------------- 数据项（VirtualListView 的项：普通 Object，绑定路径可达） ----------------
class ChatMsg : public wp::Object {
public:
    std::string sender;
    std::string time;
    std::string text;
    wp::i32 kind = 0;   // 0 = 普通文本项；1 = 可展开卡片项（Expander + ToggleButton）
    WP_OBJECT_BODY(ChatMsg)
};
WP_TYPE_BEGIN(ChatMsg, "ChatMsg", wp::Object)
    WP_PROP(ti, ChatMsg, "sender", sender, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, ChatMsg, "time", time, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, ChatMsg, "text", text, wp::Value::From(std::string()), wp::Prop_None);
    WP_PROP(ti, ChatMsg, "kind", kind, wp::Value::From(wp::i32{ 0 }), wp::Prop_None);
WP_TYPE_END()

namespace {

#include "chatkit_demo_layout_xml.h"   // 布局编译期内嵌（CMake 生成）

// 64×64 PNG（渐变 + 白圆），来自 PowerShell System.Drawing 生成后 base64 —— 每次启动都走一遍 WIC 解码
const char* kPngBase64 =
    "iVBORw0KGgoAAAANSUhEUgAAAEAAAABACAYAAACqaXHeAAAAAXNSR0IArs4c6QAAAARnQU1BAACxjwv8YQUAAAAJcEhZcwAADsMAAA7DA"
    "cdvqGQAAANLSURBVHhe5dhXT1RBGMbx96NpLLFEo0aNCgsr1aUtLiy9LiywgBpLLLFEBQSkSG8CUqSDdOlSRVEURVEU5dG5OAkXJobMnD3ZzP8b"
    "/N6LkzkP7UgHdqZvYlfaJnan/caetF/Ym7qBfakb2G/7iQO2HzhoW8ehlHUcTvmOIynfcDR5DceS13A86StOJH3ByaRVnLKu4rT1M85YP8EpcQW"
    "6xBW4JHyEa8IH6BOW4WZZhrvlPTwt7+AVvwTv+CUY4t7CJ+4NfOMW4R+7iIDY1zDGLCAwZh6m6HkERc8hOGoW5qgZhEbOICxyGuGRrxARMYWoi"
    "ClEh08iJnwCseHjiA8bhyVsDIlho7CGjiApdAQpIS9hCxlGasgQ0s1DuGAexEXzIC4FD+BycD+uBPWDZMZfDeoDyYy/FtQLkhl/3dQLkhl/w"
    "/QCJDP+pqkHJDP+1vlukMz42+wAMuPvBHaBZMbfDewEyYy/F9gBkhl/39gBkhn/wNgOkhmfYWwDyYzPDGgFyYzPYgeQGZ/t3wKyJ3472QOf4"
    "/8cZA88T2ric/2bQWriRaYGPs+vGeQIeCXR+Hy/JpCj4JVE4gv8GkGOhFcShS/0bQA5Gl5JBL6IHUAUnvdrv91E4It9noEcEa/Eiy/xqQeJw"
    "G/3kSMqXnypTx3IUfFKPPhyQx2IF8/e9lrGg68w1IJ48ezHRst48FWGpyBePPur0zIefPW5GhAvnv3SahkPvoYdwJHxLB58rXc1iAevjBlax"
    "oOv864C8eLZkqNlPPh670oQL57NWFrGg2/wqgTx4tmGp2U8+EavChAvng2YWsaDb/IsB/HilfVWi3jxzZ5lIBF4tt5qES++xaMMJAKvTNf2"
    "TAS+1aMUJArPpmt7JgLf5l4CEoVXdnt7JArf7l4MEolXdns1E4nvdCsGicYru70aicZ3uRWB1MAru73I1MB3uz0BqYXfutvzJOpr/y98z9l"
    "CkNr4rdP1dhLxyPkfvpcdwF543vVWDXyfvgAkM75fnw+SGT+gzwPJjB9yzQPJjB92fQySGT/imguSGT/qkgOSGT/GDiAzfkKXDZIZP6l7B"
    "JIZP6XLAsmMn3bOAsmMn3HOBMmMn3XOAMmMn3N6CJIZv/D3AH8ADgzjOnvbcKYAAAAASUVORK5CYII=";

const char* kTplText = R"XML(
<Border padding="8" cornerRadius="8" backgroundVisible="true" background="#FFFFFF" borderWidth="1" borderColor="#E4E6EB">
  <VStack spacing="4">
    <HStack spacing="6">
      <TextBlock text="{Binding Path=sender}" fontSize="11" bold="true" foreground="#4F6BED"/>
      <TextBlock text="{Binding Path=time}" fontSize="11" foreground="#9AA0AB"/>
    </HStack>
    <TextBlock text="{Binding Path=text}" fontSize="13"/>
  </VStack>
</Border>
)XML";

const char* kTplCard = R"XML(
<Border padding="8" cornerRadius="8" backgroundVisible="true" background="#FFF8EC" borderWidth="1" borderColor="#EFD9AE">
  <VStack spacing="6">
    <HStack spacing="6">
      <TextBlock text="{Binding Path=sender}" fontSize="11" bold="true" foreground="#B0741B"/>
      <TextBlock text="{Binding Path=time}" fontSize="11" foreground="#9AA0AB"/>
    </HStack>
    <Expander caption="展开详情（展开会撑高本项）" indent="6" spacing="4">
      <TextBlock text="{Binding Path=text}" fontSize="13"/>
    </Expander>
    <ToggleButton text="项内切换按钮（可选标签）"/>
  </VStack>
</Border>
)XML";

void SetText(wp::Element* root, const char* id, const std::string& s) {
    if (!root) return;
    if (auto* tb = dynamic_cast<wp::TextBlock*>(root->FindById(id))) {
        tb->text = s;
        tb->OnPropertyChanged("text");
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    (void)ChatMsg::StaticType();

    // ---------------- 造 3000 条变高消息（虚拟化验证：实例化数应远小于 3000） ----------------
    std::vector<std::unique_ptr<ChatMsg>> msgs;
    const int kCount = 3000;
    for (int i = 0; i < kCount; ++i) {
        auto m = std::make_unique<ChatMsg>();
        m->sender = (i % 2 == 0) ? "助手" : "我";
        char tbuf[32];
        std::snprintf(tbuf, sizeof(tbuf), "%02d:%02d", 9 + (i / 60) % 12, i % 60);
        m->time = tbuf;
        if (i % 11 == 10) {
            m->kind = 1;
            m->text = "带折叠详情的卡片项 #" + std::to_string(i) +
                      "：点『展开详情』会撑高这一项，列表用语义锚定让视口内容保持不动。";
        } else if (i % 7 == 3) {
            m->text = "长消息 #" + std::to_string(i) +
                      "：虚拟化列表只实例化视口 ± cache 的项；这一条文本较长会自动换行，用来制造不同的实测高度。"
                      "再补一些文字让它折成两到三行，确保高度表和锚定逻辑真的在起作用。";
        } else {
            m->text = "消息 #" + std::to_string(i) + "：普通单行文本，高度较小。";
        }
        msgs.push_back(std::move(m));
    }

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    (void)sawLayout;

    wp::Application app;
    wp::Window main;
    main.LoadXml(chatkitdemo::kLayoutXml);
    main.Frameless = true;
    main.CornerRadius = 10.0f;
    main.MinWidth = 720.0f;
    main.MinHeight = 480.0f;

    // 浮层菜单（topLayer），放窗口外存活
    wp::ContextMenu menu;

    main.OnLayoutLoaded([&](wp::Element* root) {
        // ---- 虚拟化列表：数据源 + 模板选择器 ----
        if (auto* vlist = dynamic_cast<wp::VirtualListView*>(root->FindById("vlist"))) {
            vlist->itemTemplate = kTplText;
            vlist->itemTemplateSelector = [&msgs](size_t i, wp::Object*) -> std::string {
                if (i >= msgs.size()) return {};
                return msgs[i]->kind == 1 ? std::string(kTplCard) : std::string(kTplText);
            };
            vlist->itemCount = [&msgs]() -> size_t { return msgs.size(); };
            vlist->itemAt = [&msgs](size_t i) -> wp::Object* {
                return i < msgs.size() ? msgs[i].get() : nullptr;
            };
        }

        // ---- 图像：base64 → WIC 解码 → 两个 ImageView（圆角裁切 / uniform） ----
        wp::ImageData img;
        if (wp::DecodeImageBase64(kPngBase64, img)) {
            if (auto* av = dynamic_cast<wp::ImageView*>(root->FindById("avatar"))) {
                av->SetPixels(img.bgra, img.width, img.height);
            }
            if (auto* pv = dynamic_cast<wp::ImageView*>(root->FindById("preview"))) {
                pv->SetPixels(img.bgra, img.width, img.height);
            }
            SetText(root, "imgInfo", "WIC 解码：64×64 PNG（base64）→ BGRA 上屏");
        } else {
            SetText(root, "imgInfo", "图像解码失败");
        }
        // 剪贴板图片（若剪贴板里有图，顺手试一下 CF_DIB/CF_DIBV5 路径）
        wp::ImageData clip;
        if (wp::ClipboardGetImage(clip)) {
            wp::LogInfo("[chatkit] 剪贴板图片：%ux%u BGRA 读取成功", clip.width, clip.height);
        }

        // ---- 自绘标题栏按钮 ----
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnMin"))) {
            b->clickHandler = [&main]() { main.Minimize(); };
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnMax"))) {
            b->clickHandler = [&main]() { main.Maximize(); };
        }
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnClose"))) {
            b->clickHandler = [&main]() { main.Close(); };
        }

        // ---- 左栏：ToggleButton / Expander 回调 ----
        if (auto* tg = dynamic_cast<wp::ToggleButton*>(root->FindById("tgThink"))) {
            tg->onToggled = [root](bool on) {
                SetText(root, "status", on ? "深度思考：开（ToggleButton checked）" : "深度思考：关");
            };
        }
        if (auto* ex = dynamic_cast<wp::Expander*>(root->FindById("expToolbar"))) {
            ex->onToggle = [root](bool open) {
                SetText(root, "status", open ? "折叠区：展开（布局重排，折行重算）" : "折叠区：收起");
            };
        }

        // ---- 发送（按钮 / 输入框 Ctrl+Enter） ----
        auto doSend = [&msgs, root, &main]() {
            auto* input = dynamic_cast<wp::TextBox*>(root->FindById("input"));
            auto* vlist = dynamic_cast<wp::VirtualListView*>(root->FindById("vlist"));
            if (!input || !vlist) return;
            std::string t = input->text;
            auto isSpace = [](char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; };
            while (!t.empty() && isSpace(t.back())) t.pop_back();
            size_t b = 0;
            while (b < t.size() && isSpace(t[b])) ++b;
            t = t.substr(b);
            if (t.empty()) {
                SetText(root, "status", "（空消息不发送）");
                return;
            }
            auto m = std::make_unique<ChatMsg>();
            m->sender = "我";
            m->time = "现在";
            m->text = t;
            m->kind = 0;
            msgs.push_back(std::move(m));
            // 清空输入（先改 text 再通知：高度回落、绑定同步）
            input->text.clear();
            input->OnPropertyChanged("text");
            input->InvalidateVisual();
            vlist->NotifyItemsChanged();      // 追加：锚点不动（视口停留在原来的位置）
            vlist->ScrollToBottom();          // 聊天场景主动滚到底
            char buf[128];
            std::snprintf(buf, sizeof(buf), "已发送 · 共 %zu 条 · 实例化 %zu 项（虚拟化）", msgs.size(),
                          vlist->RealizedCount());
            SetText(root, "status", buf);
            wp::LogInfo("[chatkit] %s", buf);
            // 点「发送」按钮会把焦点转到按钮上（输入框失焦 → 显示占位提示、没有光标）。
            // 聊天输入框的常规语义：发完焦点回到输入框，可以接着打字（Ctrl+Enter 路径本来就还在输入框）。
            main.RequestFocus(input);
        };
        if (auto* btn = dynamic_cast<wp::Button*>(root->FindById("btnSend"))) btn->clickHandler = doSend;
        if (auto* input = dynamic_cast<wp::TextBox*>(root->FindById("input"))) input->onSubmit = doSend;

        // ---- 右键菜单演示（这里用左键按钮触发；菜单能力：分隔线 / 禁用 / 勾选） ----
        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnMenu"))) {
            b->clickHandler = [root, &menu]() {
                menu.items = {
                    { "复制", true, false, false },
                    { "禁用项（不可点）", false, false, false },
                    { "已勾选项", true, false, true },
                    { "", true, true, false },   // 分隔线
                    { "删除会话" },
                };
                menu.onSelect = [root, &menu](wp::i32 idx) {
                    if (idx >= 0 && static_cast<size_t>(idx) < menu.items.size()) {
                        SetText(root, "status", "菜单选择：" + menu.items[static_cast<size_t>(idx)].text);
                    }
                };
                menu.Show(root, wp::Point{ root->absBounds.x + 420.0f, root->absBounds.y + 260.0f });
            };
        }
    });

    main.Show();
    demo::InstallThemeHotkeyF2(main);   // demo 自己的 F2 换主题（库不含快捷键）
    if (!options.theme.empty()) app.SetTheme(options.theme);

    app.MainWindow = &main;
    return app.Run();
}
