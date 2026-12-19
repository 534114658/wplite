# 把一份 XML 转成 C++ 字符串常量头文件。
#
# 由 CMakeLists 的 wp_embed_layout() 通过 add_custom_command 调用（-P 脚本模式），
# 因此 layout.xml 一改，下次 build 会自动重新生成头文件——不需要手动 reconfigure。
#
# 参数：IN / OUT / NS / VAR
#   IN  : 源 XML 绝对路径
#   OUT : 输出 .h 路径
#   NS  : namespace
#   VAR : 常量名

if(NOT IN OR NOT OUT OR NOT NS OR NOT VAR)
  message(FATAL_ERROR "embed_layout.cmake: 需要 IN / OUT / NS / VAR 四个参数")
endif()

if(NOT EXISTS "${IN}")
  message(FATAL_ERROR "embed_layout.cmake: 找不到 ${IN}")
endif()

file(READ "${IN}" _xml)

# raw string 的结束序列不能出现在内容里，否则字符串会被提前截断
string(FIND "${_xml}" ")WPXML\"" _bad)
if(NOT _bad EQUAL -1)
  message(FATAL_ERROR "embed_layout.cmake: ${IN} 含非法序列 )WPXML\"")
endif()

file(WRITE "${OUT}"
"// 自动生成，勿手改。源：${IN}
// 由 CMake 在构建期根据 layout.xml 生成；改了 XML 直接 build 就会更新。
// 需要运行期热重载请传 --layout=<路径>。
#pragma once

namespace ${NS} {
inline constexpr const char ${VAR}[] = R\"WPXML(${_xml})WPXML\";
} // namespace ${NS}
")

message(STATUS "embed_layout: ${IN} -> ${OUT}")
