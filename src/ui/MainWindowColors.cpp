#include "ui/MainWindow.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QRegularExpression>
#include <cmath>

namespace pt {
namespace {
double luminance(QColor color) {
    const auto linear=[](double c) { return c<=0.04045 ? c/12.92 : std::pow((c+0.055)/1.055,2.4); };
    return 0.2126*linear(color.redF())+0.7152*linear(color.greenF())+0.0722*linear(color.blueF());
}
}

void MainWindow::menuColors() {
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("menuColorsDialog"));
    dialog.setWindowTitle(QStringLiteral("菜单配色 · 仅本窗口"));
    auto* form=new QFormLayout(&dialog);
    auto* custom=new QCheckBox(QStringLiteral("使用自定义颜色（取消勾选可恢复系统默认）"),&dialog);
    custom->setObjectName(QStringLiteral("customMenuColors"));
    custom->setChecked(!m_menuColors.isEmpty());
    form->addRow(custom);
    const QStringList initial=m_menuColors.isEmpty() ? QStringList{"#20354b","#f5fbff","#85b4d9","#101921"} : m_menuColors;
    const QStringList labels{QStringLiteral("背景"),QStringLiteral("文字"),QStringLiteral("边线"),QStringLiteral("阴影边")};
    QList<QLineEdit*> fields;
    for (int i=0;i<labels.size();++i) {
        auto* field=new QLineEdit(initial.at(i),&dialog);
        field->setObjectName(QStringLiteral("menuColor%1").arg(i));
        auto* pick=new QPushButton(labels.at(i)+QStringLiteral("…"),&dialog);
        pick->setObjectName(QStringLiteral("pickMenuColor%1").arg(i));
        pick->setAutoDefault(false);
        fields.append(field);
        form->addRow(pick,field);
        for (QWidget* w : QList<QWidget*>{field,pick}) {
            w->setEnabled(custom->isChecked());
            connect(custom,&QCheckBox::toggled,w,&QWidget::setEnabled);
        }
        connect(pick,&QPushButton::clicked,&dialog,[&,field,i] {
            const auto chosen=QColorDialog::getColor(QColor(field->text()),&dialog,labels.at(i),QColorDialog::DontUseNativeDialog);
            if (chosen.isValid()) field->setText(chosen.name());
        });
    }
    auto* sample=new QLabel(QStringLiteral("文件　　编辑　　移动　　放置　　设置"),&dialog);
    sample->setMinimumHeight(44);
    sample->setAlignment(Qt::AlignCenter);
    form->addRow(sample);
    auto* notice=new QLabel(&dialog);
    notice->setObjectName(QStringLiteral("menuColorStatus"));
    form->addRow(notice);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(QStringLiteral("应用"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    QStringList colors;
    const auto preview=[&] {
        colors.clear();
        const bool enabled=custom->isChecked();
        ok->setEnabled(!enabled);
        sample->setStyleSheet({});
        if (!enabled) { notice->setText(QStringLiteral("应用后恢复系统默认菜单。")); return; }
        static const QRegularExpression hex(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
        for (const auto* field : std::as_const(fields)) {
            if (!hex.match(field->text()).hasMatch()) {
                notice->setText(QStringLiteral("请选择颜色或按 #RRGGBB 输入六位色值。"));
                return;
            }
            colors.append(QColor(field->text()).name());
        }
        const auto a=luminance(QColor(colors[0])), b=luminance(QColor(colors[1]));
        const auto ratio=(qMax(a,b)+0.05)/(qMin(a,b)+0.05);
        if (ratio<4.5) { notice->setText(QStringLiteral("文字与背景对比度不足 4.5:1，不能应用。")); return; }
        sample->setStyleSheet(QStringLiteral("background:%1;color:%2;border:1px solid %3;border-right:3px solid %4;border-bottom:3px solid %4;")
            .arg(colors[0],colors[1],colors[2],colors[3]));
        notice->setText(QStringLiteral("对比度 %1:1。选中项反色显示，不影响画布。").arg(ratio,0,'f',2));
        ok->setEnabled(true);
    };
    for (auto* field : std::as_const(fields)) connect(field,&QLineEdit::textChanged,&dialog,preview);
    connect(custom,&QCheckBox::toggled,&dialog,preview);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    preview();
    if (dialog.exec()!=QDialog::Accepted || !ok->isEnabled()) return;
    m_menuColors=colors;
    QString css;
    if (!colors.isEmpty()) {
        const auto bg=QColor(colors[0]), fg=QColor(colors[1]);
        const auto faded=QColor((bg.red()+fg.red()*2)/3,(bg.green()+fg.green()*2)/3,(bg.blue()+fg.blue()*2)/3);
        css=QStringLiteral("QMenuBar,QMenu{background:%1;color:%2;} QMenuBar{border-bottom:1px solid %3;}"
            "QMenu{border:1px solid %3;border-right:3px solid %4;border-bottom:3px solid %4;}"
            "QMenuBar::item,QMenu::item{background:%1;color:%2;}"
            "QMenuBar::item:selected,QMenu::item:selected:enabled{background:%2;color:%1;}"
            "QMenu::item:disabled{color:%5;}").arg(colors[0],colors[1],colors[2],colors[3],faded.name());
    }
    menuBar()->setStyleSheet(css);
    for (auto* menu : std::as_const(m_menus)) menu->setStyleSheet(css);
}
}
