// WpfLite 公共头：调用方 `#include "wplite/wplite.h"` 即可拿到常用 API。
//
// 最小示例（对应 C# WPF 的 App.xaml.cs + MainWindow.xaml.cs）：
//
//   #include "wplite/wplite.h"
//
//   int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
//       wp::Application app;
//
//       wp::Window main;
//       main.LoadXml(R"XML(<Window title="Hello" width="400" height="300">
//                             <VStack padding="20"><TextBlock text="你好"/></VStack>
//                           </Window>)XML");
//       main.OnLayoutLoaded([](wp::Element* root) { /* FindById 挂事件 */ });
//       main.Show();
//
//       app.MainWindow = &main;
//       return app.Run();          // 最后一个窗口关闭后返回
//   }
#pragma once

// ---- 基础 ----
#include "core/base.h"

// ---- 元对象与绑定 ----
#include "meta/binding.h"
#include "meta/meta.h"

// ---- 元素树 ----
#include "ui/element.h"
#include "ui/root_view.h"
#include "ui/register_builtin.h"

// ---- 主题 ----
#include "theme/theme.h"

// ---- 布局标记 ----
#include "markup/minixml.h"
#include "markup/xml_loader.h"

// ---- 容器 ----
#include "ui/containers/group_box.h"
#include "ui/containers/hstack.h"
#include "ui/containers/scroll_viewer.h"
#include "ui/containers/vstack.h"

// ---- 控件 ----
#include "ui/controls/button.h"
#include "ui/controls/check_box.h"
#include "ui/controls/combo_box.h"
#include "ui/controls/context_menu.h"
#include "ui/controls/image_view.h"
#include "ui/controls/point_cloud_view.h"
#include "ui/controls/list_box.h"
#include "ui/controls/radio_group.h"
#include "ui/controls/separator.h"
#include "ui/controls/slider.h"
#include "ui/controls/text_block.h"
#include "ui/controls/text_box.h"
#include "ui/controls/log_view.h"

// ---- OS 窗口与应用（WPF 语义）----
#include "platform/win32/application.h"
#include "platform/win32/file_dialog.h"
#include "platform/win32/message_box.h"
#include "platform/win32/window.h"
