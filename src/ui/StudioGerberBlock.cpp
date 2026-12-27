#include "ui/StudioGerberBlock.h"
#include "io/NewFile.h"
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <cmath>

namespace pt {
std::optional<QList<PlotOperation>> editPlotBlock(QWidget* parent,const GerberPlot& source,const GerberPlot& working) {
    using Action=PlotBlockAction;
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("光绘块 · 仅处理完整图元"));
    dialog.setObjectName(QStringLiteral("plotBlockDialog"));
    auto* form=new QGridLayout(&dialog);
    auto* mode=new QComboBox(&dialog);
    mode->setObjectName(QStringLiteral("plotBlockMode"));
    mode->addItems({QStringLiteral("移动框内"),QStringLiteral("复制框内"),QStringLiteral("删除框内"),
                    QStringLiteral("删除框外"),QStringLiteral("另存框内光绘块"),QStringLiteral("插入已有光绘块")});
    form->addWidget(mode,0,0,1,3);
    auto* read=new QPushButton(QStringLiteral("选择块文件…"),&dialog);
    read->setObjectName(QStringLiteral("plotReadBlock"));
    form->addWidget(read,0,3);
    const double unit=source.metric ? 1.0 : 25.4;
    const auto field=[&](const char* id,const QString& label,double value,int row,int col) {
        auto* spin=new QDoubleSpinBox(&dialog);
        spin->setDecimals(6);
        spin->setRange(-19999.999999,19999.999999);
        spin->setObjectName(QString::fromLatin1(id));
        spin->setValue(value);
        spin->setSuffix(source.metric ? QStringLiteral(" mm") : QStringLiteral(" in"));
        form->addWidget(new QLabel(label),row,col);
        form->addWidget(spin,row,col+1);
        return spin;
    };
    const auto bounds=working.bounds;
    const auto lower=[&](double v) { return std::floor(v/unit*1e6)/1e6; };
    const auto upper=[&](double v) { return std::ceil(v/unit*1e6)/1e6; };
    auto* left=field("blockLeft",QStringLiteral("左"),lower(bounds.left()),1,0);
    auto* right=field("blockRight",QStringLiteral("右"),upper(bounds.right()),1,2);
    auto* bottom=field("blockBottom",QStringLiteral("下"),lower(bounds.top()),2,0);
    auto* top=field("blockTop",QStringLiteral("上"),upper(bounds.bottom()),2,2);
    auto* dx=field("blockDx",QStringLiteral("偏移 X"),0,3,0);
    auto* dy=field("blockDy",QStringLiteral("偏移 Y"),0,3,2);
    form->addWidget(new QLabel(QStringLiteral("按含光圈的图元外框判定，跨边界保留。\n块保留原坐标；复制和插入追加在末尾，清除极性可能扣掉已有图形。")),4,0,1,4);
    auto* status=new QLabel(&dialog);
    status->setObjectName(QStringLiteral("plotBlockStatus"));
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    form->addWidget(status,5,0,1,4);
    auto* confirm=new QPushButton(&dialog);
    confirm->setObjectName(QStringLiteral("plotBlockApply"));
    auto* cancel=new QPushButton(QStringLiteral("取消"),&dialog);
    for (auto* button : {confirm,read,cancel}) button->setAutoDefault(false);
    form->addWidget(confirm,6,1);
    form->addWidget(cancel,6,3);
    GerberPlot imported;
    QString name;
    PlotBlock plan;
    const auto action=[&] { return static_cast<Action>(mode->currentIndex()); };
    const auto update=[&] {
        const auto op=action();
        const bool insert=op==Action::Read;
        read->setEnabled(insert);
        for (auto* spin : {left,right,bottom,top}) spin->setEnabled(!insert);
        for (auto* spin : {dx,dy}) spin->setEnabled(insert || op==Action::Move || op==Action::Copy);
        confirm->setText(op==Action::Write ? QStringLiteral("另存新块…") : QStringLiteral("应用到副本"));
        const QRectF region(QPointF(left->value(),bottom->value())*unit,QPointF(right->value(),top->value())*unit);
        plan=preparePlotBlock(source,working,op,region,qRound64(dx->value()*1e6),qRound64(dy->value()*1e6),&imported);
        if (insert && !imported.error.isEmpty()) plan.error=imported.error;
        confirm->setEnabled(plan.error.isEmpty());
        const auto info=QStringLiteral("涉及 %1 个图元（清除 %2），跨界保留 %3，结果 %4 个。")
            .arg(plan.affected).arg(plan.clears).arg(plan.crossing).arg(plan.operations.size());
        status->setText((insert && !name.isEmpty() ? name+QStringLiteral("：") : QString())+(plan.error.isEmpty() ? info : plan.error));
    };
    for (auto* spin : {left,right,bottom,top,dx,dy}) QObject::connect(spin,&QDoubleSpinBox::valueChanged,&dialog,update);
    QObject::connect(mode,&QComboBox::currentIndexChanged,&dialog,update);
    QObject::connect(read,&QPushButton::clicked,&dialog,[&] {
        const auto path=QFileDialog::getOpenFileName(&dialog,QStringLiteral("打开光绘块"),{},QStringLiteral("Gerber (*.gbr)"));
        if (path.isEmpty()) return;
        name=QFileInfo(path).fileName();
        imported={};
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) imported.error=file.errorString();
        else {
            const auto data=file.read(GerberPlot::maxBytes+1);
            if (file.error()!=QFile::NoError) imported.error=file.errorString();
            else imported=GerberPlot::parse(data);
        }
        update();
    });
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(confirm,&QPushButton::clicked,&dialog,[&] {
        if (!plan.error.isEmpty()) return;
        if (action()!=Action::Write) { dialog.accept(); return; }
        QByteArray bytes;
        const auto checked=source.rebuild(plan.operations,&bytes);
        if (!checked.error.isEmpty()) { status->setText(checked.error); return; }
        auto path=QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存光绘块"),{},QStringLiteral("Gerber (*.gbr)"));
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path+=QStringLiteral(".gbr");
        const auto error=writeNewFile(path,QStringLiteral("gbr"),bytes);
        if (!error.isEmpty()) { status->setText(error); return; }
        dialog.accept();
    });
    update();
    if (dialog.exec()!=QDialog::Accepted || action()==Action::Write) return std::nullopt;
    return plan.operations;
}
}
