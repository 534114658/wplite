cmake_minimum_required(VERSION 3.20)
project(WpfLite VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(MSVC)
  add_compile_options(/utf-8 /permissive- /W4 /wd4100 /MP)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# 示例程序开关：把本仓库作为子目录引入（如 wplite_opencv）时可设 OFF，只建库
option(WPLITE_BUILD_DEMOS "构建示例程序" ON)

# ============================================================
# wplite：框架本体（零第三方依赖，纯 Direct2D/DirectWrite + Win32）
# ============================================================
set(WPLITE_SOURCES
  src/core/base.cpp
  src/core/geom3d.cpp
  src/core/svg_path.cpp
  src/core/image_codec.cpp
  src/meta/meta.cpp
  src/meta/observable_list.cpp
  src/meta/binding.cpp
  src/meta/converter.cpp
  src/meta/style.cpp
  src/theme/theme.cpp
  src/theme/theme_file.cpp
  src/paint/painter.cpp
  src/markup/minixml.cpp
  src/markup/xml_loader.cpp
  src/ui/ui_util.cpp
  src/ui/element.cpp
  src/ui/root_view.cpp
  src/ui/register_builtin.cpp
  src/ui/containers/vstack.cpp
  src/ui/containers/hstack.cpp
  src/ui/containers/grid.cpp
  src/ui/containers/group_box.cpp
  src/ui/containers/scroll_viewer.cpp
  src/ui/containers/modal_overlay.cpp
  src/ui/containers/splitter.cpp
  src/ui/containers/wrap_panel.cpp
  src/ui/containers/border.cpp
  src/ui/containers/expander.cpp
  src/ui/controls/text_block.cpp
  src/ui/controls/text_box.cpp
  src/ui/controls/separator.cpp
  src/ui/controls/button.cpp
  src/ui/controls/toggle_button.cpp
  src/ui/controls/slider.cpp
  src/ui/controls/check_box.cpp
  src/ui/controls/radio_group.cpp
  src/ui/controls/combo_box.cpp
  src/ui/controls/list_box.cpp
  src/ui/controls/virtual_list_view.cpp
  src/ui/controls/data_grid.cpp
  src/ui/controls/date_picker.cpp
  src/ui/controls/chart.cpp
  src/ui/controls/tooltip.cpp
  src/ui/controls/item.cpp
  src/ui/controls/log_view.cpp
  src/ui/controls/context_menu.cpp
  src/ui/controls/image_view.cpp
  src/ui/controls/roi_image_box.cpp
  src/ui/controls/roi_shape.cpp
  src/ui/controls/point_cloud_view.cpp
src/ui/controls/mesh_view.cpp
  src/platform/win32/host.cpp
  src/platform/win32/window.cpp
  src/platform/win32/application.cpp
  src/platform/win32/message_box.cpp
  src/platform/win32/file_dialog.cpp
)

add_library(wplite STATIC ${WPLITE_SOURCES})
target_include_directories(wplite PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(wplite PUBLIC d2d1 dwrite windowscodecs user32 gdi32 ole32 shell32 dwmapi imm32)
target_compile_definitions(wplite PRIVATE WP_VERSION_STR="${PROJECT_VERSION}")

# 布局内嵌助手（定义在 cmake/wp_embed_layout.cmake，wplite_opencv 也复用它）
include(cmake/wp_embed_layout.cmake)

# 框架内置默认布局（host.cpp 的 wp::RunApp 在没给 --layout 时用）
wp_embed_layout(wplite wp kDefaultLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/param-panel/layout.xml)

if(WPLITE_BUILD_DEMOS)

# ============================================================
# Demo 2：MVVM 绑定验证（ViewModel + {Binding} 双向）
# ============================================================
add_executable(binding_demo WIN32 apps/binding-demo/main.cpp)
target_link_libraries(binding_demo PRIVATE wplite)
wp_embed_layout(binding_demo bindingdemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/binding-demo/layout.xml)

# ============================================================
# Demo 3：导航 + 滚动（ListBox / ScrollViewer）
# ============================================================
add_executable(nav_demo WIN32 apps/nav-demo/main.cpp)
target_link_libraries(nav_demo PRIVATE wplite)
wp_embed_layout(nav_demo navdemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/nav-demo/layout.xml)

# ============================================================
# Demo 6：多窗口 / 模态对话框（验证 wp::Window + Application 对象模型）
# ============================================================
add_executable(multi_window_demo WIN32 apps/multi-window-demo/main.cpp)
target_link_libraries(multi_window_demo PRIVATE wplite)

# ============================================================
# Demo 7：控件扩展验证（横向 ListBox / ghost 文字按钮 / LogView 选中复制）
# ============================================================
add_executable(widget_ext_demo WIN32 apps/widget-ext-demo/main.cpp)
target_link_libraries(widget_ext_demo PRIVATE wplite)

# ============================================================
# Demo 7b：跨线程 BeginInvoke（工作线程刷 UI / 长任务不卡消息泵 / 高频派发）
# ============================================================
add_executable(invoke_demo WIN32 apps/invoke-demo/main.cpp)
target_link_libraries(invoke_demo PRIVATE wplite)

# ============================================================
# Demo 8：文件对话框 + 拖放
# ============================================================
add_executable(file_dialog_demo WIN32 apps/file-dialog-demo/main.cpp)
target_link_libraries(file_dialog_demo PRIVATE wplite)

# ============================================================
# Demo 9：多行 TextBlock 复现
# ============================================================
add_executable(multiline_test WIN32 apps/multiline-test/main.cpp)
target_link_libraries(multiline_test PRIVATE wplite)

# ============================================================
# Demo 1：参数配置面板（纯界面，验证属性/布局/渲染/热重载/主题）
# ============================================================
add_executable(param_panel WIN32 apps/param-panel/main.cpp)
target_link_libraries(param_panel PRIVATE wplite)
# 注意：不往输出目录拷贝 layout.xml —— 布局已编译进 exe。
# 需要热重载时显式传 --layout=<路径>。

# ============================================================
# Demo 10：数据表格 + 集合绑定闭环（ObservableList 直接驱动 DataGrid）
# ============================================================
add_executable(data_demo WIN32 apps/data-demo/main.cpp)
target_link_libraries(data_demo PRIVATE wplite)
wp_embed_layout(data_demo datademo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/data-demo/layout.xml)

# ============================================================
# Demo 11：Grid 布局（三尺寸混合 + 跨行跨列 + 嵌套）
# ============================================================
add_executable(grid_demo WIN32 apps/grid-demo/main.cpp)
target_link_libraries(grid_demo PRIVATE wplite)
wp_embed_layout(grid_demo griddemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/grid-demo/layout.xml)
# ============================================================
# Demo 12：P5 绑定完善（多级路径 / Converter / LostFocus / Command / 错误流）
# ============================================================
add_executable(p5_demo WIN32 apps/p5-demo/main.cpp)
target_link_libraries(p5_demo PRIVATE wplite)
wp_embed_layout(p5_demo p5demo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/p5-demo/layout.xml)
# ============================================================
# Demo 13：P6 外部主题文件 + 热重载 + 样式
# ============================================================
add_executable(theme_demo WIN32 apps/theme-demo/main.cpp)
target_link_libraries(theme_demo PRIVATE wplite)
wp_embed_layout(theme_demo themedemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/theme-demo/layout.xml)
# 主题文件拷到 exe 旁边（热重载要改的就是这份）
add_custom_command(TARGET theme_demo POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:theme_demo>/themes
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_CURRENT_SOURCE_DIR}/apps/theme-demo/themes/ocean-blue.xml
          $<TARGET_FILE_DIR:theme_demo>/themes/ocean-blue.xml)
# ============================================================
# Demo 14：P7 仪表盘控件族（折线/柱状/仪表/卡片/状态灯/进度环）
# ============================================================
add_executable(dashboard_demo WIN32 apps/dashboard-demo/main.cpp)
target_link_libraries(dashboard_demo PRIVATE wplite)
wp_embed_layout(dashboard_demo dashdemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/dashboard-demo/layout.xml)
# dashboard_demo 也要 ocean-blue.xml（用外部主题验证语义色）
add_custom_command(TARGET dashboard_demo POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:dashboard_demo>/themes
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_CURRENT_SOURCE_DIR}/apps/theme-demo/themes/ocean-blue.xml
          $<TARGET_FILE_DIR:dashboard_demo>/themes/ocean-blue.xml)
