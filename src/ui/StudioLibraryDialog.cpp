#include "ui/StudioDialog.h"
#include "io/LegacyLibraryReader.h"
#include "io/StudioCatalog.h"
#include "io/NewFile.h"
#include <QListWidget>
#include <QMessageBox>
#include "ui/BoardCanvas.h"
#include "ui/NetlistBrowser.h"
#include "io/LegacyPcbReader.h"
#include <QSpinBox>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace pt {
namespace {
bool editCatalogArtwork(QWidget* parent,CatalogItem& item) {
    const auto original=catalogPreview(item);
    if (!original) return false;
    const auto entries=catalogArtwork(item);
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("artEditor"));
    dialog.setWindowTitle(QStringLiteral("封装丝印 · ")+item.name);
    auto* form=new QFormLayout(&dialog);
    auto* choice=new QComboBox(&dialog);
    choice->setObjectName(QStringLiteral("artChoice"));
    auto* type=new QComboBox(&dialog);
    type->setObjectName(QStringLiteral("artType"));
    type->addItem(QStringLiteral("直线"),int(PrimitiveKind::Track));
    type->addItem(QStringLiteral("矩形填充"),int(PrimitiveKind::Fill));
    type->addItem(QStringLiteral("圆弧"),int(PrimitiveKind::Arc));
    for (const auto& art : entries) choice->addItem(QStringLiteral("%1 · 层 %2 · %3 · (%4, %5)")
        .arg(choice->count()+1).arg(art.layer).arg(type->itemText(type->findData(int(art.kind)))).arg(art.start.x()).arg(art.start.y()));
    choice->addItem(QStringLiteral("新增丝印图元"));
    form->addRow(QStringLiteral("选择图元"),choice);
    form->addRow(QStringLiteral("类型"),type);
    auto* layer=new QComboBox(&dialog);
    layer->setObjectName(QStringLiteral("artLayer"));
    layer->addItems({QStringLiteral("顶层丝印"),QStringLiteral("底层丝印")});
    form->addRow(QStringLiteral("图层"),layer);
    const auto pair=[&](const QString& title,const char* idX,const char* idY) {
        auto* row=new QWidget(&dialog);
        auto* layout=new QHBoxLayout(row);
        layout->setContentsMargins(0,0,0,0);
        auto* x=new QSpinBox(row); auto* y=new QSpinBox(row);
        x->setObjectName(QString::fromLatin1(idX)); y->setObjectName(QString::fromLatin1(idY));
        for (auto* field : {x,y}) { field->setRange(-32768,32767); layout->addWidget(field); }
        form->addRow(title,row);
        return qMakePair(x,y);
    };
    const auto a=pair(QStringLiteral("起点／圆心 X、Y"),"artX","artY");
    const auto b=pair(QStringLiteral("终点 X、Y"),"artEndX","artEndY");
    const auto spin=[&](const char* id,const QString& title,int max) {
        auto* input=new QSpinBox(&dialog);
        input->setObjectName(QString::fromLatin1(id)); input->setRange(1,max);
        form->addRow(title,input);
        return input;
    };
    auto* width=spin("artWidth",QStringLiteral("线宽 (mil)"),65535);
    auto* radius=spin("artRadius",QStringLiteral("半径 (mil)"),65535);
    auto* mask=spin("artMask",QStringLiteral("象限掩码 (1–15)"),15);
    auto* drop=new QCheckBox(QStringLiteral("移除选中丝印"),&dialog);
    drop->setObjectName(QStringLiteral("artRemove"));
    form->addRow(drop);
    auto* canvas=new BoardCanvas(&dialog);
    canvas->setMinimumSize(520,250);
    form->addRow(canvas);
    auto* message=new QLabel(&dialog);
    message->setObjectName(QStringLiteral("artStatus"));
    message->setWordWrap(true);
    message->setMinimumHeight(message->fontMetrics().lineSpacing()*2);
    form->addRow(message);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("artConfirm"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    bool loading=false;
    CatalogItem next;
    const auto index=[&] { return choice->currentIndex()==entries.size() ? -1 : choice->currentIndex(); };
    const auto update=[&] {
        if (loading) return;
        const bool remove=drop->isChecked();
        const auto kind=PrimitiveKind(type->currentData().toInt());
        for (auto* field : QList<QWidget*>{type,layer,a.first,a.second}) field->setEnabled(!remove);
        b.first->parentWidget()->setEnabled(!remove && kind!=PrimitiveKind::Arc);
        width->setEnabled(!remove && kind!=PrimitiveKind::Fill);
        for (auto* field : {radius,mask}) field->setEnabled(!remove && kind==PrimitiveKind::Arc);
        std::optional<CatalogArtwork> art;
        if (!remove) art=CatalogArtwork{kind,layer->currentIndex()+7,{a.first->value(),a.second->value()},
            {b.first->value(),b.second->value()},width->value(),radius->value(),mask->value()};
        next=item;
        const auto reason=changeCatalogArtwork(next,index(),art);
        canvas->setDocument(reason.isEmpty() ? catalogPreview(next) : original);
        ok->setText(remove ? QStringLiteral("确认移除") : index()<0 ? QStringLiteral("确认新增") : QStringLiteral("确认修改"));
        ok->setEnabled(reason.isEmpty());
        message->setText(reason.isEmpty() ? QStringLiteral("预览为修改后的封装。局部坐标单位 mil，象限右上 1、左上 2、左下 4、右下 8。请核对引脚间距。")
                                         : reason+QStringLiteral(" 当前显示原封装。"));
    };
    const auto load=[&] {
        loading=true;
        const auto art=index()<0 ? CatalogArtwork{} : entries.at(index());
        drop->setChecked(false); drop->setEnabled(index()>=0 && item.count>1);
        type->setCurrentIndex(type->findData(int(art.kind))); layer->setCurrentIndex(art.layer-7);
        a.first->setValue(art.start.x()); a.second->setValue(art.start.y());
        b.first->setValue(art.end.x()); b.second->setValue(art.end.y());
        width->setValue(art.width); radius->setValue(art.radius); mask->setValue(art.quadrants);
        loading=false; update();
    };
    QObject::connect(choice,&QComboBox::currentIndexChanged,&dialog,load);
    for (auto* field : {type,layer}) QObject::connect(field,&QComboBox::currentIndexChanged,&dialog,update);
    for (auto* field : {a.first,a.second,b.first,b.second,width,radius,mask}) QObject::connect(field,&QSpinBox::valueChanged,&dialog,update);
    QObject::connect(drop,&QCheckBox::toggled,&dialog,update);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    load();
    if (dialog.exec()!=QDialog::Accepted || !ok->isEnabled()) return false;
    item=std::move(next);
    return true;
}

bool editCatalogPin(QWidget* parent,CatalogItem& item) {
    const auto original=catalogPreview(item);
    if (!original) return false;
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("catalogPinEditor"));
    dialog.setWindowTitle(QStringLiteral("封装引脚 · ")+item.name);
    auto* form=new QFormLayout(&dialog);
    auto* choice=new QComboBox(&dialog);
    choice->setObjectName(QStringLiteral("pinChoice"));
    for (const auto& pin : original->pads) choice->addItem(QStringLiteral("%1 · (%2, %3)").arg(pin.name).arg(pin.center.x()).arg(pin.center.y()));
    choice->addItem(QStringLiteral("新增引脚"));
    form->addRow(QStringLiteral("原引脚"),choice);
    auto* name=new QLineEdit(&dialog);
    name->setObjectName(QStringLiteral("pinName"));
    form->addRow(QStringLiteral("脚号"),name);
    auto* layer=new QComboBox(&dialog);
    layer->setObjectName(QStringLiteral("pinLayer"));
    layer->addItem(QStringLiteral("多层通孔"),13);
    layer->addItem(QStringLiteral("顶层贴片"),1);
    layer->addItem(QStringLiteral("底层贴片"),6);
    auto* shape=new QComboBox(&dialog);
    shape->setObjectName(QStringLiteral("pinShape"));
    shape->addItems({QStringLiteral("圆形／长圆"),QStringLiteral("矩形"),QStringLiteral("八角"),QStringLiteral("圆角矩形")});
    form->addRow(QStringLiteral("层"),layer);
    form->addRow(QStringLiteral("形状"),shape);
    const auto spin=[&](const char* id,const QString& title,int lo,int hi) {
        auto* field=new QSpinBox(&dialog);
        field->setObjectName(QString::fromLatin1(id));
        field->setRange(lo,hi);
        form->addRow(title,field);
        return field;
    };
    auto* x=spin("pinX",QStringLiteral("局部 X (mil)"),-32768,32767);
    auto* y=spin("pinY",QStringLiteral("局部 Y (mil)"),-32768,32767);
    auto* width=spin("pinWidth",QStringLiteral("宽 (mil)"),2,400);
    auto* height=spin("pinHeight",QStringLiteral("高 (mil)"),2,400);
    auto* drill=spin("pinDrill",QStringLiteral("孔径 (mil)"),0,399);
    auto* drop=new QCheckBox(QStringLiteral("移除选中引脚及其脚号"),&dialog);
    drop->setObjectName(QStringLiteral("pinRemove"));
    form->addRow(drop);
    auto* view=new BoardCanvas(&dialog);
    view->setMinimumSize(500,210);
    form->addRow(view);
    auto* status=new QLabel(&dialog);
    status->setObjectName(QStringLiteral("pinStatus"));
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setMinimumHeight(status->fontMetrics().lineSpacing()*2);
    form->addRow(status);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName(QStringLiteral("pinConfirm"));
    ok->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    form->addRow(buttons);
    CatalogItem next;
    bool loading=false;
    const auto index=[&] { return choice->currentIndex()==original->pads.size() ? -1 : choice->currentIndex(); };
    const auto update=[&] {
        if (loading) return;
        const bool remove=drop->isChecked();
        for (auto* widget : QList<QWidget*>{name,layer,shape,x,y,width,height}) widget->setEnabled(!remove);
        drill->setEnabled(!remove && layer->currentData().toInt()==13);
        std::optional<Pad> pin;
        if (!remove) pin=Pad{QPointF(x->value(),y->value()),width->value(),height->value(),shape->currentIndex()+1,
            drill->isEnabled() ? drill->value() : 0,0,layer->currentData().toInt(),name->text()};
        next=item;
        const auto error=changeCatalogPin(next,index(),pin);
        ok->setText(remove ? QStringLiteral("确认移除") : index()<0 ? QStringLiteral("确认新增") : QStringLiteral("确认修改"));
        ok->setEnabled(error.isEmpty());
        view->setDocument(error.isEmpty() ? catalogPreview(next) : original);
        status->setText(error.isEmpty() ? QStringLiteral("预览为修改后的封装，仅更新库副本。请复核脚号、间距及网表对应关系。")
                                       : error+QStringLiteral(" 当前显示原封装。"));
    };
    const auto load=[&] {
        loading=true;
        const auto p=index()<0 ? Pad{{},80,80,1,30,0,13,QString()} : original->pads.at(index());
        drop->setChecked(false);
        drop->setEnabled(index()>=0 && original->pads.size()>1);
        name->setText(p.name); x->setValue(int(p.center.x())); y->setValue(int(p.center.y()));
        width->setValue(p.width); height->setValue(p.height); drill->setValue(p.drill);
        shape->setCurrentIndex(p.shape-1); layer->setCurrentIndex(layer->findData(p.layer));
        loading=false;
        update();
    };
    QObject::connect(choice,&QComboBox::currentIndexChanged,&dialog,load);
    QObject::connect(name,&QLineEdit::textChanged,&dialog,update);
    QObject::connect(shape,&QComboBox::currentIndexChanged,&dialog,update);
    QObject::connect(layer,&QComboBox::currentIndexChanged,&dialog,[&] {
        if (loading) return;
        drill->setValue(layer->currentData().toInt()==13 ? 30 : 0);
        update();
    });
    for (auto* field : {x,y,width,height,drill}) QObject::connect(field,&QSpinBox::valueChanged,&dialog,update);
    QObject::connect(drop,&QCheckBox::toggled,&dialog,update);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    load();
    if (dialog.exec()!=QDialog::Accepted || !ok->isEnabled()) return false;
    item=std::move(next);
    return true;
}
}

