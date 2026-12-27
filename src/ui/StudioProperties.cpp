#include "ui/StudioDialog.h"
#include "ui/BoardRenderer.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

namespace pt {

void StudioDialog::editItem(qsizetype row, quint64 revision) {
    const auto selected = m_session.document().item(row);
    if (!selected || revision != m_session.revision()) return;
    showProperties(row, revision, *selected);
}

void StudioDialog::showProperties(qsizetype row, quint64 revision, StudioObject value, const QString& focus, const QString& preset) {
    auto* object = &value;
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
    const auto layer = [&](int& value, bool multi = false) {
        auto* box = new QComboBox(&dialog);
        box->setObjectName(QStringLiteral("itemLayer"));
        for (int i = 1; i <= 8; ++i) box->addItem(layerName(i), i);
        if (multi) box->addItem(QStringLiteral("多层"), 13);
        box->setCurrentIndex(box->findData(value));
        form->addRow(QStringLiteral("铜层"), box);
        connect(box, &QComboBox::currentIndexChanged, &dialog, [box, &value] { value = box->currentData().toInt(); });
    };
    const auto integer = [&](QString title, const char* name, int& value, int low, int high) {
        auto* field = number(title, name, value, low, high);
        connect(field, &QSpinBox::valueChanged, &dialog, [&value](int v) { value = v; });
    };
    if (auto* track = std::get_if<StudioItem>(object)) {
        position(QStringLiteral("起点"), track->start);
        position(QStringLiteral("终点"), track->end, true);
        integer(QStringLiteral("线宽"), "itemWidth", track->width, 1, 200);
        layer(track->layer);
    } else if (auto* h = std::get_if<StudioHole>(object)) {
        position(h->via ? QStringLiteral("过孔中心") : QStringLiteral("焊盘中心"), h->center);
        if (h->via) {
            integer(QStringLiteral("外径"), "itemDiameter", h->diameter, 2, 400);
            integer(QStringLiteral("孔径"), "itemDrill", h->drill, 1, 399);
        } else {
            auto* name = new QLineEdit(h->name, &dialog);
            name->setObjectName(QStringLiteral("padName"));
            name->setMaxLength(32);
            form->addRow(QStringLiteral("焊盘名"), name);
            connect(name, &QLineEdit::textChanged, &dialog, [h](const QString& v) { h->name = v; });
            auto* shape = new QComboBox(&dialog);
            shape->setObjectName(QStringLiteral("padShape"));
            shape->addItems({QStringLiteral("圆形 / 长圆"), QStringLiteral("矩形"), QStringLiteral("八角"), QStringLiteral("圆角矩形")});
            shape->setCurrentIndex(h->shape - 1);
            form->addRow(QStringLiteral("外形"), shape);
            connect(shape, &QComboBox::currentIndexChanged, &dialog, [h](int i) { h->shape = i + 1; });
            auto* x = number(QStringLiteral("X 尺寸"), "itemDiameter", h->diameter, 2, 400);
            auto* y = number(QStringLiteral("Y 尺寸"), "padHeight", h->sizeY(), 2, 400);
            auto* rotate = new QPushButton(QStringLiteral("旋转 90°（交换 X/Y）"), &dialog);
            rotate->setObjectName(QStringLiteral("padRotate"));
            form->addRow(rotate);
            connect(rotate, &QPushButton::clicked, &dialog, [x,y] {
                const int oldX = x->value(); x->setValue(y->value()); y->setValue(oldX);
            });
            auto* side = new QComboBox(&dialog);
            side->setObjectName(QStringLiteral("padLayer"));
            side->addItem(QStringLiteral("多层通孔"), 13);
            side->addItem(QStringLiteral("顶层贴片"), 1);
            side->addItem(QStringLiteral("底层贴片"), 6);
            side->setCurrentIndex(side->findData(h->layer));
            form->addRow(QStringLiteral("图层"), side);
            auto* drill = number(QStringLiteral("孔径"), "itemDrill", h->drill, 0, 399);
            drill->setEnabled(h->layer == 13);
            connect(side, &QComboBox::currentIndexChanged, &dialog, [side,drill] {
                const bool through = side->currentData().toInt() == 13;
                drill->setEnabled(through);
                drill->setValue(through ? 30 : 0);
            });
            const auto sync = [=] {
                h->diameter = x->value(); h->height = y->value();
                h->layer = side->currentData().toInt(); h->drill = drill->value();
            };
            for (auto* field : {x,y,drill}) connect(field, &QSpinBox::valueChanged, &dialog, sync);
            connect(side, &QComboBox::currentIndexChanged, &dialog, sync);
        }
    } else if (auto* p = std::get_if<StudioPart>(object)) {
        position(p->definition ? QStringLiteral("锚点") : QStringLiteral("第一脚"), p->origin);
        if (p->definition) {
            auto* ref = new QLineEdit(p->reference, &dialog);
            auto* comment = new QLineEdit(p->comment, &dialog);
            ref->setObjectName(QStringLiteral("itemReference"));
            comment->setObjectName(QStringLiteral("itemComment"));
            form->addRow(QStringLiteral("位号"), ref);
            form->addRow(QStringLiteral("备注"), comment);
            connect(ref, &QLineEdit::textChanged, &dialog, [p](const QString& v) { p->reference = v; });
            connect(comment, &QLineEdit::textChanged, &dialog, [p](const QString& v) { p->comment = v; });
        } else integer(QStringLiteral("电阻编号 R"), "itemNumber", p->number, 1, 999999);
        auto* angle = new QComboBox(&dialog);
        angle->addItems({QStringLiteral("0°"), QStringLiteral("90°"), QStringLiteral("180°"), QStringLiteral("270°")});
        angle->setObjectName(QStringLiteral("partAngle"));
        angle->setCurrentIndex(p->turns);
        if (p->definition) {
            auto* flip = new QCheckBox(QStringLiteral("翻面（顶底互换）"), &dialog);
            flip->setObjectName(QStringLiteral("partFlip"));
            flip->setChecked(p->flipped);
            form->addRow(flip);
            connect(flip, &QCheckBox::toggled, &dialog, [p,angle](bool on) {
                p->flipped = on;
                angle->setCurrentIndex((4 - p->turns) % 4);
            });
        }
        form->addRow(QStringLiteral("转角"), angle);
        connect(angle, &QComboBox::currentIndexChanged, &dialog, [p](int index) { p->turns = index; });
    } else if (auto* t = std::get_if<StudioText>(object)) {
        dialog.setWindowTitle(row < 0 ? QStringLiteral("放置文字 · mil") : QStringLiteral("编辑文字 · mil"));
        auto* edit = new QLineEdit(t->value, &dialog);
        edit->setObjectName(QStringLiteral("textValue"));
        edit->setPlaceholderText(QStringLiteral("1–32 个可打印 ASCII 字符"));
        form->addRow(QStringLiteral("正文"), edit);
        connect(edit, &QLineEdit::textChanged, &dialog, [t](const QString& v) { t->value = v; });
        position(QStringLiteral("锚点"), t->position);
        integer(QStringLiteral("字高"), "textHeight", t->height, 1, 1000);
        integer(QStringLiteral("线宽"), "itemWidth", t->stroke, 1, 200);
        auto* side = new QComboBox(&dialog);
        side->setObjectName(QStringLiteral("textLayer"));
        side->addItem(QStringLiteral("顶层丝印"), 7);
        side->addItem(QStringLiteral("底层丝印"), 8);
        for (int i = 1; i <= 6; ++i) side->addItem(layerName(i), i);
        side->setCurrentIndex(side->findData(t->layer));
        form->addRow(QStringLiteral("图层"), side);
        connect(side, &QComboBox::currentIndexChanged, &dialog, [side,t] { t->layer = side->currentData().toInt(); });
        auto* angle = new QComboBox(&dialog);
        angle->setObjectName(QStringLiteral("textAngle"));
        angle->addItems({QStringLiteral("0°"),QStringLiteral("90°"),QStringLiteral("180°"),QStringLiteral("270°")});
        angle->setCurrentIndex(t->direction);
        form->addRow(QStringLiteral("转角"), angle);
        connect(angle, &QComboBox::currentIndexChanged, &dialog, [t](int i) { t->direction = i; });
        auto* mirror = new QCheckBox(QStringLiteral("水平镜像"), &dialog);
        mirror->setObjectName(QStringLiteral("textMirror"));
        mirror->setChecked(t->mirrored);
        form->addRow(mirror);
        connect(mirror, &QCheckBox::toggled, &dialog, [t](bool on) { t->mirrored = on; });
    } else if (auto* a = std::get_if<StudioArc>(object)) {
        position(QStringLiteral("圆心"), a->center);
        integer(QStringLiteral("半径"), "arcRadius", a->radius, 1, 50000);
        integer(QStringLiteral("线宽"), "itemWidth", a->width, 1, 200);
        layer(a->layer, true);
        const QStringList quadrants{QStringLiteral("右上"), QStringLiteral("左上"), QStringLiteral("左下"), QStringLiteral("右下")};
        for (int i = 0; i < 4; ++i) {
            auto* quadrant = new QCheckBox(quadrants.at(i), &dialog);
            quadrant->setObjectName(QStringLiteral("arcQuadrant%1").arg(i+1));
            quadrant->setChecked(a->quadrants & (1 << i));
            form->addRow(QStringLiteral("第 %1 象限").arg(i+1), quadrant);
            connect(quadrant, &QCheckBox::toggled, &dialog, [a,i](bool on) {
                if (on) a->quadrants |= 1 << i;
                else a->quadrants &= ~(1 << i);
            });
        }
    } else if (auto* z = std::get_if<StudioZone>(object)) {
        position(QStringLiteral("左下角"), z->low);
        position(QStringLiteral("右上角"), z->high, true);
        if (z->layer == 12) form->addRow(new QLabel(QStringLiteral("禁布区 · 全信号层"), &dialog));
        else layer(z->layer);
    }
    auto* scope = new QComboBox(&dialog);
    scope->setObjectName(QStringLiteral("propertyScope"));
    scope->addItem(QStringLiteral("仅修改此对象"));
    if (row >= 0 && !m_session.document().matchingSizes(row,false).isEmpty()) {
        const QString key = std::holds_alternative<StudioItem>(*object) ? QStringLiteral("线宽")
            : std::holds_alternative<StudioText>(*object) ? QStringLiteral("字高") : QStringLiteral("孔径");
        scope->addItem(QStringLiteral("仅尺寸 · 原%1相同的 %2 项").arg(key).arg(m_session.document().matchingSizes(row,false).size()));
        scope->addItem(QStringLiteral("仅尺寸 · 全板同类 %1 项").arg(m_session.document().matchingSizes(row,true).size()));
        form->addRow(QStringLiteral("修改范围"),scope);
        auto* note = new QLabel(QStringLiteral("跨层，仅更新尺寸，不改坐标、图层、外形类别、编号或正文。"),&dialog);
        note->setWordWrap(true);
        form->addRow(note);
        note->hide();
        connect(scope,&QComboBox::currentIndexChanged,&dialog,[note](int i) { note->setVisible(i != 0); });
    } else scope->hide();
    auto* message = new QLabel(&dialog);
    message->setObjectName(QStringLiteral("itemError"));
    form->addRow(message);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        QString error;
        if (revision != m_session.revision()) { dialog.reject(); return; }
        const bool accepted = row < 0 ? m_session.addText(std::get<StudioText>(*object), &error)
            : scope->currentIndex() ? m_session.changeSizes(row,revision,*object,scope->currentIndex()==2,&error)
            : m_session.replaceItem(row, revision, *object, &error);
        if (accepted) dialog.accept();
        else message->setText(error);
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!focus.isEmpty()) {
        auto* field = dialog.findChild<QWidget*>(focus);
        if (!field || !field->isEnabled()) { m_status->setText(QStringLiteral("该图元没有可编辑的请求属性。")); return; }
        if (!preset.isEmpty()) {
            if (auto* input=qobject_cast<QLineEdit*>(field)) {
                if (preset.size()>input->maxLength()) { m_status->setText(QStringLiteral("宏文字超过字段长度。")); return; }
                input->setText(preset);
            } else if (auto* numberBox=qobject_cast<QSpinBox*>(field)) {
                bool ok=false;
                const int n=preset.toInt(&ok);
                if (!ok || n<numberBox->minimum() || n>numberBox->maximum()) {
                    m_status->setText(QStringLiteral("宏参数超出该字段范围。")); return;
                }
                numberBox->setValue(n);
            } else if (auto* box=qobject_cast<QComboBox*>(field)) {
                const int index=box->findData(preset.toInt());
                if (index<0) { m_status->setText(QStringLiteral("该图元不支持指定图层。")); return; }
                box->setCurrentIndex(index);
            } else return;
            message->setText(QStringLiteral("已按宏预填，尚未修改板图。请核对范围后确认。"));
            buttons->button(QDialogButtonBox::Ok)->setAutoDefault(false);
            buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
        }
        field->setFocus();
        if (auto* input = qobject_cast<QLineEdit*>(field)) input->selectAll();
        if (auto* numberBox = qobject_cast<QSpinBox*>(field)) numberBox->selectAll();
    }
    if (dialog.exec() == QDialog::Accepted) refresh();
}

}