# ============================================================
# Demo 15：P8 虚拟化列表 / 动画 / 局部重建热重载
# ============================================================
add_executable(perf_demo WIN32 apps/perf-demo/main.cpp)
target_link_libraries(perf_demo PRIVATE wplite)
wp_embed_layout(perf_demo perfdemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/perf-demo/layout.xml)
# ============================================================
# Demo 16：P8-3 局部重建热重载（外部 XML + 按 id 复用运行时状态）
# ============================================================
add_executable(reload_demo WIN32 apps/reload-demo/main.cpp)
target_link_libraries(reload_demo PRIVATE wplite)
# 布局必须是外部文件（热重载的对象就是它），拷到 exe 旁边
add_custom_command(TARGET reload_demo POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_CURRENT_SOURCE_DIR}/apps/reload-demo/layout.xml
          $<TARGET_FILE_DIR:reload_demo>/layout.xml)
# 主题文件也拷一份（layout 里写了 theme="ocean-blue"）
add_custom_command(TARGET reload_demo POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:reload_demo>/themes
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_CURRENT_SOURCE_DIR}/apps/theme-demo/themes/ocean-blue.xml
          $<TARGET_FILE_DIR:reload_demo>/themes/ocean-blue.xml)
# ============================================================
# Demo 17：P9 Tooltip + 模态遮罩
# ============================================================
add_executable(polish_demo WIN32 apps/polish-demo/main.cpp)
target_link_libraries(polish_demo PRIVATE wplite)
wp_embed_layout(polish_demo polishdemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/polish-demo/layout.xml)
add_custom_command(TARGET polish_demo POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:polish_demo>/themes
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${CMAKE_CURRENT_SOURCE_DIR}/apps/theme-demo/themes/ocean-blue.xml
          $<TARGET_FILE_DIR:polish_demo>/themes/ocean-blue.xml)
