#include "ui/StudioDialog.h"
#include "io/NewFile.h"
#include "io/StudioOutput.h"
#include "io/StudioApertures.h"
#include "io/StudioEdif.h"
#include "ui/NetlistBrowser.h"
#include <QFile>
#include "ui/BoardRenderer.h"
#include "ui/StudioPrint.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>

namespace pt {
void StudioDialog::exportProject() {
    const auto board = m_session.snapshot();
    if (!board) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("studioExportDialog"));
    dialog.setWindowTitle(QStringLiteral("工程输出 · 未经生产验证"));
    dialog.resize(760,560);
    auto* form = new QFormLayout(&dialog);
    auto* viewer = new QPushButton(QStringLiteral("查看已有 Gerber 文件…"), &dialog);
    viewer->setObjectName(QStringLiteral("gerberViewer"));
    connect(viewer,&QPushButton::clicked,&dialog,[&] { viewGerber(&dialog); });
    auto* utilities = new QHBoxLayout;
    utilities->addWidget(viewer);
    auto* convert = new QPushButton(QStringLiteral("EDIF 转 NET…"),&dialog);
    convert->setObjectName(QStringLiteral("importEdif"));
    utilities->addWidget(convert);
    form->addRow(utilities);
    auto* conversion = new QLabel(&dialog);
    conversion->setTextFormat(Qt::PlainText);
    conversion->setObjectName(QStringLiteral("edifStatus"));
    conversion->setWordWrap(true);
    conversion->hide();
    form->addRow(conversion);
    connect(convert,&QPushButton::clicked,&dialog,[&] {
        QFile file(QFileDialog::getOpenFileName(&dialog,QStringLiteral("只读打开扁平网表"),{},QStringLiteral("EDIF (*.edf *.edif)")));
        if (file.fileName().isEmpty()) return;
        conversion->show();
        if (!file.open(QIODevice::ReadOnly)) { conversion->setText(file.errorString()); return; }
        const auto bytes = file.read(8*1024*1024+1);
        if (file.error() != QFile::NoError) { conversion->setText(file.errorString()); return; }
        const auto result = edifToNet(bytes);
        if (!result.error.isEmpty()) { conversion->setText(result.error); return; }
        auto path = QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存转换后的 NET"),{},QStringLiteral("Protel 网表 (*.net)"));
        if (path.isEmpty()) { conversion->setText(QStringLiteral("已取消 NET 另存。")); return; }
        if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".net");
        const auto error = writeNewFile(path,QStringLiteral("net"),result.bytes);
        conversion->setText(error.isEmpty() ? result.summary + QStringLiteral(" 已另存，未切换项目网表。") : error);
    });
    auto* type = new QComboBox(&dialog);
    type->setObjectName(QStringLiteral("exportType"));
    type->addItem(QStringLiteral("NC 钻孔 · 显式十进制"),QStringLiteral("drl"));
    type->addItem(QStringLiteral("钻孔刀具表"),QStringLiteral("csv"));
    type->addItem(QStringLiteral("Gerber · 单层正片"),QStringLiteral("gbr"));
    type->addItem(QStringLiteral("分层打印 PDF"),QStringLiteral("pdf"));
    type->addItem(QStringLiteral("DXF · 全板分层草图"),QStringLiteral("dxf"));
    type->addItem(QStringLiteral("TOL 刀具表 · 整数 mil"),QStringLiteral("tol"));
    const auto network = m_network->activeFor(m_netBoard.get());
    type->addItem(QStringLiteral("项目 NET 转 EDIF 2.0.0"),QStringLiteral("edf"));
    form->addRow(QStringLiteral("格式"),type);
    auto* layer = new QComboBox(&dialog);
    layer->setObjectName(QStringLiteral("exportLayer"));
    for (int i : {1,2,3,4,5,6,7,8,11,12}) layer->addItem(layerName(i),i);
    layer->setCurrentIndex(layer->findData(m_layer->currentData()));
    form->addRow(QStringLiteral("输出层"),layer);
    auto* unit = new QComboBox(&dialog);
    unit->setObjectName(QStringLiteral("exportUnit"));
    unit->addItems({QStringLiteral("毫米"),QStringLiteral("英寸")});
    form->addRow(QStringLiteral("单位"),unit);
    auto* apertureOptions = new QWidget(&dialog);
    auto* apertureLayout = new QHBoxLayout(apertureOptions);
    apertureLayout->setContentsMargins(0,0,0,0);
    auto* selectTable = new QPushButton(QStringLiteral("按 APT 精确匹配…"),apertureOptions);
    auto* automatic = new QPushButton(QStringLiteral("恢复自动编号"),apertureOptions);
    auto* tableName = new QLabel(QStringLiteral("自动编号"),apertureOptions);
    tableName->setTextFormat(Qt::PlainText);
    tableName->setWordWrap(true);
    selectTable->setObjectName(QStringLiteral("gerberSelectApt"));
    automatic->setObjectName(QStringLiteral("gerberAutoApt"));
    apertureLayout->addWidget(selectTable);
    apertureLayout->addWidget(automatic);
    apertureLayout->addWidget(tableName,1);
    form->addRow(apertureOptions);
    std::optional<Apertures> apt;
    auto* drillOptions = new QWidget(&dialog);
    auto* drills = new QHBoxLayout(drillOptions);
    drills->setContentsMargins(0,0,0,0);
    auto* chooseTol = new QPushButton(QStringLiteral("按 TOL 匹配（整数 mil）…"),drillOptions);
    auto* autoTools = new QPushButton(QStringLiteral("自动分刀"),drillOptions);
    auto* toolLabel = new QLabel(QStringLiteral("按孔径升序分刀"),drillOptions);
    toolLabel->setTextFormat(Qt::PlainText);
    toolLabel->setWordWrap(true);
    chooseTol->setObjectName(QStringLiteral("chooseDrillTools"));
    autoTools->setObjectName(QStringLiteral("autoDrillTools"));
    drills->addWidget(chooseTol);
    drills->addWidget(autoTools);
    drills->addWidget(toolLabel,1);
    form->addRow(drillOptions);
    std::optional<DrillTools> tools;
    auto* summary = new QLabel(&dialog);
    summary->setWordWrap(true);
    summary->setTextFormat(Qt::PlainText);
    form->addRow(summary);
    auto* text = new QPlainTextEdit(&dialog);
    text->setObjectName(QStringLiteral("exportPreview"));
    text->setReadOnly(true);
    form->addRow(text);
    auto* warning = new QLabel(QStringLiteral("仅供工程复核。未验证设备、镀通、电气安全或工厂规则。不要直接投产。"),&dialog);
    warning->setWordWrap(true);
    form->addRow(warning);
    auto* save = new QPushButton(QStringLiteral("另存新文件…"),&dialog);
    save->setObjectName(QStringLiteral("exportSave"));
    form->addRow(save);
    auto* settings = new QWidget(&dialog);
    auto* choices = new QHBoxLayout(settings);
    auto* landscape = new QCheckBox(QStringLiteral("横向"),settings);
    auto* fit = new QCheckBox(QStringLiteral("适配页面（关闭为 1:1）"),settings);
    auto* mirror = new QCheckBox(QStringLiteral("水平镜像"),settings);
    landscape->setObjectName(QStringLiteral("sheetLandscape"));
    fit->setObjectName(QStringLiteral("sheetFit"));
    mirror->setObjectName(QStringLiteral("sheetMirror"));
    for (auto* option : {landscape,fit,mirror}) choices->addWidget(option);
    form->addRow(settings);
    auto* page = new QLabel(&dialog);
    page->setAlignment(Qt::AlignCenter);
    form->addRow(page);
    StudioOutput output;
    const auto preview = [&] {
        const bool gerber = type->currentData() == QStringLiteral("gbr");
        const bool pdf = type->currentData() == QStringLiteral("pdf");
        apertureOptions->setVisible(gerber);
        automatic->setEnabled(apt.has_value());
        layer->setEnabled(gerber || pdf);
        const bool tol = type->currentData() == QStringLiteral("tol");
        drillOptions->setVisible(tol || type->currentIndex() < 2);
        autoTools->setEnabled(tools.has_value());
        const bool edif = type->currentData() == QStringLiteral("edf");
        unit->setEnabled(!pdf && !tol && !edif);
        settings->setVisible(pdf);
        page->setVisible(pdf);
        text->setVisible(!pdf);
        if (pdf) {
            const auto sheet = printSheet(*board,layer->currentData().toInt(),landscape->isChecked(),fit->isChecked(),mirror->isChecked());
            output = sheet.output;
            page->clear();
            if (!sheet.page.isNull()) page->setPixmap(QPixmap::fromImage(sheet.page.scaled(660,360,Qt::KeepAspectRatio,Qt::SmoothTransformation)));
        } else if (edif) {
            output = network ? netToEdif(*network) : StudioOutput{{},{},QStringLiteral("请先载入含元件声明的项目 NET。")};
            text->setPlainText(QString::fromLatin1(output.bytes.left(65536)));
            if (output.bytes.size() > 65536) text->appendPlainText(QStringLiteral("…仅预览前 64 KiB"));
        } else {
            output = type->currentData() == QStringLiteral("dxf") ? dxfOutput(*board,unit->currentIndex()==0)
                     : gerber ? gerberOutput(*board,layer->currentData().toInt(),unit->currentIndex()==0,apt ? &*apt : nullptr)
                              : drillOutput(*board,unit->currentIndex()==0,type->currentIndex()==1,tools ? &*tools : nullptr,tol);
            text->setPlainText(QString::fromUtf8(output.bytes.left(65536)));
            if (output.bytes.size()>65536) text->appendPlainText(QStringLiteral("…仅预览前 64 KiB"));
        }
        summary->setText(output.error.isEmpty() ? output.summary : output.error);
        save->setEnabled(output.error.isEmpty() && !output.bytes.isEmpty());
    };
    connect(autoTools,&QPushButton::clicked,&dialog,[&] {
        tools.reset();
        toolLabel->setText(QStringLiteral("按孔径升序分刀"));
        preview();
    });
    connect(chooseTol,&QPushButton::clicked,&dialog,[&] {
        QFile file(QFileDialog::getOpenFileName(&dialog,QStringLiteral("只读载入刀表 · 必须按整数 mil 表示"),{},QStringLiteral("刀具表 (*.tol *.TOL)")));
        if (file.fileName().isEmpty()) return;
        tools.emplace();
        QString error;
        if (!file.open(QIODevice::ReadOnly)) error = file.errorString();
        else {
            const auto bytes = file.read(65537);
            error = file.error() == QFile::NoError ? tools->readMil(bytes) : file.errorString();
        }
        toolLabel->setText(error.isEmpty() ? QFileInfo(file).fileName() : error);
        preview();
    });
    connect(automatic,&QPushButton::clicked,&dialog,[&] {
        apt.reset();
        tableName->setText(QStringLiteral("自动编号"));
        preview();
    });
    connect(selectTable,&QPushButton::clicked,&dialog,[&] {
        QFile file(QFileDialog::getOpenFileName(&dialog,QStringLiteral("选择只读光圈表"),{},QStringLiteral("光圈表 (*.apt *.APT)")));
        if (file.fileName().isEmpty()) return;
        apt.emplace();
        QString error;
        if (!file.open(QIODevice::ReadOnly)) error = file.errorString();
        else {
            const auto bytes = file.read(Apertures::maxBytes+1);
            error = file.error() == QFile::NoError ? apt->read(bytes,false) : file.errorString();
        }
        tableName->setText(error.isEmpty() ? QFileInfo(file).fileName() : error);
        preview();
    });
    for (auto* option : {landscape,fit,mirror}) connect(option,&QCheckBox::toggled,&dialog,preview);
    for (auto* choice : {type,unit,layer}) connect(choice,&QComboBox::currentIndexChanged,&dialog,preview);
    connect(save,&QPushButton::clicked,&dialog,[&] {
        const auto extension=type->currentData().toString();
        const auto bytes=output.bytes;
        auto path=QFileDialog::getSaveFileName(&dialog,QStringLiteral("另存工程输出"),{},QStringLiteral("工程文件 (*.%1)").arg(extension));
        if (path.isEmpty()) return;
        if (board->workingRevision != m_session.revision() || bytes != output.bytes || extension != type->currentData().toString()
            || (extension == "edf" && network != m_network->activeFor(m_netBoard.get()))) { dialog.reject(); return; }
        if (QFileInfo(path).suffix().isEmpty()) path += '.'+extension;
        const auto error=writeNewFile(path,extension,bytes);
        summary->setText(error.isEmpty() ? QStringLiteral("已保存：") + path : error);
    });
    preview();
    dialog.exec();
}
}
