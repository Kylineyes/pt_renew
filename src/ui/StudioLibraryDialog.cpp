#include "ui/StudioDialog.h"
#include "io/LegacyLibraryReader.h"
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include "io/LegacyPcbReader.h"
#include <QSpinBox>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace pt {
void StudioDialog::populateFromNet() {
    const auto revision = m_session.revision();
    const auto net = m_network->activeFor(m_netBoard.get());
    if (!net || net->components.isEmpty()) {
        m_status->setText(QStringLiteral("请先载入带元件声明的 NET。"));
        return;
    }
    const auto path = QFileDialog::getOpenFileName(this, QStringLiteral("选择与网表匹配的只读库"), {}, QStringLiteral("封装库 (*.lib *.LIB)"));
    if (path.isEmpty()) return;
    const auto library = LegacyLibraryReader::readFile(path);
    if (!library.succeeded()) { m_status->setText(library.error); return; }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("studioPlacement"));
    dialog.setWindowTitle(QStringLiteral("按网表排件 · 预览"));
    auto* form = new QFormLayout(&dialog);
    auto* gap = new QSpinBox(&dialog);
    gap->setRange(1,1000); gap->setValue(50);
    form->addRow(QStringLiteral("最小外框间距 (mil)"), gap);
    auto* grid = new QSpinBox(&dialog);
    grid->setRange(25,1000); grid->setValue(100);
    form->addRow(QStringLiteral("排件网格 (mil)"),grid);
    auto* preview = new BoardCanvas(&dialog);
    preview->setMinimumSize(540,320);
    form->addRow(preview);
    auto* notice = new QLabel(&dialog);
    notice->setObjectName(QStringLiteral("placementSummary"));
    notice->setTextFormat(Qt::PlainText);
    notice->setWordWrap(true);
    form->addRow(notice);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto* accept = buttons->button(QDialogButtonBox::Ok);
    accept->setText(QStringLiteral("整批放置"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    const auto current = [&] { return m_session.revision() == revision && m_network->activeFor(m_netBoard.get()) == net; };
    const auto updatePreview = [&] {
        accept->setEnabled(false);
        if (!current()) { dialog.reject(); return; }
        auto copy = m_session;
        QString error;
        if (!copy.populate(*net,*library.library,gap->value(),grid->value(),&error)) {
            preview->setDocument({});
            notice->setText(error);
            return;
        }
        preview->setDocument(copy.snapshot());
        notice->setText(QStringLiteral("新增 %1 个元件。按声明顺序，以 1 脚锚定网格，已有元件不移动。此预览不含布线优化。")
            .arg(copy.document().parts.size() - m_session.document().parts.size()));
        accept->setEnabled(true);
    };
    for (auto* field : {gap,grid}) {
        field->setKeyboardTracking(false);
        connect(field,&QSpinBox::valueChanged,&dialog,updatePreview);
    }
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (!current()) return;
    updatePreview();
    if (dialog.exec() != QDialog::Accepted || !current()) return;
    QString error;
    if (m_session.populate(*net,*library.library,gap->value(),grid->value(),&error)) refresh();
    else m_status->setText(error);
}

void StudioDialog::placeLibraryPart(QPoint point) {
    const auto revision = m_session.revision();
    const auto path = QFileDialog::getOpenFileName(this, QStringLiteral("选择封装库（只读）"), {}, QStringLiteral("PCB 4 封装库 (*.lib *.LIB)"));
    if (path.isEmpty() || revision != m_session.revision()) return;
    const auto result = LegacyLibraryReader::readFile(path);
    if (!result.succeeded() || result.library->entries.isEmpty()) {
        m_status->setText(result.error.isEmpty() ? QStringLiteral("库中没有可选封装。") : result.error);
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("放置库元件 · 落点 (%1, %2) mil").arg(point.x()).arg(point.y()));
    dialog.setObjectName(QStringLiteral("studioLibrary"));
    auto* form = new QFormLayout(&dialog);
    auto* choices = new QComboBox(&dialog);
    choices->setObjectName(QStringLiteral("libraryChoice"));
    for (const auto& e : result.library->entries)
        choices->addItem(QStringLiteral("槽 %1 · %2 · %3 个图元").arg(e.slot+1).arg(e.name).arg(e.primitiveCount));
    form->addRow(QStringLiteral("封装"), choices);
    auto* preview = new BoardCanvas(&dialog);
    preview->setMinimumSize(420,220);
    form->addRow(preview);
    auto* anchor = new QComboBox(&dialog);
    anchor->setObjectName(QStringLiteral("libraryAnchor"));
    form->addRow(QStringLiteral("锚点引脚"), anchor);
    auto* ref = new QLineEdit(&dialog);
    ref->setObjectName(QStringLiteral("libraryRef"));
    ref->setPlaceholderText(QStringLiteral("如 U1，区分于已有位号"));
    form->addRow(QStringLiteral("位号"), ref);
    auto* comment = new QLineEdit(&dialog);
    form->addRow(QStringLiteral("备注"), comment);
    auto* angle = new QComboBox(&dialog);
    angle->setObjectName(QStringLiteral("libraryAngle"));
    angle->addItems({QStringLiteral("0°"),QStringLiteral("90°"),QStringLiteral("180°"),QStringLiteral("270°")});
    form->addRow(QStringLiteral("转角"), angle);
    auto* info = new QLabel(&dialog);
    info->setTextFormat(Qt::PlainText);
    info->setWordWrap(true);
    form->addRow(info);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto* place = buttons->button(QDialogButtonBox::Ok);
    place->setText(QStringLiteral("放置"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    const auto showEntry = [&] {
        const auto& entry = result.library->entries.at(choices->currentIndex());
        preview->setDocument(entry.preview);
        anchor->clear();
        if (entry.preview) {
            for (const auto& p : entry.preview->pads)
                anchor->addItem(QStringLiteral("%1 · (%2, %3)").arg(p.name).arg(p.center.x()).arg(p.center.y()),p.name);
        }
        place->setEnabled(anchor->count() > 0);
        info->setText(!entry.error.isEmpty() ? entry.error : anchor->count() == 0 ? QStringLiteral("没有可选引脚。")
            : QStringLiteral("预览为库局部坐标。仅支持引脚与丝印线、弧及矩形，不写回库。"));
    };
    connect(choices,&QComboBox::currentIndexChanged,&dialog,showEntry);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        if (revision != m_session.revision()) { dialog.reject(); return; }
        QString error;
        const auto& entry = result.library->entries.at(choices->currentIndex());
        if (m_session.placeFootprint(*result.library, entry.slot, anchor->currentData().toString(), point,
                                     ref->text(), comment->text(), angle->currentIndex(), &error)) dialog.accept();
        else info->setText(error);
    });
    showEntry();
    if (dialog.exec() == QDialog::Accepted) refresh();
}
}