# ============================================================
# Demo 18：点云显示（PointCloudView：轨道相机 + 软件投影光栅化）
# ============================================================
add_executable(pointcloud_demo WIN32 apps/pointcloud-demo/main.cpp)
target_link_libraries(pointcloud_demo PRIVATE wplite)
wp_embed_layout(pointcloud_demo pointclouddemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/pointcloud-demo/layout.xml)
# ============================================================
# Demo 19：ChatKit 能力验证（无边框窗 / 多行 TextBox / Expander / 虚拟化变高列表 / WIC 图像）
# ============================================================
add_executable(chatkit_demo WIN32 apps/chatkit-demo/main.cpp)
target_link_libraries(chatkit_demo PRIVATE wplite)
wp_embed_layout(chatkit_demo chatkitdemo kLayoutXml
  ${CMAKE_CURRENT_SOURCE_DIR}/apps/chatkit-demo/layout.xml)

# 所有 demo 共用 apps/common 下的 app_args.h（命令行解析不能在每个 demo 里各写一遍）
# 全部 demo 都要接 --theme：深色面板/仪表盘是重点场景，任何界面都得能一键切深色验证
#（此前只有 3 个 demo 接了 --theme，深色场景没法在多数 demo 上验）。
foreach (demo_target
         binding_demo nav_demo multi_window_demo widget_ext_demo
         invoke_demo file_dialog_demo multiline_test param_panel data_demo grid_demo
         p5_demo theme_demo dashboard_demo perf_demo reload_demo polish_demo pointcloud_demo chatkit_demo)
  if (TARGET ${demo_target})
    target_include_directories(${demo_target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/apps)
  endif()
endforeach()

endif() # WPLITE_BUILD_DEMOS
