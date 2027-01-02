#include "application/CommandCatalog.h"
#include "application/Version.h"

#include <initializer_list>

namespace pt {
namespace {

CommandSpec command(const char* id, const char* text,
                    std::initializer_list<const char*> shortcuts = {},
                    bool implemented = false, bool checkable = false) {
    QStringList keys;
    for (const auto* key : shortcuts) {
        keys.append(QString::fromLatin1(key));
    }
    return {QString::fromLatin1(id), QString::fromUtf8(text), keys, implemented, checkable};
}

}

bool trackPlacementUserEntryAvailable() {
    return PT_RENEW_TRACK_CREATION != 0;
}

const QList<MenuSpec>& commandCatalog() {
    // 保留原一级菜单的字母顺序；未实现业务只展示入口，不能执行。
    static const QList<MenuSpec> menus{
        {QStringLiteral("B"), QStringLiteral("块操作(&B)"), {
            command("block.define", "框选可见图元(&D)", {"Ctrl+D"}, trackPlacementUserEntryAvailable()),
            command("block.move", "移动框选图元(&M)", {"Ctrl+Shift+B"}, trackPlacementUserEntryAvailable()),
            command("block.copy", "复制框选图元(&C)", {"Ctrl+Shift+C"}, trackPlacementUserEntryAvailable()),
            command("block.join", "合并两段共线走线(&J)", {"Ctrl+Shift+J"}, trackPlacementUserEntryAvailable()),
            command("block.delete", "删除框选走线(&X)", {"Ctrl+Delete"}, trackPlacementUserEntryAvailable()),
            command("block.read", "读取规范走线块(&R)…", {}, trackPlacementUserEntryAvailable()),
            command("block.write", "另存框选走线块(&W)…", {}, trackPlacementUserEntryAvailable())}},
        {QStringLiteral("C"), QStringLiteral("当前(&C)"), {
            command("current.layer", "当前信号层(&L)…", {}, true), command("current.track_width", "当前线宽(&T)…", {}, true),
            command("current.arc_width", "丝印默认弧宽(&A)…", {}, true), command("current.text_height", "丝印默认字高(&S)…", {}, true),
            command("current.pad", "焊盘默认参数(&P)…", {}, true), command("current.via", "过孔默认参数(&V)…", {}, true)}},
        {QStringLiteral("D"), QStringLiteral("删除(&D)"), {
            command("delete.arc", "删除自由丝印圆弧(&A)…", {}, true),
            command("delete.fill", "删除自由丝印填充(&F)…", {}, true),
            command("delete.string", "删除自由丝印文字(&S)…", {}, true), command("delete.component", "删除已定位的隔离元件(&C)…", {}, true),
            command("delete.pad", "删除隔离自由焊盘(&P)…", {}, true), command("delete.track", "删除所选自由走线(&T)", {"Delete"}, true),
            command("delete.via", "删除隔离自由过孔(&V)…", {}, true)}},
        {QStringLiteral("E"), QStringLiteral("编辑(&E)"), {
            command("edit.undo", "撤销(&U)", {"Ctrl+Z"}, true),
            command("edit.redo", "重做(&R)", {"Ctrl+Y"}, true),
            command("selection.clear", "取消当前工具 / 清除选择(&C)", {"Esc"}, true),
            command("selection.next", "切换重叠图元(&N)", {"Ctrl+Tab"}, true),
            command("edit.arc", "编辑自由丝印圆弧(&A)…", {}, true), command("edit.component", "编辑元件位置与转角（受限）(&O)…", {}, true),
            command("edit.fill", "编辑自由丝印填充(&F)…", {}, true),
            command("edit.via", "编辑隔离自由过孔(&V)…", {}, true),
            command("edit.width", "修改隔离自由走线宽度(&W)…", {}, true),
            command("edit.pad", "编辑隔离自由焊盘(&P)…", {}, true),
            command("edit.track", "编辑自由走线端点或图层（受限）(&T)", {"Ctrl+E"}, trackPlacementUserEntryAvailable()),
            command("edit.string", "编辑自由丝印文字(&S)…", {}, true)}},
        {QStringLiteral("F"), QStringLiteral("文件(&F)"), {
            command("file.new", "新建空白板图(&N)", {"Ctrl+N"}, trackPlacementUserEntryAvailable()),
            command("file.studio", "新建独立画板项目(&I)…", {"Ctrl+Alt+B"}, true),
            command("file.open", "打开板图工作副本(&L)", {"Ctrl+O"}, true),
            command("file.close", "关闭板图(&C)", {"Ctrl+W"}, true),
            command("file.save", "备份并更新本窗口另存的副本(&S)…", {"Ctrl+S"}, true),
            command("file.save_as", "另存为新 PCB（保留原件）(&A)", {"Ctrl+Shift+S"}, true),
            command("app.exit", "退出程序(&Q)", {"Alt+F4"}, true)}},
        {QStringLiteral("G"), QStringLiteral("网格(&G)"), {
            command("view.grid", "显示网格(&V)", {"Ctrl+G"}, true, true),
            command("grid.snap", "放置或拖动走线端点时吸附 25 mil 网格(&S)", {}, trackPlacementUserEntryAvailable(), true),
            command("grid.endpoint", "吸附同层走线端点／移动时吸附对象(&E)", {}, trackPlacementUserEntryAvailable(), true)}},
        {QStringLiteral("H"), QStringLiteral("高亮(&H)"), {
            command("highlight.connection", "高亮单条待布连接(&C)…", {}, true), command("highlight.net", "按网名高亮焊盘(&N)…", {}, true),
            command("highlight.reset", "清除网络焊盘高亮(&R)", {}, true)}},
        {QStringLiteral("I"), QStringLiteral("信息(&I)"), {
            command("info.file", "板图信息面板(&S)", {}, true),
            command("info.selection", "图元属性面板(&P)", {"Ctrl+I"}, true),
            command("measure.toggle", "两点只读测量(&M)", {"Ctrl+M"}, true, true),
            command("measure.snap", "测量时捕捉几何端点(&E)", {"Ctrl+Shift+M"}, true, true),
            command("measure.clear", "清除测量(&R)", {}, true),
            command("measure.info", "测量结果面板(&D)", {}, true),
            command("info.board", "板图尺寸(&B)…", {}, true), command("info.components", "元件列表(&C)", {}, true),
            command("app.about", "关于当前阶段(&A)", {}, true)}},
        {QStringLiteral("J"), QStringLiteral("跳转(&J)"), {
            command("jump.component", "检索并定位元件(&C)", {"Ctrl+F"}, true),
            command("jump.location", "按绝对坐标跳转(&L)…", {}, true),
            command("jump.net", "按网络引脚跳转(&N)…", {}, true),
            command("jump.pad", "按引脚或焊盘跳转(&P)…", {}, true),
            command("jump.string", "按文字跳转(&S)…", {}, true),
            command("jump.origin", "跳转到原点(&O)", {"Ctrl+Home"}, true)}},
        {QStringLiteral("L"), QStringLiteral("封装库(&L)"), {
            command("library.browse", "封装库只读浏览(&B)", {"Ctrl+L"}, true),
            command("library.file", "打开 LIB（只读）(&F)", {"Ctrl+Shift+L"}, true),
            command("library.add", "添加封装到库副本(&A)…", {}, true),
            command("library.merge", "合并与维护封装库副本(&M)…", {}, true)}},
        {QStringLiteral("M"), QStringLiteral("移动(&M)"), {
            command("move.preview", "预览元件位移与旋转（只读）(&V)", {"Ctrl+Alt+M"}, true),
            command("move.component", "移动或旋转已定位元件（受限）(&C)…", {}, true), command("move.pad", "移动隔离自由焊盘(&P)…", {}, true),
            command("move.arc", "移动自由丝印圆弧(&A)…", {}, true),
            command("move.fill", "移动自由丝印填充(&F)…", {}, true),
            command("move.string", "移动自由丝印文字(&S)…", {}, true),
            command("move.via", "移动隔离自由过孔(&I)…", {}, true),
            command("move.track", "移动所选自由走线(&T)", {}, true),
            command("move.break", "打断所选自由走线（分成两段）(&B)", {"Ctrl+B"}, trackPlacementUserEntryAvailable())}},
        {QStringLiteral("N"), QStringLiteral("网络(&N)"), {
            command("netlist.load", "只读载入外部 NET(&G)", {"Ctrl+Shift+N"}, true),
            command("netlist.browse", "网络与引脚映射(&N)", {"Ctrl+Alt+N"}, true),
            command("netlist.clear", "移除外部网表(&C)", {}, true),
            command("netlist.pair.commit", "确认整条手工布线（12 mil同层）(&Q)", {}, true),
            command("netlist.pair", "同网两盘与动态飞线（只读）(&W)", {"Ctrl+Alt+W"}, true),
            command("netlist.identify", "识别所选图元网络（只读）(&I)", {"Ctrl+Alt+I"}, true),
            command("netlist.copper", "受限铜层几何分析（非 DRC）(&A)", {"Ctrl+Alt+C"}, true),
            command("netlist.drc", "全板设计规则检查(&D)…", {}, true),
            command("netlist.autoplace", "自动布局（预览后整批平移）(&P)…", {}, true), command("netlist.route", "自动布线、按网重布与整理(&R)…", {}, trackPlacementUserEntryAvailable())}},
        {QStringLiteral("P"), QStringLiteral("放置(&P)"), {
            command("place.arc", "放置自由丝印圆弧(&A)…", {}, true), command("place.component", "放置库元件（需板框）(&C)…", {}, true),
            command("place.fill", "放置自由丝印填充(&F)…", {}, true), command("place.pad", "放置隔离自由焊盘(&P)…", {"F1"},true),
            command("place.string", "放置自由丝印文字(&S)…", {}, true),
            command("place.track", trackPlacementUserEntryAvailable() ? "放置自由走线（单段或折线，12 mil）(&T)" : "放置自由走线(&T)",
                    {"F3"}, trackPlacementUserEntryAvailable()),
            command("place.board_track", "按当前参数放线（需板框）(&W)…", {}, trackPlacementUserEntryAvailable()),
            command("place.via", "放置隔离自由过孔(&V)…", {}, true)}},
        {QStringLiteral("R"), QStringLiteral("重复(&R)"), {
            command("edit.repeat", "重复放置(&R)…", {}, trackPlacementUserEntryAvailable()),
            command("repeat.count", "默认数量(&C)…", {}, trackPlacementUserEntryAvailable()),
            command("repeat.x", "X 增量(&X)…", {}, trackPlacementUserEntryAvailable()),
            command("repeat.y", "Y 增量(&Y)…", {}, trackPlacementUserEntryAvailable())}},
        {QStringLiteral("S"), QStringLiteral("设置(&S)"), {
            command("setup.keys", "主画布快捷键与宏(&K)…", {}, true), command("setup.layers", "图层显隐面板(&L)", {}, true),
            command("setup.palette", "主画布图层配色(&A)…", {}, true),
            command("setup.menu_colors", "菜单配色(&M)…", {}, true),
            command("setup.options", "编辑选项与重绘质量(&O)…", {}, true)}},
        {QStringLiteral("U"), QStringLiteral("恢复(&U)"), {
            command("edit.undelete", "按数量恢复删除的图元或元件(&U)…", {}, true)}},
        {QStringLiteral("Z"), QStringLiteral("视图(&Z)"), {
            command("view.redraw", "重绘(&R)", {"F9"}, true),
            command("view.zoom_in", "放大(&E)", {"Ctrl++", "F6"}, true),
            command("view.zoom_out", "缩小(&C)", {"Ctrl+-", "F5"}, true),
            command("view.center", "居中(&P)", {"F10"}, true),
            command("view.reset", "恢复默认视图(&A)", {"Ctrl+0"}, true)}}
    };
    return menus;
}

}
