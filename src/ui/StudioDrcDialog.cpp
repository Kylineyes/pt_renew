#include "ui/StudioDrcDialog.h"
#include "ui/BoardCanvas.h"
#include "io/NewFile.h"
#include <QDialog>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
void showDesignCheck(QWidget* parent, std::shared_ptr<const BoardDocument> board, std::shared_ptr<const Netlist> network,
                     const DrcRules& initial, const std::function<bool()>& current) {
    if (!board || !current()) return;
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("全板设计规则检查 · 当前工作副本 · 只读"));
    dialog.setObjectName(QStringLiteral("designCheck"));
    dialog.resize(980,700);
    auto* layout = new QVBoxLayout(&dialog);
    auto* note = new QLabel(QStringLiteral("按全部图层检查几何与六信号层网络。尺寸下限单位 mil。未判定项不可当作通过；不代表生产验收。"),&dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* settings = new QWidget(&dialog);
    auto* fields = new QGridLayout(settings);
    fields->setContentsMargins(0,0,0,0);
    DrcRules rules = initial;
    int n = 0;
    const auto add = [&](const QString& label,int& value) {
        auto* spin = new QSpinBox(settings);
        spin->setObjectName(QStringLiteral("drcRule%1").arg(n));
        spin->setRange(1,1000);
        spin->setValue(value);
        fields->addWidget(new QLabel(label,settings),n/6,(n%6)*2);
        fields->addWidget(spin,n/6,(n%6)*2+1);
        ++n;
        QObject::connect(spin,&QSpinBox::valueChanged,&dialog,[&value](int next) { value = next; });
    };
    add(QStringLiteral("线宽"),rules.width);
    add(QStringLiteral("孔径"),rules.drill);
    add(QStringLiteral("孔环"),rules.annulus);
    add(QStringLiteral("板边"),rules.edge);
    add(QStringLiteral("孔壁"),rules.wall);
    const auto labels = SpacingRules::labels();
    for (int i = 0; i < 6; ++i) add(labels.at(i),rules.clearance.gaps[i]);
    layout->addWidget(settings);
    auto* state = new QLabel(&dialog);
    state->setObjectName(QStringLiteral("drcStatus"));
    state->setTextFormat(Qt::PlainText);
    state->setWordWrap(true);
    layout->addWidget(state);
    auto* tabs = new QTabWidget(&dialog);
    tabs->setObjectName(QStringLiteral("drcTabs"));
    auto* page = new QWidget(tabs);
    auto* body = new QHBoxLayout(page);
    auto* list = new QListWidget(page);
    list->setObjectName(QStringLiteral("drcFindings"));
    list->setWordWrap(true);
    auto* canvas = new BoardCanvas(page);
    canvas->setObjectName(QStringLiteral("drcCanvas"));
    canvas->setDocument(board);
    body->addWidget(list,2);
    body->addWidget(canvas,3);
    tabs->addTab(page,QStringLiteral("问题定位"));
    auto* report = new QPlainTextEdit(tabs);
    report->setObjectName(QStringLiteral("drcText"));
    report->setReadOnly(true);
    tabs->addTab(report,QStringLiteral("完整报告"));
    layout->addWidget(tabs,1);
    auto* actions = new QHBoxLayout;
    const auto button = [&](QString id,QString name) {
        auto* b = new QPushButton(name,&dialog);
        b->setObjectName(id);
        actions->addWidget(b);
        return b;
    };
    auto* run = button("runDrc",QStringLiteral("执行检查"));
    auto* other = button("drcOther",QStringLiteral("定位另一对象"));
    auto* save = button("saveDrc",QStringLiteral("另存报告…"));
    auto* close = button("closeDrc",QStringLiteral("关闭"));
    layout->addLayout(actions);
    DrcReport result;
    int generation = 0, requested = -1;
    QFutureWatcher<DrcReport> watcher;
    const auto invalidate = [&] {
        ++generation;
        result = {};
        list->clear();
        report->clear();
        canvas->clearSelection();
        save->setEnabled(false);
        other->setEnabled(false);
        state->setText(QStringLiteral("请执行检查。规则变更后必须重新计算。"));
    };
    for (auto* field : settings->findChildren<QSpinBox*>()) QObject::connect(field,&QSpinBox::valueChanged,&dialog,invalidate);
    QObject::connect(run,&QPushButton::clicked,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        invalidate();
        requested = generation;
        state->setText(QStringLiteral("正在计算铜组、间距、孔与板框…"));
        settings->setEnabled(false);
        run->setEnabled(false);
        watcher.setFuture(QtConcurrent::run([board,network,rules] { return checkDesign(*board,network.get(),rules); }));
    });
    QObject::connect(&watcher,&QFutureWatcher<DrcReport>::finished,&dialog,[&] {
        if (!current()) { dialog.reject(); return; }
        settings->setEnabled(true);
        run->setEnabled(true);
        if (requested != generation) { invalidate(); return; }
        result = watcher.result();
        state->setText(QStringLiteral("%1 · 违规 %2 项 · 未判定 %3 项 · 明细 %4 项")
            .arg(result.status()).arg(result.violations).arg(result.unresolved).arg(result.findings.size()));
        for (const auto& f : std::as_const(result.findings)) list->addItem((f.unresolved ? QStringLiteral("[待核] ") : QStringLiteral("[违规] "))+f.category+" · "+f.detail);
        list->setCurrentRow(0);
        report->setPlainText(result.text());
        save->setEnabled(true);
    });
    QObject::connect(list,&QListWidget::currentRowChanged,&dialog,[&](int row) {
        canvas->clearSelection();
        if (row < 0 || row >= result.findings.size()) { other->setEnabled(false); return; }
        const auto& f = result.findings.at(row);
        if (f.first.index >= 0) canvas->focusPrimitive(f.first);
        other->setEnabled(f.second.index >= 0);
    });
    QObject::connect(other,&QPushButton::clicked,&dialog,[&] {
        const int row = list->currentRow();
        if (row >= 0 && row < result.findings.size()) canvas->focusPrimitive(result.findings.at(row).second);
    });
    QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
        const auto bytes = result.text().toUtf8();
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("全板 DRC 报告"),{},QStringLiteral("文本报告 (*.txt)"));
        if (path.isEmpty()) return;
        if (!current() || !save->isEnabled() || bytes != result.text().toUtf8()) { dialog.reject(); return; }
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".txt");
        const auto error = writeNewFile(path,QStringLiteral("txt"),bytes);
        state->setText(error.isEmpty() ? result.status() + QStringLiteral(" · 已另存：") + path : error);
    });
    QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::reject);
    invalidate();
    dialog.exec();
}
}
