#include "ui/StudioDialog.h"
#include "application/StudioDefaults.h"
#include "io/NewFile.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>

namespace pt {

void StudioDialog::placementDefaults() {
    auto* grid = findChild<QComboBox*>(QStringLiteral("studioGrid"));
    auto* outer = findChild<QSpinBox*>(QStringLiteral("studioOuter"));
    auto* drill = findChild<QSpinBox*>(QStringLiteral("studioHole"));
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("放置默认值 · mil"));
    dialog.setObjectName(QStringLiteral("placementDefaults"));
    auto* form = new QFormLayout(&dialog);
    auto* note = new QLabel(QStringLiteral("仅影响后续放置。圆角布线始终沿用走线宽度。\n另存只保存本页参数，载入后需点“应用”。"), &dialog);
    form->addRow(note);
    const auto field = [&](const QString& label, const QString& id, int low, int high) {
        auto* box = new QSpinBox(&dialog);
        box->setObjectName(id);
        box->setRange(low, high);
        form->addRow(label, box);
        return box;
    };
    auto* snap = field(QStringLiteral("吸附网格"), "defaultGrid", 1, 1000);
    auto* track = field(QStringLiteral("线宽"), "defaultTrack", 1, 200);
    auto* diameter = field(QStringLiteral("通孔外径 / 贴片边长"), "defaultOuter", 2, 400);
    auto* hole = field(QStringLiteral("孔径"), "defaultDrill", 1, 399);
    auto* arc = field(QStringLiteral("独立圆弧线宽"), "defaultArc", 0, 200);
    arc->setSpecialValueText(QStringLiteral("跟随走线"));
    auto* height = field(QStringLiteral("自由文字字高"), "defaultTextHeight", 1, 1000);
    auto* stroke = field(QStringLiteral("自由文字线宽"), "defaultTextStroke", 1, 200);
    auto* message = new QLabel(&dialog);
    message->setTextFormat(Qt::PlainText);
    message->setWordWrap(true);
    form->addRow(message);
    const auto read = [&] {
        return StudioDefaults{snap->value(), track->value(), diameter->value(), hole->value(),
                              arc->value(), height->value(), stroke->value()};
    };
    const auto fill = [&](const StudioDefaults& values) {
        snap->setValue(values.grid);
        track->setValue(values.track);
        diameter->setValue(values.outer);
        hole->setValue(values.drill);
        arc->setValue(values.arc);
        height->setValue(values.textHeight);
        stroke->setValue(values.textStroke);
        message->clear();
    };
    fill({grid->currentData().toInt(), m_trackWidth->value(), outer->value(), drill->value(),
          m_arcWidth, m_textHeight, m_textStroke});
    auto* files = new QDialogButtonBox(&dialog);
    auto* load = files->addButton(QStringLiteral("载入…"), QDialogButtonBox::ActionRole);
    auto* save = files->addButton(QStringLiteral("另存…"), QDialogButtonBox::ActionRole);
    auto* reset = files->addButton(QStringLiteral("恢复初始值"), QDialogButtonBox::ResetRole);
    load->setObjectName(QStringLiteral("defaultsLoad"));
    save->setObjectName(QStringLiteral("defaultsSave"));
    reset->setObjectName(QStringLiteral("defaultsReset"));
    form->addRow(files);
    const auto filter = QStringLiteral("PT Renew 放置参数 (*.ptdefaults)");
    connect(reset, &QPushButton::clicked, &dialog, [&] { fill({}); });
    connect(load, &QPushButton::clicked, &dialog, [&] {
        QFile file(QFileDialog::getOpenFileName(&dialog, QStringLiteral("载入放置参数"), {}, filter));
        if (file.fileName().isEmpty()) return;
        if (!file.open(QIODevice::ReadOnly)) { message->setText(file.errorString()); return; }
        const auto values = StudioDefaults::decode(file.read(StudioDefaults::maxBytes + 1));
        if (file.error() != QFile::NoError) { message->setText(file.errorString()); return; }
        if (!values) { message->setText(QStringLiteral("放置参数文件无效或超过 4 KiB。")); return; }
        fill(*values);
    });
    connect(save, &QPushButton::clicked, &dialog, [&] {
        const auto values = read();
        if (const auto error = values.validate(); !error.isEmpty()) { message->setText(error); return; }
        auto path = QFileDialog::getSaveFileName(&dialog, QStringLiteral("另存放置参数"), {}, filter);
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".ptdefaults");
        const auto error = writeNewFile(path, QStringLiteral("ptdefaults"), values.encode());
        message->setText(error.isEmpty() ? QStringLiteral("已另存放置参数。") : error);
    });
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用"));
    buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("defaultsApply"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const auto error = read().validate();
        if (error.isEmpty()) dialog.accept();
        else message->setText(error);
    });
    if (dialog.exec() != QDialog::Accepted) return;
    const auto values = read();
    selectSnapGrid(values.grid);
    m_trackWidth->setValue(values.track);
    outer->setValue(values.outer);
    drill->setValue(values.drill);
    m_arcWidth = values.arc;
    m_textHeight = values.textHeight;
    m_textStroke = values.textStroke;
}

}
