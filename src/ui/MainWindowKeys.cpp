#include "ui/MainWindow.h"
#include "application/CommandCatalog.h"
#include "ui/BoardCanvas.h"
#include "ui/LibraryBrowser.h"
#include "ui/StudioKeyEditor.h"
#include "io/NewFile.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSet>
#include <QShortcut>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <utility>

namespace pt {
namespace {
// 只在同一张表已完整展开（无环、未超深度和容量）后调用。
QString protectedKeyPrefix(const LegacyKeyTable& table,const LegacyKey& entry) {
    static const QList<QStringList> prefixes{
        {"<ESC>","<ESC>","E","T","<ENTER>"},
        {"<ESC>","<ESC>","E","P","<ENTER>"},
        {"<ESC>","<ESC>","E","V","<ENTER>"},
        {"<ESC>","<ESC>","E","S","<ENTER>","T"},
        {"<ESC>","<ESC>","P","S"},
        {"<ESC>","<ESC>","P","F"},
        {"<ESC>","<ESC>","P","A"},
        {"<ESC>","<ESC>","C","A"},
        {"<ESC>","<ESC>","C","S"},
        {"<ESC>","<ESC>","C","P"},
        {"<ESC>","<ESC>","C","V"}
    };
    QHash<QString,const LegacyKey*> bindings;
    for (const auto& definition : table.entries()) bindings.insert(definition.trigger,&definition);
    for (const auto& prefix : prefixes) {
        // 整个参数组都受保护，包括裸命令和第二、三项；对象编辑和文字正文还须有字段或正文。
        const bool grouped=prefix[2]=="C" || (prefix[2]=="P" && prefix[3]!="S");
        const auto matched=prefix.size()+(grouped ? 0 : 1);
        // 同一触发键既可能是原命令字面键，也可能是引入命令片段的调用。
        // 跨调用保留两种路径能匹配的长度，合并等价状态，不枚举所有中间字符串。
        using Offsets=QSet<qsizetype>;
        const auto scan=[&](auto&& self,const LegacyKey& body,Offsets offsets) -> Offsets {
            for (const auto& token : body.tokens) {
                if (offsets.isEmpty() || offsets.contains(matched)) break;
                const auto key=token.toUpper();
                const auto* child=bindings.value(key);
                auto next=child ? self(self,*child,offsets) : Offsets{};
                for (auto n : std::as_const(offsets))
                    if (n==prefix.size() || prefix[n]==key) next.insert(n+1);
                if (grouped) next.insert(0);
                offsets=std::move(next);
            }
            return offsets;
        };
        if (scan(scan,entry,{0}).contains(matched)) return prefix.mid(2).join(' ');
    }
    return {};
}
}

KeyExpansion MainWindow::boardKeyPlan(const LegacyKeyTable& table,const LegacyKey& entry,CommandValues* values) const {
    auto plan=table.expand(entry.trigger,false,LegacyKeyTable::Target::MainCanvas);
    if (!plan.depthLimit && !plan.queueFull && !plan.substitutedCharacter.isEmpty() && !entry.shortcut().isEmpty()) {
        const auto prefix=protectedKeyPrefix(table,entry);
        if (!prefix.isEmpty()) {
            plan.reason=QStringLiteral("%1 序列与单字符嵌套宏“%2”冲突，请核对依赖或改用功能键").arg(prefix,plan.substitutedCharacter);
            plan.commands.clear();
            return plan;
        }
    }
    if (plan.commands.isEmpty()) return plan;
    const auto direct=entry.tokens.mid(0,4).join('|').toUpper();
    const bool rawText=(direct=="<ESC>|<ESC>|P|S" && entry.tokens.size()>4)
        || (direct=="<ESC>|<ESC>|E|S" && entry.tokens.size()>6 && entry.tokens.at(4)=="<ENTER>"
            && entry.tokens.at(5).toUpper()=="T");
    if (rawText && plan.keys!=entry.tokens) {
        plan.reason=QStringLiteral("丝印正文与嵌套宏冲突，请核对触发键");
        plan.commands.clear();
        return plan;
    }
    const auto chord=QKeySequence::fromString(entry.shortcut(),QKeySequence::PortableText);
    for (const auto* action : m_actions) {
        if (action->shortcuts().contains(chord)) {
            plan.reason=QStringLiteral("已由主窗口命令占用：")+action->text();
            plan.commands.clear();
            return plan;
        }
    }
    // 只将含义相同的命令交给现有主窗入口；没有对应项时连同前缀一起拒绝。
    static const QMap<QString,QString> actions{
        {"in","view.zoom_in"},{"out","view.zoom_out"},{"fit","view.reset"},{"redraw","view.redraw"},
        {"origin","jump.origin"},{"clearHighlight","highlight.reset"},{"drc","netlist.drc"},
        {"restore","edit.undelete"},{"repeat","edit.repeat"},{"split","move.break"},{"item:editTrack","edit.track"},
        {"item:editText","edit.string"},{"item:editArc","edit.arc"},{"item:editFill","edit.fill"},
        {"item:editPad","edit.pad"},{"item:editVia","edit.via"},{"item:editPart","edit.component"}
    };
    if (plan.commands.size()==1) {
        const auto command=plan.commands.first();
        const bool literal=command.startsWith("placeText:") || command.startsWith("item:valueText:");
        if (literal && plan.keys!=entry.tokens) {
            plan.reason=QStringLiteral("丝印正文不能由嵌套宏展开，请检查单字符触发键");
            plan.commands.clear();
            return plan;
        }
        if (command=="text" || command.startsWith("placeText:")) {
            if (values) {
                values->field="valueText";
                values->text=command.section(':',1);
            }
            plan.commands={QStringLiteral("place.string")};
            plan.exclusive=true;
            return plan;
        }
        if (command.startsWith("item:")) {
            const auto field=command.section(':',1,1);
            // 只接通主画布已有的可编辑字段。数值和整条独占序列由原式表统一校验。
            static const QMap<QString,QString> editors{
                {"widthTrack","edit.width"},
                {"radiusArc","edit.arc"},{"widthArc","edit.arc"},
                {"valueText","edit.string"},{"heightText","edit.string"},{"strokeText","edit.string"},
                {"widthPad","edit.pad"},{"heightPad","edit.pad"},
                {"sizeVia","edit.via"},{"drillVia","edit.via"}
            };
            if (field=="namePad" || field=="drillPad") {
                plan.reason=QStringLiteral("主画布不支持修改焊盘名称或钻孔");
                plan.commands.clear();
                return plan;
            }
            const auto editor=editors.constFind(field);
            if (editor!=editors.cend()) {
                if (values) {
                    values->field=field;
                    const auto value=command.section(':',2);
                    if (field=="valueText") values->text=value;
                    else if (!value.isEmpty()) values->numbers.insert(field,value.toInt());
                }
                plan.commands={editor.value()};
                return plan;
            }
        }
    }
    // 无参数的各类跳转共用 jump，须从展开后的菜单键区分目标类型。
    if (plan.commands.size()==1 && (plan.commands.first()=="jump" || plan.commands.first().startsWith("jump:"))) {
        const auto command=plan.commands.first();
        const auto kind=command=="jump" ? plan.keys.last().toUpper() : command.section(':',1,1);
        static const QMap<QString,QString> named{{"S","jump.string"},{"P","jump.pad"},{"C","jump.component"},{"N","jump.net"}};
        if (named.contains(kind)) {
            if (command!="jump" && values) values->text=command.section(':',2);
            plan.commands={named.value(kind)};
            return plan;
        }
        if (kind=="L") {
            if (command!="jump" && values) {
                values->numbers.insert("jumpX",command.section(':',2,2).toInt());
                values->numbers.insert("jumpY",command.section(':',3,3).toInt());
            }
            plan.commands={QStringLiteral("jump.location")};
            return plan;
        }
    }
    if (plan.commands.size()==1 && plan.commands.first().startsWith("restore:")) {
        if (values) values->numbers.insert("restore",plan.commands.first().section(':',1).toInt());
        plan.commands={QStringLiteral("edit.undelete")};
        return plan;
    }
    // 解释器已核准整条同组序列。合成一次独占调度，取消或失效时不留下第一项。
    const auto firstField=plan.commands.first().section(':',0,0);
    static const QMap<QString,QString> parameterActions{
        {"padWidth","current.pad"}, {"padHeight","current.pad"}, {"viaOuter","current.via"}, {"viaDrill","current.via"},
        {"fillWidth","place.fill"}, {"fillHeight","place.fill"}, {"arcRadius","place.arc"}, {"arcStroke","place.arc"},
        {"arcQuadrants","place.arc"}, {"arcWidth","current.arc_width"}, {"textHeight","current.text_height"}
    };
    if (parameterActions.contains(firstField)) {
        if (values) {
            values->field=firstField;
            for (const auto& command : std::as_const(plan.commands))
                if (command.contains(':')) values->numbers.insert(command.section(':',0,0),command.section(':',1).toInt());
        }
        plan.commands={parameterActions.value(firstField)};
        plan.commandKeys={plan.keys.size()};
        return plan;
    }
    // 放线参数只预填当前设置，绝不把原式 P T 解释为带板框的 P W。
    const auto& start=plan.commands.first();
    if (start=="chooseLayer" || start=="width" || start.startsWith("copper:") || start.startsWith("trackWidth:")) {
        NumericValues settings;
        const bool bare=start=="chooseLayer" || start=="width";
        for (const auto& command : std::as_const(plan.commands)) {
            if (bare && plan.commands.size()==1) break;
            const auto field=command.section(':',0,0);
            if ((field!="copper" && field!="trackWidth") || settings.contains(field)) {
                plan.reason=QStringLiteral("当前信号层与线宽只能各指定一次，不能混入其它命令");
                plan.commands.clear();
                return plan;
            }
            settings.insert(field,command.section(':',1).toInt());
        }
        const bool layer=start=="chooseLayer" || start.startsWith("copper:");
        plan.commands={layer ? QStringLiteral("current.layer") : QStringLiteral("current.track_width")};
        plan.commandKeys={plan.keys.size()};
        plan.exclusive=true;
        if (values) values->numbers=settings;
        return plan;
    }
    // 带参数的重复放置只打开一个核对窗口；取消时不能留下已执行的设置前缀。
    NumericValues pending;
    QString first;
    bool execute=false;
    for (const auto& command : std::as_const(plan.commands)) {
        const auto field=command.section(':',0,0);
        if (field=="repeat") execute=true;
        if (!command.contains(':') || (field!="repeat" && field!="repeatCount" && field!="repeatX" && field!="repeatY")) continue;
        if (first.isEmpty()) first=field;
        if (pending.contains(field)) {
            plan.reason=QStringLiteral("重复放置参数不能重复指定");
            plan.commands.clear();
            return plan;
        }
        pending.insert(field,command.section(':',1).toInt());
    }
    if (!pending.isEmpty()) {
        const auto expected=pending.size()+(execute && !pending.contains("repeat") ? 1 : 0);
        if (plan.commands.size()!=expected || !trackPlacementUserEntryAvailable()) {
            plan.reason=QStringLiteral("重复放置参数只能与同组设置或末尾执行命令组合");
            plan.commands.clear();
            return plan;
        }
        const QString id=execute ? QStringLiteral("edit.repeat") : first=="repeatX" ? QStringLiteral("repeat.x")
                        : first=="repeatY" ? QStringLiteral("repeat.y") : QStringLiteral("repeat.count");
        plan.commands={id};
        plan.commandKeys={plan.keys.size()};
        plan.exclusive=true;
        if (values) values->numbers=pending;
        return plan;
    }
    QStringList mapped;
    for (const auto& command : std::as_const(plan.commands)) {
        const auto name=actions.value(command);
        if (name.isEmpty() || !m_actions.contains(name)) {
            plan.reason=QStringLiteral("主画布不支持该序列");
            plan.commands.clear();
            return plan;
        }
        mapped.append(name);
    }
    plan.commands=mapped;
    return plan;
}

bool MainWindow::boardKeysActive() const {
    return m_boardKeysEnabled && !m_pointer && !m_pointerBusy && m_notifyingBoardKey.isEmpty() && !m_loading && !m_confirmingDiscard && m_canvas->hasFocus()
        && !QApplication::activeModalWidget() && !QApplication::activePopupWidget() && !m_libraryBrowser->isActiveWindow()
        && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode() && !m_canvas->definingBlock()
        && m_canvas->document() && m_canvas->document()==m_editSession.document().get();
}

void MainWindow::stopBoardKeys() {
    ++m_keyContextGeneration;
    if (m_boardTimer) m_boardTimer->stop();
    m_boardQueue.clear();
    m_keyValues={};
}

void MainWindow::configureBoardKeys() {
    stopBoardKeys();
    auto candidate=m_boardKeys;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("boardKeyDialog"));
    dialog.setWindowTitle(QStringLiteral("主画布快捷键与宏 · 原式 KEY"));
    dialog.resize(720,440);
    auto* layout=new QVBoxLayout(&dialog);
    auto* enabled=new QCheckBox(QStringLiteral("仅在主画布有焦点且不在取点、测量或框选时启用"),&dialog);
    enabled->setObjectName(QStringLiteral("boardKeysEnabled"));
    enabled->setChecked(m_boardKeysEnabled);
    layout->addWidget(enabled);
    layout->addWidget(new QLabel(QStringLiteral("不覆盖内置快捷键。仅调用已开放的视图、检查或编辑窗口，不代替确认。\n主窗口与独立画板分别维护宏表。取消丢弃本次变动，关闭程序前请另存。"),&dialog));
    auto* list=new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("boardKeyList"));
    layout->addWidget(list);
    auto* message=new QLabel(&dialog);
    message->setObjectName(QStringLiteral("boardKeyNotice"));
    message->setTextFormat(Qt::PlainText);
    message->setWordWrap(true);
    layout->addWidget(message);
    auto* row=new QHBoxLayout;
    layout->addLayout(row);
    const auto button=[&](const char* id,const QString& label) {
        auto* b=new QPushButton(label,&dialog);
        b->setObjectName(QString::fromLatin1(id));
        b->setAutoDefault(false);
        row->addWidget(b);
        return b;
    };
    auto* open=button("boardKeyOpen",QStringLiteral("载入…"));
    auto* merge=button("boardKeyMerge",QStringLiteral("选择合并…"));
    auto* save=button("boardKeySave",QStringLiteral("另存 KEY…"));
    auto* create=button("boardKeyNew",QStringLiteral("新建／录制…"));
    auto* edit=button("boardKeyEdit",QStringLiteral("编辑…"));
    auto* remove=button("boardKeyRemove",QStringLiteral("移除"));
    const auto refresh=[&](int index) {
        list->clear();
        int ready=0;
        for (const auto& entry : candidate.entries()) {
            CommandValues values;
            const auto plan=boardKeyPlan(candidate,entry,&values);
            QString state=QStringLiteral("仅保留 · ")+plan.reason;
            if (!plan.commands.isEmpty()) {
                ++ready;
                QStringList names;
                for (const auto& id : plan.commands.mid(0,4)) names.append(m_actions.value(id)->text());
                state=QStringLiteral("可绑定 · %1 步 · %2").arg(plan.commands.size()).arg(names.join(QStringLiteral("、")));
                if (!values.numbers.isEmpty() || !values.text.isEmpty()) state+=QStringLiteral("（参数须核对）");
                else if (!values.field.isEmpty()) state+=QStringLiteral("（定位字段）");
                if ((plan.commands.first()=="current.pad" && plan.keys.size()>4)
                    || (plan.commands.first()=="place.fill" && plan.keys.size()>4)
                    || (plan.commands.first()=="place.arc" && plan.keys.size()>4 && plan.keys.at(4)!="<ENTER>")
                    || values.field=="viaDrill" || values.numbers.contains("viaDrill"))
                    state+=QStringLiteral(" · PT Renew 专用");
            }
            list->addItem(QStringLiteral("%1 · %2 · %3").arg(entry.trigger,entry.name,state));
        }
        list->setCurrentRow(qMin(index,list->count()-1));
        for (auto* b : {edit,remove,save}) b->setEnabled(list->count()>0);
        create->setEnabled(list->count()<48);
        message->setText(QStringLiteral("共 %1 条，可绑定 %2 条。实际执行还须满足各菜单命令的板图与选择条件。").arg(list->count()).arg(ready));
    };
    const auto filter=QStringLiteral("原式宏表 (*.key *.KEY)");
    for (auto* b : {open,merge}) connect(b,&QPushButton::clicked,&dialog,[&,b] {
        QFile input(QFileDialog::getOpenFileName(&dialog,b->text(),{},filter));
        if (input.fileName().isEmpty()) return;
        if (!input.open(QIODevice::ReadOnly)) { message->setText(input.errorString()); return; }
        const auto bytes=input.read(128*1024+1);
        if (input.error()!=QFile::NoError) { message->setText(input.errorString()); return; }
        LegacyKeyTable incoming;
        const auto error=incoming.read(bytes,false);
        if (!error.isEmpty()) { message->setText(error); return; }
        if (b==open) { candidate=incoming; refresh(0); return; }
        const auto index=selectLegacyKey(&dialog,incoming,&candidate);
        if (index>=0) refresh(int(index));
    });
    for (auto* b : {create,edit}) connect(b,&QPushButton::clicked,&dialog,[&,b] {
        const auto index=b==create ? -1 : list->currentRow();
        if (b==edit && index<0) return;
        if (editLegacyKey(&dialog,candidate,index)) refresh(index<0 ? int(candidate.entries().size())-1 : index);
    });
    connect(remove,&QPushButton::clicked,&dialog,[&] {
        const auto index=list->currentRow();
        candidate.erase(index);
        refresh(index);
    });
    connect(save,&QPushButton::clicked,&dialog,[&] {
        auto path=QFileDialog::getSaveFileName(&dialog,save->text(),{},filter);
        if (path.isEmpty()) return;
        if (QFileInfo(path).suffix().isEmpty()) path+=QStringLiteral(".key");
        const auto error=writeNewFile(path,QStringLiteral("key"),candidate.encode());
        message->setText(error.isEmpty() ? QStringLiteral("宏表已另存。") : error);
    });
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    refresh(0);
    if (dialog.exec()!=QDialog::Accepted || m_loading || m_confirmingDiscard) return;
    stopBoardKeys();
    for (auto* key : std::as_const(m_boardShortcuts)) { key->setEnabled(false); key->deleteLater(); }
    m_boardShortcuts.clear();
    m_boardKeys=candidate;
    m_boardKeysEnabled=enabled->isChecked();
    if (!m_boardKeysEnabled) return;
    if (!m_boardTimer) {
        m_boardTimer=new QTimer(this);
        m_boardTimer->setInterval(1);
        connect(m_boardTimer,&QTimer::timeout,this,[this] {
            if (!boardKeysActive() || m_keyRevision!=m_editSession.revision() || m_keyLoad!=m_loadGeneration
                || m_keySelection!=m_canvas->selection()) { stopBoardKeys(); return; }
            const auto id=m_boardQueue.takeNext();
            auto* action=m_actions.value(id);
            if (!m_boardQueue.remainingKeys()) m_boardTimer->stop();
            if (!action || !action->isEnabled()) { stopBoardKeys(); return; }
            if (m_keyValues.isEmpty()) action->trigger();
            else {
                const auto values=std::exchange(m_keyValues,CommandValues{});
                executeCommand(id,values);
            }
        });
    }
    for (const auto& entry : m_boardKeys.entries()) {
        CommandValues values;
        const auto plan=boardKeyPlan(m_boardKeys,entry,&values);
        if (plan.commands.isEmpty()) continue;
        auto* key=new QShortcut(QKeySequence::fromString(entry.shortcut(),QKeySequence::PortableText),m_canvas);
        key->setContext(Qt::WidgetShortcut);
        key->setAutoRepeat(false);
        m_boardShortcuts.append(key);
        connect(key,&QShortcut::activated,this,[this,plan,values] {
            if (!boardKeysActive()) return;
            if (m_keyRevision!=m_editSession.revision() || m_keyLoad!=m_loadGeneration || m_keySelection!=m_canvas->selection()) stopBoardKeys();
            for (const auto& id : plan.commands) if (!m_actions.value(id)->isEnabled()) {
                statusBar()->showMessage(QStringLiteral("所需命令当前不可用，未执行本次宏。"),6000);
                return;
            }
            const auto error=m_boardQueue.enqueue(plan);
            if (!error.isEmpty()) { statusBar()->showMessage(error,6000); return; }
            m_keyValues=values;
            m_keyRevision=m_editSession.revision();
            m_keyLoad=m_loadGeneration;
            m_keySelection=m_canvas->selection();
            if (!m_boardTimer->isActive()) m_boardTimer->start();
        });
    }
    m_canvas->setFocus(Qt::ShortcutFocusReason);
}
}
