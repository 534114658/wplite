// 集合绑定闭环验证：代码里改 ObservableList，界面立即跟着变。
//
// 这是 M3 的验收项 —— 以前列表数据是 XML 里的字面量字符串，代码想更新只能
// 重新加载整份 XML（连控件状态一起丢）。现在数据源是对象，变了就通知。
//
// 数据是"一行一条 \t 分隔的记录"，不是字段数组：表格只读展示，
// 引入带类型的行结构只会让 XML/代码两侧都要维护同一套 schema，收益为零。
#include "platform/win32/host.h"
#include "common/app_args.h"

#include "meta/observable_list.h"
#include "ui/controls/button.h"
#include "ui/controls/data_grid.h"
#include "ui/containers/vstack.h"
#include "ui/controls/text_block.h"
#include "ui/element.h"

#include <windows.h>

#include <cstdio>
#include <string>

#include "data_demo_layout_xml.h" // 布局编译期内嵌（CMake 生成）

namespace {

wp::ObservableList g_rows;
wp::ObservableList g_log;   // 同一批数据的文本视图，验证 VStack 自动重建
int g_next = 1;

std::string MakeRow(int i) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "工位%02d\t10:%02d:%02d\t%s\t%.3f", i, (i * 7) % 60, (i * 13) % 60,
                  (i % 5 == 0) ? "NG" : "OK", 1.0 + static_cast<double>(i) * 0.137);
    return buf;
}

std::string Info() {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "当前 %d 行（ObservableList 直接驱动表格，无 XML 重载）",
                  static_cast<int>(g_rows.Count()));
    return buf;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // 预置 3 行，启动就能看到内容
    for (int i = 0; i < 3; ++i) g_rows.Add(MakeRow(g_next++));

    wp::AppOptions options;
    bool sawLayout = false;
    wplite_demo::ParseAppArgs(options, sawLayout);
    options.layoutSource = datademo::kLayoutXml;

    options.onLayoutLoaded = [](wp::Element* root) {
        // 幂等：热重载重建界面后会再调一次，数据源必须重新挂上（数据本身不丢）
        auto* grid = dynamic_cast<wp::DataGrid*>(root->FindById("grid"));
        if (grid) {
            grid->SetItemsSource(&g_rows);
            // ---- 编辑/双击/右键回调（P0-B 验收点：日志可查）----
            grid->onCellEdited = [](int row, int col, const std::string& v) {
                g_log.Add("[edit] 行" + std::to_string(row) + " 列" + std::to_string(col) + " → " + v);
            };
            grid->onRowDoubleClick = [](int row) { g_log.Add("[dblclick] 行 " + std::to_string(row)); };
            grid->onRowContextMenu = [](int row) { g_log.Add("[rclick] 行 " + std::to_string(row)); };
        }

        // grid2 绑同一个集合：验证"编辑回写 → 同源视图联动刷新"
        // 同时验证只读表格的双击/右键回调（editable=false 时双击不编辑、只回调）
        auto* grid2 = dynamic_cast<wp::DataGrid*>(root->FindById("grid2"));
        if (grid2) {
            grid2->SetItemsSource(&g_rows);
            grid2->onRowDoubleClick = [](int row) { g_log.Add("[dblclick] grid2 行 " + std::to_string(row)); };
            grid2->onRowContextMenu = [](int row) { g_log.Add("[rclick] grid2 行 " + std::to_string(row)); };
        }

        auto* logList = dynamic_cast<wp::VStack*>(root->FindById("logList"));

        if (logList) logList->SetItemsSource(&g_log);


        auto* info = dynamic_cast<wp::TextBlock*>(root->FindById("txtInfo"));
        if (info) info->text = Info();

        auto* add = dynamic_cast<wp::Button*>(root->FindById("btnAdd"));
        if (add) {
                    add->clickHandler = [info]() {
            const std::string row = MakeRow(g_next++);
            g_rows.Add(row);
            g_log.Add("+ " + row.substr(0, row.find('\t')) + "：" + row.substr(row.rfind('\t') + 1));
            if (info) info->text = Info();
        };
        }

        auto* bulk = dynamic_cast<wp::Button*>(root->FindById("btnBulk"));
        if (bulk) {
                    bulk->clickHandler = [info]() {
            for (int i = 0; i < 5; ++i) {
                g_rows.Add(MakeRow(g_next++));
            }
            g_log.Add("+ 批量 5 行（共 " + std::to_string(g_rows.Count()) + " 行）");
            if (info) info->text = Info();
        };
        }

        auto* clear = dynamic_cast<wp::Button*>(root->FindById("btnClear"));
        if (clear) {
                    clear->clickHandler = [info]() {
            g_rows.Clear();
            g_log.Clear();
            g_next = 1;
            if (info) info->text = Info();
        };
        }
    };

    return wp::RunApp(options);
}