void StudioDialog::manageLibrary() { manageCatalog(this); }

void StudioDialog::manageCatalog(QWidget* parent,bool adding) {
    class Manager final : public QDialog {
    public:
        using QDialog::QDialog;
        bool dirty = false;
        void reject() override {
            if (dirty && QMessageBox::question(this,QStringLiteral("库副本未保存"),QStringLiteral("放弃当前库副本的编辑？原库不受影响。"),
                    QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
            QDialog::reject();
        }
    } dialog(parent);
    dialog.setWindowTitle(adding ? QStringLiteral("添加封装 · 只另存新 LIB") : QStringLiteral("库维护 · 只另存新 LIB"));
    dialog.setObjectName(QStringLiteral("catalogManager"));
    dialog.resize(820,540);
    auto* form=new QFormLayout(&dialog);
    auto* top=new QHBoxLayout;
    auto* bottom=new QHBoxLayout;
    const auto button = [&](QHBoxLayout* line, const char* id, const QString& title) {
        auto* b=new QPushButton(title,&dialog);
        b->setObjectName(QString::fromLatin1(id));
        b->setAutoDefault(false);
        line->addWidget(b);
        return b;
    };
    auto* create=button(top,"catalogNew",QStringLiteral("添加新封装…"));
    auto* merge=button(top,"catalogMerge",QStringLiteral("打开 / 合并 LIB…"));
    auto* choose=button(top,"catalogPick",QStringLiteral("按名称合并…"));
    auto* undo=button(top,"catalogUndo",QStringLiteral("撤销"));
    auto* save=button(top,"catalogSave",QStringLiteral("紧凑另存新库…"));
    form->addRow(top);
    auto* content=new QHBoxLayout;
    auto* list=new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("catalogEntries"));
    auto* canvas=new BoardCanvas(&dialog);
    canvas->setMinimumSize(430,300);
    content->addWidget(list,1); content->addWidget(canvas,2);
    form->addRow(content);
    auto* name=new QLineEdit(&dialog);
    name->setObjectName(QStringLiteral("catalogName"));
    bottom->addWidget(name);
    auto* pins=button(bottom,"catalogPins",QStringLiteral("编辑引脚…"));
    auto* artwork=button(bottom,"catalogArtwork",QStringLiteral("编辑丝印…"));
    artwork->setEnabled(false);
    pins->setEnabled(false);
    auto* rename=button(bottom,"catalogRename",QStringLiteral("修改名称"));
    auto* remove=button(bottom,"catalogRemove",QStringLiteral("从副本移除"));
    form->addRow(bottom);
    auto* info=new QLabel(&dialog);
    info->setObjectName(QStringLiteral("catalogStatus"));
    info->setWordWrap(true);
    info->setTextFormat(Qt::PlainText);
    form->addRow(info);
    QList<CatalogItem> items;
    QList<QList<CatalogItem>> history;
    QByteArray saved;
    std::shared_ptr<const FootprintLibrary> snapshot;
    connect(list,&QListWidget::currentRowChanged,&dialog,[&](int row) {
        const bool valid = snapshot && row>=0 && row<items.size();
        name->setText(valid ? items.at(row).name : QString());
        canvas->setDocument(valid ? snapshot->entries.at(row).preview : nullptr);
        pins->setEnabled(valid);
        artwork->setEnabled(valid);
        rename->setEnabled(valid); remove->setEnabled(valid && items.size()>1);
    });
    const auto redraw=[&](int index) {
        const auto output=encodeCatalog(items);
        snapshot=LegacyLibraryReader::parse(output.bytes).library;
        dialog.dirty=output.bytes!=saved;
        list->clear();
        for (const auto& item:std::as_const(items)) list->addItem(item.name+QStringLiteral(" · %1 项").arg(item.count));
        list->setCurrentRow(qMin(index,int(items.size())-1));
        create->setEnabled(items.size()<LegacyLibraryReader::directorySlots);
        undo->setEnabled(!history.isEmpty()); save->setEnabled(snapshot!=nullptr);
        name->setEnabled(snapshot!=nullptr); rename->setEnabled(snapshot!=nullptr); remove->setEnabled(items.size()>1);
        info->setText(QStringLiteral("%1 个封装 · %2。另存时重新排列有效条目，不保留空槽残留和空隙。")
            .arg(items.size()).arg(dialog.dirty ? QStringLiteral("副本已修改") : QStringLiteral("无未保存编辑")));
    };
    const auto change=[&](QList<CatalogItem> next,int row) {
        const auto check=encodeCatalog(next);
        if (!check.error.isEmpty()) { info->setText(check.error); return; }
        if (history.size()>=64) history.removeFirst();
        history.append(items); items=std::move(next); redraw(row);
    };
    connect(create,&QPushButton::clicked,&dialog,[&] {
        QDialog wizard(&dialog);
        wizard.setObjectName(QStringLiteral("catalogNewDialog"));
        wizard.setWindowTitle(QStringLiteral("添加新封装 · 建立首脚"));
        auto* setup=new QFormLayout(&wizard);
        auto* title=new QLineEdit(&wizard);
        title->setObjectName(QStringLiteral("newFootprintName"));
        title->setPlaceholderText(QStringLiteral("1–15 个非空格 ASCII 字符"));
        setup->addRow(QStringLiteral("封装名称"),title);
        setup->addRow(new QLabel(QStringLiteral("将在局部原点建立 1 脚，初始为 80/30 mil 圆形通孔。\n添加后可用“编辑引脚”调整首脚并继续添加。"),&wizard));
        auto* message=new QLabel(&wizard);
        message->setObjectName(QStringLiteral("newFootprintStatus"));
        message->setMinimumSize(420,message->fontMetrics().lineSpacing()*3);
        connect(title,&QLineEdit::textChanged,message,&QLabel::clear);
        message->setTextFormat(Qt::PlainText);
        message->setWordWrap(true);
        setup->addRow(message);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&wizard);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("添加到副本"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        setup->addRow(buttons);
        QList<CatalogItem> candidate;
        connect(buttons,&QDialogButtonBox::rejected,&wizard,&QDialog::reject);
        connect(buttons,&QDialogButtonBox::accepted,&wizard,[&] {
            candidate=items;
            const auto reason=addCatalogFootprint(candidate,title->text());
            if (!reason.isEmpty()) { message->setText(reason); return; }
            wizard.accept();
        });
        if (wizard.exec()==QDialog::Accepted) change(std::move(candidate),int(items.size()));
    });
    connect(artwork,&QPushButton::clicked,&dialog,[&] {
        const auto row=list->currentRow();
        if (row<0 || row>=items.size()) return;
        auto next=items;
        if (editCatalogArtwork(&dialog,next[row])) change(std::move(next),row);
    });
    connect(pins,&QPushButton::clicked,&dialog,[&] {
        const auto row=list->currentRow();
        if (row<0 || row>=items.size()) return;
        auto next=items;
        if (editCatalogPin(&dialog,next[row])) change(std::move(next),row);
    });
    connect(merge,&QPushButton::clicked,&dialog,[&] {
        const auto path=QFileDialog::getOpenFileName(&dialog,QStringLiteral("选择完整库"),{},QStringLiteral("封装库 (*.lib *.LIB)"));
        if (path.isEmpty()) return;
        const auto read=LegacyLibraryReader::readFile(path);
        if (!read.succeeded()) { info->setText(read.error); return; }
        auto next=items;
        const auto reason=mergeCatalog(next,read.library->sourceBytes);
        if (!reason.isEmpty()) { info->setText(reason); return; }
        if (items.isEmpty()) { items=std::move(next);saved=encodeCatalog(items).bytes;redraw(0); }
        else change(next,int(items.size()));
    });
    connect(choose,&QPushButton::clicked,&dialog,[&] {
        const auto path=QFileDialog::getOpenFileName(&dialog,QStringLiteral("选择封装来源库"),{},QStringLiteral("封装库 (*.lib *.LIB)"));
        if (path.isEmpty()) return;
        const auto read=LegacyLibraryReader::readFile(path);
        if (!read.succeeded()) { info->setText(read.error); return; }
        if (read.library->entries.isEmpty()) { info->setText(QStringLiteral("源库没有可选择的封装。")); return; }
        QDialog picker(&dialog);
        picker.setObjectName(QStringLiteral("catalogPicker"));
        picker.setWindowTitle(QStringLiteral("合并一个封装 · ")+QFileInfo(path).fileName());
        auto* layout=new QFormLayout(&picker);
        auto* query=new QComboBox(&picker);
        query->setObjectName(QStringLiteral("catalogSourceName"));
        query->setEditable(true);
        query->setInsertPolicy(QComboBox::NoInsert);
        query->setCompleter(nullptr);
        for (const auto& e : read.library->entries) query->addItem(e.name);
        layout->addRow(QStringLiteral("选择或输入完整名称"),query);
        auto* view=new BoardCanvas(&picker);
        view->setMinimumSize(540,260);
        layout->addRow(view);
        auto* status=new QLabel(&picker);
        status->setObjectName(QStringLiteral("catalogSourceInfo"));
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        layout->addRow(status);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&picker);
        auto* ok=buttons->button(QDialogButtonBox::Ok);
        ok->setObjectName(QStringLiteral("catalogAppend"));
        ok->setText(QStringLiteral("只追加此封装"));
        ok->setAutoDefault(false);
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
        layout->addRow(buttons);
        QList<CatalogItem> next;
        const auto preview=[&] {
            next=items;
            const auto reason=mergeFootprint(next,*read.library,query->currentText());
            ok->setEnabled(false);
            view->setDocument({});
            if (!reason.isEmpty()) { status->setText(reason); return; }
            for (const auto& e : read.library->entries) if (e.name==next.last().name) {
                view->setDocument(e.preview);
                status->setText(QStringLiteral("源槽 %1 · %2 · %3 个图元 · %4 条物理记录。只复制本项有效成员，保留原库。")
                    .arg(e.slot+1).arg(e.name).arg(e.primitiveCount).arg(e.endRecord-e.firstRecord));
                ok->setEnabled(true);
                break;
            }
        };
        connect(query,&QComboBox::currentTextChanged,&picker,preview);
        connect(buttons,&QDialogButtonBox::accepted,&picker,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&picker,&QDialog::reject);
        preview();
        if (picker.exec()==QDialog::Accepted && ok->isEnabled()) change(std::move(next),int(items.size()));
    });
    connect(undo,&QPushButton::clicked,&dialog,[&] { items=history.takeLast(); redraw(0); });
    connect(remove,&QPushButton::clicked,&dialog,[&] {
        const auto row=list->currentRow();
        if (row<0) return;
        auto next=items; next.removeAt(row); change(next,row);
    });
    connect(rename,&QPushButton::clicked,&dialog,[&] {
        const auto row=list->currentRow();
        if (row<0 || items.at(row).name==name->text()) return;
        auto next=items; next[row].name=name->text(); change(next,row);
    });
    connect(save,&QPushButton::clicked,&dialog,[&] {
        const auto output=encodeCatalog(items);
        if (!output.error.isEmpty()) { info->setText(output.error); return; }
        auto path=QFileDialog::getSaveFileName(&dialog,QStringLiteral("紧凑另存"),{},QStringLiteral("封装库 (*.lib)"));
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path+=QStringLiteral(".lib");
        const auto reason=writeNewFile(path,QStringLiteral("lib"),output.bytes);
        if (!reason.isEmpty()) { info->setText(reason); return; }
        saved=output.bytes; dialog.dirty=false;
        info->setText(QStringLiteral("已紧凑另存：")+path);
    });
    redraw(0);
    if (adding) {
        create->setFocus();
        info->setText(QStringLiteral("可直接添加首个封装建立新库，或先打开目标库再追加。只对副本操作，完成后请另存。"));
    } else merge->setFocus();
    dialog.exec();
}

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

