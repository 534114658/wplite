# 布局内嵌助手（wplite 与 wplite_opencv 共用）。
#
# wplite 自己在 CMakeLists 里 include 了本文件；wplite_opencv 通过
# include(${WPLITE_DIR}/cmake/wp_embed_layout.cmake) 复用（CMake 的 function 作用域不跨
# 目录，所以单独成文件以便两边都 include）。
#
# 把 layout.xml 转成 C++ 字符串常量塞进 exe：
# 双击 exe 就能跑，输出目录不留任何 .xml。用 add_custom_command + DEPENDS，改了 layout.xml
# 下次 build 自动重新生成头文件。

function(wp_embed_layout target ns_name var_name xml_path)
  get_filename_component(_abs "${xml_path}" ABSOLUTE)
  if(NOT EXISTS "${_abs}")
    message(FATAL_ERROR "wp_embed_layout: 找不到 ${_abs}")
  endif()

  set(_out "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}_layout_xml.h")
  add_custom_command(
    OUTPUT "${_out}"
    COMMAND ${CMAKE_COMMAND}
      -DIN=${_abs}
      -DOUT=${_out}
      -DNS=${ns_name}
      -DVAR=${var_name}
      -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/embed_layout.cmake"
    DEPENDS "${_abs}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/embed_layout.cmake"
    COMMENT "Embedding layout for ${target}"
    VERBATIM)

  target_sources(${target} PRIVATE "${_out}")
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
endfunction()
