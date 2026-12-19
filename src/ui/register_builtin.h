// 所有内置元素类型的聚合入口。
//
// 类型元数据采用「函数内 static 延迟注册」，避免静态初始化顺序问题；
// 代价是必须有显式入口 —— 宿主启动时（XML 加载前）调用一次 RegisterBuiltinTypes()。
#pragma once

namespace wp {

void RegisterBuiltinTypes();

} // namespace wp
