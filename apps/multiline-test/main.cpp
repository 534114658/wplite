// GroupBox::captionInline 对照 + HStack flex 语义验证
#include "platform/win32/application.h"
#include "platform/win32/window.h"
#include "ui/controls/button.h"
#include "ui/controls/text_block.h"
#include "ui/controls/text_box.h"
#include "ui/element.h"

#include <windows.h>

namespace {

const char* kXml = R"XML(
<Window title="GroupBox captionInline 对照" width="860" height="700">
  <HStack padding="16" spacing="16">

    <VStack width="400">
      <TextBlock text="A. captionInline=false（默认，原来）" fontSize="12" bold="true"/>
      <GroupBox caption="模型" padding="8" spacing="4">
        <TextBlock text="模型目录（含 Infer_Config.bin）" fontSize="12.5"/>
        <HStack spacing="6">
          <TextBox width="272" height="28" placeholder="选择或拖入模型目录"/>
          <Button text="选择模型" width="88" height="28"/>
        </HStack>
      </GroupBox>
      <GroupBox caption="图片" padding="8" spacing="4">
        <TextBlock text="图片来源" fontSize="12.5"/>
        <HStack spacing="6">
          <TextBox width="272" height="28" placeholder="选择图片"/>
          <Button text="浏览" width="88" height="28"/>
        </HStack>
      </GroupBox>
    </VStack>

    <VStack width="400">
      <TextBlock text="B. captionInline=true（标题压在边框上）" fontSize="12" bold="true"/>
      <GroupBox caption="模型" captionInline="true" padding="8" spacing="4">
        <TextBlock text="模型目录（含 Infer_Config.bin）" fontSize="12.5"/>
        <HStack spacing="6">
          <TextBox width="272" height="28" placeholder="选择或拖入模型目录"/>
          <Button text="选择模型" width="88" height="28"/>
        </HStack>
      </GroupBox>
      <GroupBox caption="图片" captionInline="true" padding="8" spacing="4">
        <TextBlock text="图片来源" fontSize="12.5"/>
        <HStack spacing="6">
          <TextBox width="272" height="28" placeholder="选择图片"/>
          <Button text="浏览" width="88" height="28"/>
        </HStack>
      </GroupBox>
    </VStack>

  </HStack>
</Window>
)XML";

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    wp::Application app;
    wp::Window main;
    main.LoadXml(kXml);
    main.Show();
    app.MainWindow = &main;
    return app.Run();
}
