#include "ui/StudioDialog.h"
#include "ui/StudioKeyEditor.h"
#include "ui/StudioDrcDialog.h"
#include "ui/NetlistBrowser.h"
#include "application/StudioMacros.h"
#include "io/NewFile.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QTimer>

namespace pt {
void StudioDialog::installMacros(QWidget* canvas, QPushButton* control) {
    struct State {
        StudioMacros macros;
        LegacyKeyTable legacy;
        QList<QShortcut*> shortcuts;
        StudioMacro draft;
        int recording = 0;
        bool enabled = true;
        bool overflow = false;
    };
    auto state=std::make_shared<State>();
    class KeyPump final : public QTimer {
    public:
        using QTimer::QTimer;
        LegacyKeyQueue queue;
        quint64 revision=0;
        void cancel() { stop(); queue.clear(); }
        bool eventFilter(QObject*,QEvent* event) override {
            if (event->type()==QEvent::KeyPress) {
                const auto key=static_cast<QKeyEvent*>(event)->key();
                if (key!=Qt::Key_Control && key!=Qt::Key_Shift && key!=Qt::Key_Alt) cancel();
            } else if (event->type()==QEvent::FocusOut || event->type()==QEvent::Hide
                       || event->type()==QEvent::WindowDeactivate || event->type()==QEvent::MouseButtonPress) cancel();
            return false;
        }
    };
    auto* pump = new KeyPump(canvas);
    pump->setObjectName(QStringLiteral("legacyKeyPump"));
    pump->setInterval(1);
    canvas->installEventFilter(pump);
    const auto active = [this,canvas,state] {
        return state->enabled && !state->recording && canvas->hasFocus() && QApplication::activeModalWidget() == this;
    };
    const auto startQueue=[this,pump,active](const KeyExpansion& plan) {
        if (plan.commands.isEmpty() || !active()) return;
        if (pump->revision!=m_session.revision()) pump->cancel();
        for (const auto& action : plan.commands) {
            if (action.startsWith("viaOuter:") && action.section(':',1).toInt()<=findChild<QSpinBox*>("studioHole")->value()) {
                m_status->setText(QStringLiteral("宏中过孔外径不大于当前孔径，未执行任何步骤。"));
                return;
            }
        }
        const auto error=pump->queue.enqueue(plan);
        if (!error.isEmpty()) { m_status->setText(error); return; }
        pump->revision=m_session.revision();
        if (!pump->isActive()) pump->start();
    };
    const auto placeText=[this,canvas](const QString& value) {
        if (value.size()>32 || value.trimmed().isEmpty()) return;
        const auto revision=m_session.revision();
        const int layer=m_layer->currentData().toInt();
        const auto overlay=overlayFor(layer);
        const int w=m_session.document().width, h=m_session.document().height;
        const QPoint anchor(layer==6 ? w*3/4 : w/4,h/2);
        showProperties(-1,revision,StudioText{anchor,value,m_textHeight,0,m_textStroke,overlay ? overlay : layer,layer==6},QStringLiteral("firstX"));
        if (QApplication::activeModalWidget()==this) canvas->setFocus();
    };
    connect(pump,&QTimer::timeout,this,[this,canvas,pump,active,placeText] {
        if (!active() || pump->revision!=m_session.revision() || !pump->queue.remainingKeys()) {
            pump->cancel();
            return;
        }
        const auto action=pump->queue.takeNext();
        if (!pump->queue.remainingKeys()) pump->stop();
        static const QMap<QString,int> tools{{"track",0},{"pad",1},{"via",2},{"movePart",4},{"fill",6},{"select",7},{"arc",9},
                                             {"text",10},{"part",11},{"route",14},{"block",16},{"insertBlock",17},{"plane",19}};
        const int parameter=action.section(':',1).toInt();
        if (action.startsWith("placeText:")) placeText(action.mid(10));
        else if (action.startsWith("trackWidth:")) m_trackWidth->setValue(parameter);
        else if (action.startsWith("snap:")) selectSnapGrid(parameter);
        else if (action.startsWith("visible:")) setMacroGrid(parameter);
        else if (action.startsWith("copper:")) m_layer->setCurrentIndex(m_layer->findData(parameter));
        else if (action.startsWith("arcWidth:")) m_arcWidth=parameter;
        else if (action.startsWith("textHeight:")) m_textHeight=parameter;
        else if (action.startsWith("viaOuter:")) findChild<QSpinBox*>("studioOuter")->setValue(parameter);
        else if (action=="chooseLayer") m_layer->setFocus();
        else if (action=="origin") jumpToMacroOrigin();
        else if (action=="openDefaults") placementDefaults();
        else if (action.startsWith("setup:")) setupFromMacro(action.mid(6));
        else if (action=="viewSettings") findChild<QPushButton*>("studioViewSettings")->click();
        else if (action=="showNet") findChild<QPushButton*>("studioNet")->setChecked(true);
        else if (action=="clearHighlight") m_network->clearHighlight();
        else if (action=="allWires") m_wireMode->setCurrentIndex(0);
        else if (action=="netWires") m_wireMode->setCurrentIndex(1);
        else if (action=="partWires") m_wireMode->setCurrentIndex(2);
        else if (action=="hideWires") m_wireMode->setCurrentIndex(3);
        else if (action=="lengths") findChild<QPushButton*>("studioNetLengths")->click();
        else if (action=="placement") improvePlacement();
        else if (action=="drc") {
            const auto board=m_session.snapshot();
            const auto net=m_network->activeFor(m_netBoard.get());
            DrcRules rules; rules.clearance=m_spacing; rules.planeProfile=m_stackProfile;
            showDesignCheck(this,board,net,rules,[&] {
                return board && m_session.revision()==board->workingRevision && m_network->activeFor(m_netBoard.get())==net;
            });
        } else if (action=="autoRoute") autoRoute();
        else if (action=="spacing") inspectSpacingRules();
        else if (action=="layers") reviewLayers();
        else if (action.startsWith("repeatCount:")) m_repeatCount=parameter;
        else if (action.startsWith("repeatX:")) m_repeatOffset.setX(parameter);
        else if (action.startsWith("repeatY:")) m_repeatOffset.setY(parameter);
        else if (action=="repeat" || action.startsWith("repeat:")) repeatPlacement(parameter);
        else if (tools.contains(action)) {
            cancelCanvasPoints();
            findChild<QComboBox*>("studioTool")->setCurrentIndex(tools.value(action));
        } else if (action == "cancel") cancelCanvasPoints();
        else if (action == "redraw") canvas->update();
        else if (action == "in") findChild<QPushButton*>("studioZoomIn")->click();
        else if (action == "out") findChild<QPushButton*>("studioZoomOut")->click();
        else if (action == "fit") findChild<QPushButton*>("studioFit")->click();
        else if (action.startsWith("jump:")) jumpFromMacro(action.mid(5));
        else if (action == "jump") findChild<QPushButton*>("studioJumpButton")->click();
        else if (action == "grid") findChild<QComboBox*>("studioGrid")->setFocus();
        else if (action == "width") { m_trackWidth->setFocus(); m_trackWidth->selectAll(); }
        else if (action == "layer") m_layer->setCurrentIndex((m_layer->currentIndex()+1)%m_layer->count());
        else if (action == "listHighlight" || action == "removeHighlight") inspectHighlight(action == "removeHighlight");
        else if (action == "inspect") inspectProject();
        else if (action == "planes") planeStack();
        else if (action == "library") manageLibrary();
        else if (action == "split") splitSelectedTrack();
        else if (action.startsWith("item:")) dispatchSelected(action.mid(5));
        else if (action == "reroute") autoRoute(true);
        else if (action == "pads") findChild<QPushButton*>("studioProfiles")->click();
        else if (action == "netlist") generateNetlist();
        else if (action=="restore" || action.startsWith("restore:")) restoreDeleted(parameter ? parameter : 1);
    });
    const auto record=[state,control](const QString& key,int value) {
        if (!state->recording || state->overflow) return;
        if (state->draft.steps.size()>=100) { state->overflow=true; control->setText(QStringLiteral("录制超限")); return; }
        state->draft.steps.append({key,value});
        control->setText(QStringLiteral("结束录制 %1").arg(state->draft.steps.size()));
    };
    for (auto* key : {"studioLayer","studioGrid","studioTool"}) {
        auto* box=findChild<QComboBox*>(key);
        connect(box,&QComboBox::currentIndexChanged,this,[box,record](int i) {
            if (box->objectName() == QStringLiteral("studioGrid") && i >= 3)
                record(QStringLiteral("snapGridMil"), box->currentData().toInt());
            else record(box->objectName(),i);
        });
    }
    for (auto* key : {"studioWidth","studioOuter","studioHole","routeRadius"}) {
        auto* field=findChild<QSpinBox*>(key);
        connect(field,&QSpinBox::valueChanged,this,[field,record](int value){record(field->objectName(),value);});
    }
    for (int k=1;k<=9;++k) {
        auto* key=new QShortcut(QKeySequence(QStringLiteral("Ctrl+%1").arg(k)),canvas);
        key->setContext(Qt::WidgetShortcut);
        key->setAutoRepeat(false);
        connect(key,&QShortcut::activated,this,[=] {
            if (!state->enabled || state->recording || QApplication::activeModalWidget()!=this || !canvas->hasFocus()) return;
            pump->cancel();
            const auto it=state->macros.bindings().constFind(k);
            if (it==state->macros.bindings().cend()) return;
            for (const auto& step : it->steps) {
                if (step.key == QStringLiteral("snapGridMil")) selectSnapGrid(step.value);
                else if (auto* box=findChild<QComboBox*>(step.key)) box->setCurrentIndex(step.value);
                else if (auto* field=findChild<QSpinBox*>(step.key)) field->setValue(step.value);
            }
            m_status->setText(QStringLiteral("已应用宏：")+it->name);
        });
    }
    connect(control,&QPushButton::clicked,this,[=] {
        pump->cancel();
        if (state->recording) {
            const auto reason=state->overflow ? QStringLiteral("录制超过 100 步，未更新绑定。") : state->macros.bind(state->recording,state->draft);
            state->recording=0;
            control->setText(QStringLiteral("宏…"));
            m_status->setText(reason.isEmpty()?QStringLiteral("已录制：")+state->draft.name:reason);
            canvas->setFocus();
            return;
        }
        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("画布宏与快捷键"));
        dialog.setObjectName(QStringLiteral("macroDialog"));
        auto* form=new QFormLayout(&dialog);
        auto* enabled=new QCheckBox(QStringLiteral("启用画布快捷键"),&dialog);
        enabled->setChecked(state->enabled);
        form->addRow(enabled);
        auto* list=new QListWidget(&dialog);
        list->setObjectName(QStringLiteral("macroList"));
        form->addRow(list);
        auto* name=new QLineEdit(&dialog); name->setObjectName(QStringLiteral("macroName"));
        form->addRow(QStringLiteral("名称"),name);
        auto* key=new QComboBox(&dialog); key->setObjectName(QStringLiteral("macroKey"));
        for (int i=1;i<=9;++i) key->addItem(QStringLiteral("Ctrl+%1").arg(i),i);
        form->addRow(QStringLiteral("绑定"),key);
        auto* message=new QLabel(&dialog); message->setTextFormat(Qt::PlainText); message->setWordWrap(true);
        form->addRow(message);
        auto* edit=new QHBoxLayout;
        auto* files=new QHBoxLayout;
        const auto button=[&](QHBoxLayout* row,const char* id,const QString& text) {
            auto* b=new QPushButton(text,&dialog); b->setObjectName(QString::fromLatin1(id)); row->addWidget(b); return b;
        };
        auto* start=button(edit,"macroRecord",QStringLiteral("开始录制"));
        auto* rename=button(edit,"macroAssign",QStringLiteral("改名 / 改键"));
        auto* remove=button(edit,"macroRemove",QStringLiteral("移除"));
        auto* open=button(files,"macroOpen",QStringLiteral("载入"));
        auto* merge=button(files,"macroMerge",QStringLiteral("合并"));
        auto* save=button(files,"macroSave",QStringLiteral("另存"));
        auto* done=button(files,"macroApply",QStringLiteral("应用"));
        form->addRow(edit);form->addRow(files);
        form->addRow(new QLabel(QStringLiteral("只录制工具、铜层、网格与尺寸切换，不录制坐标、文字和文件操作。\n点击“结束录制”完成绑定。关闭本窗口前请另存需要保留的宏。"),&dialog));
        auto legacy = state->legacy;
        auto* legacyList = new QListWidget(&dialog);
        legacyList->setObjectName(QStringLiteral("keyDefinitions"));
        legacyList->setMaximumHeight(100);
        form->addRow(QStringLiteral("原式 KEY"),legacyList);
        auto* keys = new QHBoxLayout;
        auto* readKey = button(keys,"legacyKeyOpen",QStringLiteral("载入 KEY"));
        auto* mergeKey = button(keys,"legacyKeyMerge",QStringLiteral("合并整表"));
        auto* pickKey = button(keys,"legacyKeyPick",QStringLiteral("选择合并…"));
        auto* findKey = button(keys,"legacyKeyFind",QStringLiteral("查找…"));
        auto* saveKey = button(keys,"legacyKeySave",QStringLiteral("另存 KEY"));
        auto* clearKey = button(keys,"legacyKeyClear",QStringLiteral("卸载 KEY"));
        form->addRow(keys);
        auto* author = new QHBoxLayout;
        auto* newKey = button(author,"legacyKeyNew",QStringLiteral("新建／录制"));
        auto* editKey = button(author,"legacyKeyEdit",QStringLiteral("编辑／改键"));
        auto* deleteKey = button(author,"legacyKeyDelete",QStringLiteral("删除选中定义"));
        auto* run = button(author,"legacyManual",QStringLiteral("手动执行"));
        run->setAutoDefault(false);
        run->setEnabled(false);
        KeyExpansion manualPlan;
        auto& manualCommands=manualPlan.commands;
        form->addRow(author);
        form->addRow(new QLabel(QStringLiteral("只启用已识别的画布操作，放置序列只选工具，不自动取点。\n未适配的定义仅保留，不能自动删除、退出、运行脚本或回放任意按键。"),&dialog));
        auto* diagnostics = new QLabel(&dialog);
        diagnostics->setObjectName(QStringLiteral("keyStatistics"));
        diagnostics->setTextFormat(Qt::PlainText);
        diagnostics->setWordWrap(true);
        form->addRow(diagnostics);
        auto* sequence = new QLineEdit(&dialog);
        sequence->setReadOnly(true);
        sequence->setObjectName(QStringLiteral("keyExpansion"));
        form->addRow(QStringLiteral("展开队列"),sequence);
        auto* sandbox = new QLineEdit(&dialog);
        sandbox->setReadOnly(true);
        sandbox->setObjectName(QStringLiteral("legacyTextPreview"));
        sandbox->setPlaceholderText(QStringLiteral("只读预览。需要放置请另点右侧按钮并确认属性。"));
        auto* literalRow=new QHBoxLayout;
        literalRow->addWidget(sandbox);
        auto* useLiteral=button(literalRow,"legacyPlaceLiteral",QStringLiteral("用此文字放置…"));
        useLiteral->setAutoDefault(false);
        useLiteral->setEnabled(false);
        form->addRow(QStringLiteral("文本试放"),literalRow);
        const auto literalAvailable=[&] {
            useLiteral->setEnabled(enabled->isChecked() && !sandbox->text().trimmed().isEmpty() && sandbox->text().size()<=32);
        };
        connect(sandbox,&QLineEdit::textChanged,&dialog,literalAvailable);
        connect(enabled,&QCheckBox::toggled,&dialog,literalAvailable);
        connect(useLiteral,&QPushButton::clicked,&dialog,[&] {
            const int index=legacyList->currentRow();
            if (!enabled->isChecked() || index<0 || index>=legacy.entries().size()) return;
            const auto value=legacy.expand(legacy.entries()[index].trigger,true).literal;
            if (value!=sandbox->text() || value.trimmed().isEmpty() || value.size()>32) return;
            manualCommands={QStringLiteral("placeText:")+value};
            dialog.accept();
        });
        connect(run,&QPushButton::clicked,&dialog,[&] {
            const auto index = legacyList->currentRow();
            if (index < 0 || index >= legacy.entries().size()) return;
            const auto plan = legacy.expand(legacy.entries().at(index).trigger,true);
            if (!plan.literal.isEmpty()) {
                sandbox->setText(plan.literal);
                sandbox->setCursorPosition(0);
                message->setText(QStringLiteral("已试放到只读文本区，不作为命令执行。"));
                return;
            }
            if (!enabled->isChecked() || plan.commands.isEmpty()) {
                message->setText(enabled->isChecked() ? plan.reason : QStringLiteral("请先启用画布快捷键。"));
                return;
            }
            manualPlan=plan;
            dialog.accept();
        });
        connect(legacyList,&QListWidget::currentRowChanged,&dialog,[&](int index) {
            sandbox->clear();
            sequence->clear();
            run->setEnabled(index >= 0);
            if (index < 0 || index >= legacy.entries().size()) return;
            const auto plan = legacy.expand(legacy.entries().at(index).trigger,true);
            run->setText(plan.literal.isEmpty() ? QStringLiteral("应用并执行") : QStringLiteral("试放文本"));
            run->setEnabled(!plan.literal.isEmpty() || !plan.commands.isEmpty());
            sequence->setText(plan.keys.join(' '));
            sequence->setCursorPosition(0);
        });
        const auto showLegacy = [&] {
            legacyList->clear();
            int ready = 0, reserved = 0, clipped = 0;
            for (const auto& entry : legacy.entries()) {
                const auto plan = legacy.expand(entry.trigger);
                if (!plan.commands.isEmpty()) ++ready;
                if (entry.shortcut().isEmpty()) ++reserved;
                if (plan.depthLimit || plan.queueFull) ++clipped;
                QString stateText = QStringLiteral("画布可用 · %1 键 / %2 指令").arg(plan.keys.size()).arg(plan.commands.size());
                if (plan.commands.isEmpty()) {
                    const auto manual = legacy.expand(entry.trigger,true);
                    stateText = !manual.literal.isEmpty() ? QStringLiteral("仅试放文本")
                        : !manual.commands.isEmpty() ? QStringLiteral("仅手动运行") : QStringLiteral("仅保留 · ") + plan.reason;
                }
                auto* item = new QListWidgetItem(QStringLiteral("%1 · %2 · %3").arg(entry.trigger,entry.name,stateText),legacyList);
                item->setToolTip(QStringLiteral("原文：%1\n展开：%2").arg(entry.tokens.join(' '),plan.keys.mid(0,100).join(' ')).toHtmlEscaped());
            }
            diagnostics->setText(QStringLiteral("定义 %1 项 · 可调度 %2 · 仅保留 %3（保留键 %4，超限 %5）")
                .arg(legacyList->count()).arg(ready).arg(legacyList->count()-ready).arg(reserved).arg(clipped));
            findKey->setEnabled(legacyList->count() > 0);
            saveKey->setEnabled(legacyList->count() > 0);
            clearKey->setEnabled(legacyList->count() > 0);
            legacyList->setCurrentRow(0);
            editKey->setEnabled(legacyList->count() > 0);
            deleteKey->setEnabled(legacyList->count() > 0);
            newKey->setEnabled(legacyList->count() < 48);
        };
        for (auto* b : {newKey,editKey}) connect(b,&QPushButton::clicked,&dialog,[&,b] {
            const int index = b == newKey ? -1 : legacyList->currentRow();
            if (b == editKey && index < 0) return;
            if (!editLegacyKey(&dialog,legacy,index)) return;
            showLegacy();
            legacyList->setCurrentRow(index < 0 ? legacyList->count()-1 : index);
            message->setText(QStringLiteral("已更新原式定义。点击应用或另存 KEY。"));
        });
        connect(deleteKey,&QPushButton::clicked,&dialog,[&] {
            legacy.erase(legacyList->currentRow());
            showLegacy();
        });
        const auto keyFilter = QStringLiteral("原式宏表 (*.key *.KEY)");
        connect(findKey,&QPushButton::clicked,&dialog,[&] {
            const auto row=selectLegacyKey(&dialog,legacy);
            if (row>=0) legacyList->setCurrentRow(int(row));
        });
        for (auto* b : {readKey,mergeKey,pickKey}) connect(b,&QPushButton::clicked,&dialog,[&,b] {
            QFile file(QFileDialog::getOpenFileName(&dialog,b->text(),{},keyFilter));
            if (file.fileName().isEmpty()) return;
            if (!file.open(QIODevice::ReadOnly)) { message->setText(file.errorString()); return; }
            const auto bytes = file.read(128*1024+1);
            if (file.error() != QFile::NoError) { message->setText(file.errorString()); return; }
            if (b==pickKey) {
                LegacyKeyTable incoming;
                const auto error=incoming.read(bytes,false);
                if (!error.isEmpty()) { message->setText(error); return; }
                const auto row=selectLegacyKey(&dialog,incoming,&legacy);
                if (row<0) return;
                showLegacy();
                legacyList->setCurrentRow(int(row));
                message->setText(QStringLiteral("所选定义和依赖已合并，应用后生效。"));
                return;
            }
            const auto error = legacy.read(bytes,b == mergeKey);
            message->setText(error.isEmpty() ? QStringLiteral("KEY 表已读入，应用后生效。") : error);
            if (error.isEmpty()) showLegacy();
        });
        connect(clearKey,&QPushButton::clicked,&dialog,[&] { legacy = {}; showLegacy(); });
        connect(saveKey,&QPushButton::clicked,&dialog,[&] {
            auto path = QFileDialog::getSaveFileName(&dialog,saveKey->text(),{},keyFilter);
            if (path.isEmpty()) return;
            if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".key");
            const auto error = writeNewFile(path,QStringLiteral("key"),legacy.encode());
            message->setText(error.isEmpty() ? QStringLiteral("KEY 已另存。") : error);
        });
        showLegacy();
        StudioMacros macros=state->macros;
        const auto redraw=[&] {
            list->clear();
            for (auto i=macros.bindings().cbegin(); i!=macros.bindings().cend(); ++i) {
                auto* item=new QListWidgetItem(QStringLiteral("Ctrl+%1 · %2 步 · ").arg(i.key()).arg(i->steps.size())+i->name,list);
                item->setData(Qt::UserRole,i.key());
            }
            list->setCurrentRow(0);
            rename->setEnabled(list->count()>0);remove->setEnabled(list->count()>0);
        };
        connect(list,&QListWidget::currentItemChanged,&dialog,[&](QListWidgetItem* row){
            if (!row) return;
            const int k=row->data(Qt::UserRole).toInt();
            key->setCurrentIndex(k-1);name->setText(macros.bindings().value(k).name);
        });
        connect(remove,&QPushButton::clicked,&dialog,[&]{
            if (!list->currentItem()) return;
            macros.remove(list->currentItem()->data(Qt::UserRole).toInt());redraw();
        });
        connect(rename,&QPushButton::clicked,&dialog,[&]{
            if (!list->currentItem()) return;
            const int k=list->currentItem()->data(Qt::UserRole).toInt();
            auto next=macros;auto macro=next.bindings().value(k);next.remove(k);macro.name=name->text();
            if (next.bindings().contains(key->currentData().toInt())) {message->setText(QStringLiteral("热键已被占用。"));return;}
            const auto reason=next.bind(key->currentData().toInt(),macro);
            if (reason.isEmpty()) {macros=next;redraw();} else message->setText(reason);
        });
        connect(start,&QPushButton::clicked,&dialog,[&]{
            if (name->text().trimmed().isEmpty() || macros.bindings().contains(key->currentData().toInt())) {
                message->setText(QStringLiteral("请填写名称并选择空闲键位。"));return;
            }
            state->draft={name->text(),{}};state->overflow=false;
            state->recording=key->currentData().toInt();dialog.accept();
        });
        const auto filter=QStringLiteral("PT Renew 宏 (*.ptkeys)");
        for (auto* b : {open,merge}) connect(b,&QPushButton::clicked,&dialog,[&,b]{
            QFile file(QFileDialog::getOpenFileName(&dialog,b->text(),{},filter));
            if (file.fileName().isEmpty()) return;
            if (!file.open(QIODevice::ReadOnly)) {message->setText(file.errorString());return;}
            const auto bytes=file.read(128*1024+1);
            if (file.error()!=QFile::NoError) {message->setText(file.errorString());return;}
            const auto reason=macros.load(bytes,b==merge);message->setText(reason);if (reason.isEmpty()) redraw();
        });
        connect(save,&QPushButton::clicked,&dialog,[&]{
            auto path=QFileDialog::getSaveFileName(&dialog,save->text(),{},filter);
            if (path.isEmpty()) return;
            if (QFileInfo(path).suffix().isEmpty()) path+=QStringLiteral(".ptkeys");
            const auto reason=writeNewFile(path,QStringLiteral("ptkeys"),macros.encode());
            message->setText(reason.isEmpty()?QStringLiteral("宏文件已另存。"):reason);
        });
        connect(done,&QPushButton::clicked,&dialog,&QDialog::accept);
        redraw();
        if (dialog.exec()!=QDialog::Accepted) return;
        state->macros=macros;state->enabled=enabled->isChecked();
        for (auto* shortcut : std::as_const(state->shortcuts)) {
            shortcut->setEnabled(false);
            shortcut->deleteLater();
        }
        state->shortcuts.clear();
        state->legacy = legacy;
        if (state->enabled) for (const auto& entry : legacy.entries()) {
            const auto plan = legacy.expand(entry.trigger);
            if (plan.commands.isEmpty()) continue;
            auto* hotkey = new QShortcut(QKeySequence::fromString(entry.shortcut(),QKeySequence::PortableText),canvas);
            hotkey->setContext(Qt::WidgetShortcut);
            hotkey->setAutoRepeat(false);
            state->shortcuts.append(hotkey);
            connect(hotkey,&QShortcut::activated,this,[startQueue,plan] { startQueue(plan); });
        }
        if (state->recording) control->setText(QStringLiteral("结束录制"));
        canvas->setFocus();
        if (manualCommands.isEmpty() || !state->enabled || state->recording || QApplication::activeModalWidget() != this) return;
        if (manualCommands == QStringList{"closeRequest"}) {
            QMessageBox question(QMessageBox::Question,QStringLiteral("原式宏请求退出"),QStringLiteral("是否关闭独立画板？此操作不会关闭主窗口。"),
                                 QMessageBox::Yes|QMessageBox::Cancel,this);
            question.setObjectName(QStringLiteral("legacyCloseRequest"));
            question.setDefaultButton(QMessageBox::Cancel);
            question.button(QMessageBox::Yes)->setText(QStringLiteral("关闭独立画板"));
            question.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
            if (question.exec() == QMessageBox::Yes) reject();
        } else if (manualCommands == QStringList{"defaults"}) {
            placementDefaults();
        } else if (manualCommands == QStringList{"item:moveText"}) {
            dispatchSelected(QStringLiteral("moveText"));
        } else if (manualCommands.size()==1 && manualCommands.first().startsWith("placeText:")) {
            placeText(manualCommands.first().mid(10));
        } else startQueue(manualPlan);
    });
}
}
