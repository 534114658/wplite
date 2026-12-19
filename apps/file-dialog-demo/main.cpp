// 文件对话框 + 拖放验证
#include "platform/win32/application.h"
#include "platform/win32/file_dialog.h"
#include "platform/win32/window.h"
#include "ui/controls/button.h"
#include "ui/controls/image_view.h"
#include "ui/controls/text_block.h"
#include "ui/controls/text_box.h"
#include "common/theme_hotkey.h"
#include "ui/element.h"

#include <windows.h>

#include <string>
#include <vector>

namespace {

const char* kXml = R"XML(
<Window title="文件对话框 / 拖放验证" width="720" height="420">
  <VStack padding="24" spacing="14">
    <TextBlock text="① 文件对话框（返回 UTF-8 路径，空串 = 取消）" fontSize="13" bold="true"/>
    <HStack spacing="8">
      <Button id="btnOpen" text="选择文件"/>
      <Button id="btnFolder" text="选择文件夹" ghost="true"/>
      <Button id="btnSave" text="保存路径" ghost="true"/>
      <Button id="btnTick" text="换色" ghost="true"/>
      <Button id="btnDisabled" text="禁用态" enabled="false"/>
      <Button id="btnToggle" text="启用/禁用" ghost="true"/>
    </HStack>

    <TextBlock id="pathLabel" text="（未选择）" fontSize="12" foreground="#6E6E73"/>
    <TextBox id="tb" caption="路径" placeholder="Ctrl+V 粘贴测试"/>

    <Separator/>

    <TextBlock text="② 拖放：把文件或文件夹拖进窗口" fontSize="13" bold="true"/>
    <TextBlock id="dropLabel" text="（尚未拖入）" fontSize="12" foreground="#6E6E73"/>

    <TextBlock text="③ Painter::StrokeRect（overlay 里画框）" fontSize="13" bold="true"/>
    <ImageView id="iv" width="300" height="90" background="#1E1E1E" hintText="#8A8A8A"/>
    <TextBlock text="④ DrawBgra：每帧局部 vector（地址复用）+ 颜色变化，应能实时更新" fontSize="13" bold="true"/>
    <ImageView id="iv2" width="220" height="60" background="#101010" hintText="掩码层测试"/>
  </VStack>
</Window>
)XML";

int gTick = 0;

void SetText(wp::Window& w, const char* id, const std::string& s) {
    if (!w.Content()) return;
    if (auto* tb = dynamic_cast<wp::TextBlock*>(w.Content()->FindById(id))) tb->text = s;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    wp::Application app;

    wp::Window main;
    main.LoadXml(kXml);

    main.OnLayoutLoaded([&main](wp::Element* root) {
        // StrokeRect 验证：在 ImageView 的 overlay 里画几个框（绝对屏幕坐标）
        if (auto* iv = dynamic_cast<wp::ImageView*>(root->FindById("iv"))) {
            iv->drawOverlay = [](wp::Painter& p, const wp::ImageView& v) {
                const wp::Rect& b = v.absBounds;
                p.StrokeRect({ b.x + 12, b.y + 14, 90, 56 }, wp::Color{ 0.85f, 0.20f, 0.20f }, 2.0f);
                p.StrokeRect({ b.x + 120, b.y + 14, 90, 56 }, wp::Color{ 0.15f, 0.55f, 0.95f }, 1.0f);
                p.StrokeRect({ b.x + 228, b.y + 14, 60, 56 }, wp::Color{ 0.20f, 0.70f, 0.35f }, 3.0f);
            };
        }

        if (auto* iv = dynamic_cast<wp::ImageView*>(root->FindById("iv2"))) {
            // 模拟对方第一版写法：overlay 里每帧新建局部 vector（地址会被复用）
            iv->drawOverlay = [](wp::Painter& p, const wp::ImageView& v) {
                static int tick = 0;
                if (gTick) tick = gTick;
                const int W = 60, H = 20;
                std::vector<unsigned char> layer(static_cast<size_t>(W) * H * 4u, 0);
                // 每帧颜色不同：如果缓存画旧内容，颜色就永远不变
                const unsigned char r = static_cast<unsigned char>((tick * 7) % 256);
                const unsigned char g = static_cast<unsigned char>((tick * 11) % 256);
                for (int i = 0; i < W * H; ++i) {
                    layer[i * 4 + 0] = 40;   // B
                    layer[i * 4 + 1] = g;
                    layer[i * 4 + 2] = r;
                    layer[i * 4 + 3] = 255;
                }
                p.DrawBgra(layer.data(), W, H, wp::Rect{ v.absBounds.x + 20, v.absBounds.y + 20, 120, 20 }, 1.0f);
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnTick"))) {
            b->clickHandler = [&main]() {
                gTick += 40;
                if (auto* iv2 = dynamic_cast<wp::ImageView*>(main.Content()->FindById("iv2"))) {
                    iv2->InvalidateVisual();
                }
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnToggle"))) {
            b->clickHandler = [&main]() {
                auto* d = dynamic_cast<wp::Button*>(main.Content()->FindById("btnDisabled"));
                if (d) d->enabled = !d->enabled;
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnOpen"))) {
            b->clickHandler = [&main]() {
                const std::string p = wp::FileDialog::OpenFile(
                    &main, "选择图片", "图片文件|*.jpg;*.jpeg;*.png;*.bmp|所有文件|*.*");
                SetText(main, "pathLabel", p.empty() ? "（用户取消）" : p);
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnFolder"))) {
            b->clickHandler = [&main]() {
                const std::string p = wp::FileDialog::PickFolder(&main, "选择模型目录");
                SetText(main, "pathLabel", p.empty() ? "（用户取消）" : p);
            };
        }

        if (auto* b = dynamic_cast<wp::Button*>(root->FindById("btnSave"))) {
            b->clickHandler = [&main]() {
                const std::string p = wp::FileDialog::SaveFile(&main, "导出结果图",
                                                              "PNG 图片|*.png|JPEG 图片|*.jpg", "result.png");
                SetText(main, "pathLabel", p.empty() ? "（用户取消）" : p);
            };
        }
    });

    // 拖放回调
    main.FilesDropped = [&main](const std::vector<std::string>& paths) {
        std::string s = "拖入 " + std::to_string(paths.size()) + " 项：";
        for (size_t i = 0; i < paths.size() && i < 3; ++i) {
            if (i) s += " | ";
            s += paths[i];
        }
        if (paths.size() > 3) s += " …";
        SetText(main, "dropLabel", s);
    };

    main.Show();
    demo::InstallThemeHotkeyF2(main); // demo 自己的 F2 绑定（库不含快捷键）

    app.MainWindow = &main;
    return app.Run();
}