void StudioDialog::placeLibraryPart(QPoint point, int replaceNumber) {
    const auto revision = m_session.revision();
    std::optional<StudioPart> original;
    if (replaceNumber) {
        for (const auto& part : m_session.document().parts)
            if (part.number == replaceNumber) original = part;
        if (!original) return;
        point = original->origin;
    }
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
    if (original) {
        dialog.setWindowTitle(QStringLiteral("替换封装 · %1").arg(original->designator()));
        ref->setText(original->designator());
        ref->setReadOnly(true);
        comment->setText(original->definition ? original->comment : QStringLiteral("R"));
        comment->setReadOnly(true);
        angle->setCurrentIndex(original->turns);
        angle->setEnabled(false);
        auto* note = new QLabel(&dialog);
        note->setTextFormat(Qt::PlainText);
        note->setWordWrap(true);
        note->setText(QStringLiteral("原封装：%1 · %2 · 锚点 (%3, %4) mil。只允许引脚名及板上铜孔几何完全相同的封装。保留位号与姿态，不修改外部 NET，请复核封装声明及丝印。")
            .arg(original->definition ? original->footprint : QStringLiteral("AXIAL300"), original->flipped ? QStringLiteral("翻面") : QStringLiteral("正面"))
            .arg(point.x()).arg(point.y()));
        form->addRow(note);
    }
    place->setText(original ? QStringLiteral("确认替换") : QStringLiteral("放置"));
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
        if (original && m_parts->currentData().toInt() != replaceNumber) { dialog.reject(); return; }
        const auto pin = anchor->currentData().toString();
        const bool ok = original ? m_session.replaceFootprint(replaceNumber, revision, *result.library, entry.slot, pin, &error)
            : m_session.placeFootprint(*result.library, entry.slot, pin, point, ref->text(), comment->text(), angle->currentIndex(), &error);
        if (ok) dialog.accept();
        else info->setText(error);
    });
    showEntry();
    if (dialog.exec() == QDialog::Accepted) refresh();
}
}
