#include "ui/StudioDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>

namespace pt {

void StudioDialog::editItem(qsizetype row, quint64 revision) {
    auto object = m_session.document().item(row);
    if (!object || revision != m_session.revision()) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("studioProperties"));
    dialog.setWindowTitle(QStringLiteral("编辑图元 · mil"));
    auto* form = new QFormLayout(&dialog);
    const auto number = [&](QString title, const char* name, int current, int low, int high) {
        auto* field = new QSpinBox(&dialog);
        field->setObjectName(QString::fromLatin1(name));
        field->setRange(low, high);
        field->setValue(current);
        form->addRow(title, field);
        return field;
    };
    const auto position = [&](QString title, QPoint& point, bool second = false) {
        auto* x = number(title + QStringLiteral(" X"), second ? "secondX" : "firstX", point.x(), 0, m_session.document().width);
        auto* y = number(title + QStringLiteral(" Y"), second ? "secondY" : "firstY", point.y(), 0, m_session.document().height);
        connect(x, &QSpinBox::valueChanged, &dialog, [&point](int v) { point.setX(v); });
        connect(y, &QSpinBox::valueChanged, &dialog, [&point](int v) { point.setY(v); });
    };
    const auto layer = [&](int& value) {
        auto* box = new QComboBox(&dialog);
        box->setObjectName(QStringLiteral("itemLayer"));
        box->addItem(QStringLiteral("顶层铜"), 1);
        box->addItem(QStringLiteral("底层铜"), 6);
        box->setCurrentIndex(box->findData(value));
        form->addRow(QStringLiteral("铜层"), box);
        connect(box, &QComboBox::currentIndexChanged, &dialog, [box, &value] { value = box->currentData().toInt(); });
    };
    const auto integer = [&](QString title, const char* name, int& value, int low, int high) {
        auto* field = number(title, name, value, low, high);
        connect(field, &QSpinBox::valueChanged, &dialog, [&value](int v) { value = v; });
    };
    if (auto* t = std::get_if<StudioItem>(&*object)) {
        position(QStringLiteral("起点"), t->start);
        position(QStringLiteral("终点"), t->end, true);
        integer(QStringLiteral("线宽"), "itemWidth", t->width, 1, 200);
        layer(t->layer);
    } else if (auto* h = std::get_if<StudioHole>(&*object)) {
        position(h->via ? QStringLiteral("过孔中心") : QStringLiteral("焊盘中心"), h->center);
        integer(QStringLiteral("外径"), "itemDiameter", h->diameter, 2, 400);
        integer(QStringLiteral("孔径"), "itemDrill", h->drill, 1, 399);
    } else if (auto* p = std::get_if<StudioPart>(&*object)) {
        position(QStringLiteral("第一脚"), p->origin);
        integer(QStringLiteral("电阻编号 R"), "itemNumber", p->number, 1, 999999);
        auto* angle = new QComboBox(&dialog);
        angle->addItems({QStringLiteral("0°"), QStringLiteral("90°"), QStringLiteral("180°"), QStringLiteral("270°")});
        angle->setCurrentIndex(p->turns);
        form->addRow(QStringLiteral("转角"), angle);
        connect(angle, &QComboBox::currentIndexChanged, &dialog, [p](int index) { p->turns = index; });
    } else if (auto* z = std::get_if<StudioZone>(&*object)) {
        position(QStringLiteral("左下角"), z->low);
        position(QStringLiteral("右上角"), z->high, true);
        layer(z->layer);
    }
    auto* message = new QLabel(&dialog);
    message->setObjectName(QStringLiteral("itemError"));
    form->addRow(message);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        QString error;
        if (m_session.replaceItem(row, revision, *object, &error)) dialog.accept();
        else message->setText(error);
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() == QDialog::Accepted) refresh();
}

}
