#include "ui/StudioDialog.h"
#include "ui/StudioDrcDialog.h"
#include "ui/NetlistBrowser.h"
#include "geometry/CopperConnectivity.h"
#include "io/NewFile.h"
#include <QFileDialog>
#include <QFutureWatcher>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace pt {
void StudioDialog::generateNetlist() {
    const auto board = m_session.snapshot();
    if (!board) { m_status->setText(QStringLiteral("不能生成当前板图快照。")); return; }
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("从实际铜连接生成 NET · 仅供复核"));
    dialog.setObjectName(QStringLiteral("copperNetlist"));
    dialog.resize(650, 520);
    auto* layout = new QVBoxLayout(&dialog);
    auto* note = new QLabel(QStringLiteral("只按当前板图的铜接触分组，不使用外部网表。短路也会合并，断线会拆组。\n"
        "假设通孔镀通；自由焊盘和过孔参与连接但不作为节点。孤立引脚不写入网络。\n"
        "临时网络名不代表原理图意图，不可作为同一板图的独立校验依据。"), &dialog);
    layout->addWidget(note);
    auto* summary = new QLabel(QStringLiteral("正在分析引脚连通关系…"), &dialog);
    summary->setTextFormat(Qt::PlainText);
    summary->setObjectName(QStringLiteral("derivedSummary"));
    summary->setWordWrap(true);
    layout->addWidget(summary);
    auto* text = new QPlainTextEdit(&dialog);
    text->setObjectName(QStringLiteral("derivedNetText"));
    text->setReadOnly(true);
    layout->addWidget(text);
    auto* save = new QPushButton(QStringLiteral("确认另存为新 NET…"), &dialog);
    save->setObjectName(QStringLiteral("saveDerivedNet"));
    save->setEnabled(false);
    layout->addWidget(save);
    auto* close = new QPushButton(QStringLiteral("返回画板"), &dialog);
    close->setDefault(true);
    layout->addWidget(close);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    const auto current = [&] {
        if (board->workingRevision == m_session.revision()) return true;
        save->setEnabled(false);
        summary->setText(QStringLiteral("板图已改变，请重新生成网表。"));
        return false;
    };
    QFutureWatcher<CopperNetlistDraft> watcher;
    connect(&watcher, &QFutureWatcher<CopperNetlistDraft>::finished, &dialog, [&] {
        if (!current()) return;
        const auto result = watcher.result();
        if (!result.error.isEmpty()) { summary->setText(result.error); return; }
        summary->setText(QStringLiteral("修订 %1 · %2 个铜组 · %3 个联网引脚 · %4 个孤立引脚")
            .arg(board->workingRevision).arg(result.nets).arg(result.connectedPins).arg(result.isolatedPins));
        text->setPlainText(QString::fromLatin1(result.bytes));
        save->setEnabled(!result.bytes.isEmpty());
    });
    connect(save, &QPushButton::clicked, &dialog, [&] {
        if (!watcher.isFinished() || !current()) return;
        auto path = QFileDialog::getSaveFileName(&dialog, QStringLiteral("另存铜连接网表"), {}, QStringLiteral("网表 (*.net)"));
        if (path.isEmpty() || !current()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".net");
        const auto error = writeNewFile(path, QStringLiteral("net"), watcher.result().bytes);
        summary->setText(error.isEmpty() ? QStringLiteral("已另存，未切换当前网表：") + path : error);
    });
    watcher.setFuture(QtConcurrent::run([board] { return deriveCopperNetlist(*board); }));
    dialog.exec();
}

void StudioDialog::designReport() {
    const auto board = m_session.snapshot();
    if (!board) { m_status->setText(QStringLiteral("检查快照无效。")); return; }
    const auto net = m_network->activeFor(m_netBoard.get());
    const auto rules = m_spacing;
    const auto document = m_session.document();
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("设计检查报告 · 当前修订快照"));
    dialog.setObjectName(QStringLiteral("designReport"));
    dialog.resize(860,600);
    auto* layout = new QVBoxLayout(&dialog);
    auto* text = new QPlainTextEdit(&dialog);
    text->setObjectName(QStringLiteral("reportText"));
    text->setReadOnly(true);
    text->setPlainText(QStringLiteral("正在复核几何、铜间距与网络…"));
    layout->addWidget(text);
    auto* status = new QLabel(&dialog);
    status->setTextFormat(Qt::PlainText);
    layout->addWidget(status);
    auto* save = new QPushButton(QStringLiteral("另存报告为新文件…"), &dialog);
    save->setObjectName(QStringLiteral("saveReport"));
    save->setEnabled(false);
    layout->addWidget(save);
    const auto current = [&] { return board->workingRevision == m_session.revision() && net == m_network->activeFor(m_netBoard.get()); };
    auto* drc = new QPushButton(QStringLiteral("全板设计规则检查与定位…"),&dialog);
    drc->setObjectName(QStringLiteral("studioBoardDrc"));
    layout->addWidget(drc);
    connect(drc,&QPushButton::clicked,&dialog,[&] {
        DrcRules parameters;
        parameters.clearance = rules;
        parameters.planeProfile = m_stackProfile;
        showDesignCheck(&dialog,board,net,parameters,current);
    });
    QFutureWatcher<QString> watcher;
    connect(&watcher,&QFutureWatcher<QString>::finished,&dialog,[&] {
        if (!current()) { text->setPlainText(QStringLiteral("板图或网络来源已改变，请重新检查。")); return; }
        text->setPlainText(watcher.result());
        save->setEnabled(true);
    });
    watcher.setFuture(QtConcurrent::run([board,net,rules,document] { return designReportText(document,*board,net.get(),rules); }));
    connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存检查报告"),{},QStringLiteral("文本报告 (*.txt)"));
        if (path.isEmpty()) return;
        if (!current()) { status->setText(QStringLiteral("快照已过期，未写入。")); save->setEnabled(false); return; }
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".txt");
        const auto error = writeNewFile(path,QStringLiteral("txt"),watcher.result().toUtf8());
        status->setText(error.isEmpty() ? QStringLiteral("报告已保存：") + path : error);
    });
    dialog.exec();
}
}
