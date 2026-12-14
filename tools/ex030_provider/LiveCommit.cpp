// 独立提交校准：进程内建立预选和位移，Windows 模式仅接受外部无障碍按钮动作。
#include "FileDialogTestEnvironment.h"
#include "CommitFixture.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"

#include <QAccessible>
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QTimer>

namespace {
qint64 ticks() {
    LARGE_INTEGER qpc{};
    return QueryPerformanceCounter(&qpc) ? qpc.QuadPart : 0;
}
HWND handle(QWidget* w) { return reinterpret_cast<HWND>(w->internalWinId()); }
QString id(HWND h) { return QString::number(quintptr(h)); }

QJsonArray tracks(const pt::BoardDocument& doc) {
    QJsonArray rows;
    for (const auto& t : doc.tracks) {
        rows.append(QJsonArray{t.start.x(), t.start.y(), t.end.x(), t.end.y(), t.width, t.layer,
            t.extra.value_or(-1), qint64(t.source.line), qint64(t.source.component), t.source.byteOffset,
            qint64(t.identity.value)});
    }
    return rows;
}

class RejectInput final : public QObject {
public:
    bool failed = false;
    bool eventFilter(QObject*, QEvent* e) override {
        switch (e->type()) {
        case QEvent::KeyPress: case QEvent::KeyRelease: case QEvent::Shortcut:
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick:
        case QEvent::TouchBegin: case QEvent::TabletPress: case QEvent::Wheel: case QEvent::Drop:
            failed = true;
            return true;
        default: return false;
        }
    }
};
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const bool dry = QByteArray(argv[1]) == "--self-test";
    const QByteArray platform = dry ? "offscreen" : "windows";
    if ((!dry && QByteArray(argv[1]) != "--external-commit") || qgetenv("QT_QPA_PLATFORM") != platform) return 2;
    pt::test::FileDialogTestEnvironment env;
    LARGE_INTEGER hz{};
    if (!env.initialize(argc, argv) || QApplication::platformName() != QString::fromLatin1(platform) ||
        QByteArray(qVersion()) != "6.12.0" || !fixture() || !QueryPerformanceFrequency(&hz) || hz.QuadPart != 10000000) return 3;
    QFile log("qt.jsonl");
    if (!log.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return 4;
    qApp->setQuitOnLastWindowClosed(false);
    RejectInput input;
    pt::MainWindow w;
    w.show();
    auto* canvas = w.findChild<pt::BoardCanvas*>("boardCanvas");
    auto* move = w.findChild<QAction*>("move.track");
    const pt::PrimitiveId ft{pt::PrimitiveKind::Track,1};
    if (!canvas || !move || !w.inspectFile(QFileInfo("A.PCB").absoluteFilePath()) ||
        !canvas->focusPrimitive(ft) || !move->isEnabled()) return 5;
    const auto& edit = w.editSession();
    const auto original = edit.original(), before = edit.document();
    if (!original || !before || edit.revision()!=2 || edit.dirty() || edit.canUndo() || edit.canRedo()) return 6;
    const auto main = handle(&w);
    HWND other = nullptr;
    QPointer<QDialog> dialog;
    QPointer<QLineEdit> x, y;
    QPointer<QPushButton> button;
    int commands=0, pressed=0, released=0, accepted=0, clicked=0, destroyed=0;
    bool armed=false, failed=false, moved=false, buttonFocus=false;
    QString error;
    const auto fail = [&](const QString& why) { failed=true; if (error.isEmpty()) error=why; };
    const auto write = [&](const char* event, const char* phase="event") {
        const qint64 now = ticks();
        const bool modal = dialog && QApplication::activeModalWidget()==dialog && dialog->isVisible();
        const auto* focus = QApplication::focusWidget();
        if (input.failed) fail("出现非许可键鼠事件");
        QJsonObject row{{"event",event},{"phase",phase},{"ms",now/10000},{"qpc",now},
            {"mode",dry ? "self-test" : "external-commit"},{"platform",QApplication::platformName()},
            {"pid",int(QCoreApplication::applicationPid())},{"thread",qint64(GetCurrentThreadId())},
            {"main",id(main)},{"other",id(other)},{"focus",focus && focus==y ? "y" : focus && focus==button ? "button" : focus==canvas ? "canvas" : "other"},
            {"move",modal},{"down",button && button->isDown()},{"x",x ? x->text() : QString()},
            {"y",y ? y->text() : QString()},{"commands",commands},{"selected",canvas->selection()==ft},
            {"dirty",edit.dirty()},{"undo",edit.canUndo()},{"redo",edit.canRedo()},{"revision",qint64(edit.revision())},
            {"ready",QByteArray(phase)!="event" && !failed},{"valid",!failed},{"error",error},
            {"gone",!dry && other && destroyed==1 && !IsWindow(other)},
            {"pending",!w.findChildren<QFutureWatcherBase*>().isEmpty()}};
        if (row["ready"].toBool() && edit.document()) row.insert("tracks",tracks(*edit.document()));
        const auto line = QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n';
        if (log.write(line)!=line.size() || !log.flush()) fail("记录失败");
    };
    const auto unchanged = [&] {
        return edit.original()==original && edit.document()==before && edit.revision()==2 && canvas->selection()==ft &&
            !edit.dirty() && !edit.canUndo() && !edit.canRedo() && commands==1 && !input.failed &&
            dialog && dialog->isVisible() && QApplication::activeModalWidget()==dialog && dialog->parentWidget()==&w &&
            handle(dialog)==other && handle(&w)==main && x && y && x->text()=="20" && y->text()=="15" &&
            button && button->isEnabled() && button->isVisible() && button->text()=="移动";
    };
    const auto correct = [&] {
        const auto after=edit.document();
        return !failed && !input.failed && commands==1 && pressed==1 && released==1 && clicked==1 && accepted==1 &&
            destroyed==1 && !dialog && !button && !QApplication::activeModalWidget() && edit.original()==original &&
            after && after!=before && canvas->document()==after.get() && !canvas->selection() && edit.revision()==3 &&
            edit.dirty() && edit.canUndo() && !edit.canRedo() && movedOnce(*before,*after) && handle(&w)==main &&
            (dry || !IsWindow(other));
    };
    QObject::connect(&w,&pt::MainWindow::commandInvoked,&w,[&](const QString& name) {
        if (++commands!=1 || name!="move.track") fail("命令变化");
    });
    QTimer timer, timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout,&QTimer::timeout,&w,[&] {
        fail("提交等待超时");
        write("timeout");
        if (dialog) dialog->reject();
        else qApp->exit(10);
    });
    timeout.start(dry ? 3000 : 35000);
    QObject::connect(&timer,&QTimer::timeout,&w,[&] {
        if (pressed) return;
        // 原框 UIA 在调用期间可能先把焦点交给唯一移动按钮。此时绝不再产生就绪记录。
        // 不在嵌套的无障碍调用中销毁目标，收到的转焦仍须由父级逐项对照调用时钟。
        if (buttonFocus && unchanged() && dialog->focusWidget()==button &&
            (dry || (QApplication::focusWidget()==button && GetForegroundWindow()==other && GetFocus()==other))) return;
        const bool ready = !buttonFocus && unchanged() && !button->isDown() && dialog->focusWidget()==y &&
            (dry || (QApplication::focusWidget()==y && GetForegroundWindow()==other && GetFocus()==other));
        if (!ready) {
            if (armed || failed || input.failed) {
                fail("等待中原框、焦点或输入变化"); write("lost"); timer.stop();
            }
            return;
        }
        armed=true;
        write("ready","values");
        if (dry) {
            timer.stop();
            // 离屏模拟焦点先行，不在 Windows 模式内选按钮或调用动作。
            button->setFocus(Qt::OtherFocusReason);
            auto* iface = QAccessible::queryAccessibleInterface(button);
            auto* api = iface ? iface->actionInterface() : nullptr;
            if (!api) { fail("无自检接口"); dialog->reject(); return; }
            api->doAction(QAccessibleActionInterface::pressAction());
        }
    });
    QTimer::singleShot(0,&w,[&] {
        dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dialog || dialog->parentWidget()!=&w || dialog->objectName()!="moveTrackDialog") { fail("原框不符"); return; }
        x=dialog->findChild<QLineEdit*>("moveDeltaX");
        y=dialog->findChild<QLineEdit*>("moveDeltaY");
        auto* box=dialog->findChild<QDialogButtonBox*>();
        if (!x || !y || !box || x->text()!="0" || y->text()!="0" || box->buttons().size()!=2) {
            fail("初值或按钮组不符"); dialog->reject(); return;
        }
        button=box->button(QDialogButtonBox::Ok);
        auto* cancel=box->button(QDialogButtonBox::Cancel);
        if (!button || !cancel || cancel->text()!="取消" || button->text()!="移动") {
            fail("按钮不符"); dialog->reject(); return;
        }
        // 专槽的起点，不把预置值计为外部输入，不激活窗口。
        x->setText("20"); y->setText("15"); y->setFocus(Qt::OtherFocusReason);
        other=handle(dialog);
        for (auto* field : {x.data(),y.data()})
            QObject::connect(field,&QLineEdit::textChanged,&w,[&] { fail("预置字段被改写"); });
        QObject::connect(qApp,&QApplication::focusChanged,&timer,[&](QWidget* old,QWidget* current) {
            if (!armed || pressed || !dialog) return;
            if (buttonFocus || old!=y || current!=button || !unchanged() ||
                (!dry && (GetForegroundWindow()!=other || GetFocus()!=other))) {
                fail("提交前焦点偏离原框或转至非目标控件"); write("lost"); return;
            }
            buttonFocus=true;
            write("button-focus");
        });
        QObject::connect(button,&QPushButton::pressed,&w,[&] {
            timer.stop();
            if (!armed || ++pressed!=1 || !unchanged()) fail("非预期按下");
            write("pressed");
        });
        QObject::connect(button,&QPushButton::released,&w,[&] {
            if (pressed!=1 || ++released!=1 || !unchanged()) fail("非预期释放");
            write("released");
        });
        QObject::connect(dialog,&QDialog::accepted,&w,[&] { ++accepted; write("accepted"); });
        QObject::connect(button,&QPushButton::clicked,&w,[&] { ++clicked; write("clicked"); });
        QObject::connect(dialog,&QObject::destroyed,&w,[&] {
            ++destroyed; dialog.clear(); button.clear(); x.clear(); y.clear(); write("destroyed");
        });
        timer.start(40);
    });
    qApp->installEventFilter(&input);
    move->trigger();
    timer.stop(); timeout.stop();
    if (!correct() || !fixture()) { fail("提交或原框销毁未通过"); write("failed"); return 8; }
    // 模态循环已退栈。只等自然主窗恢复，保留时间供外部独立核验，不延长对话框寿命。
    QTimer::singleShot(150,&w,[&] {
        moved=correct() && (dry || (GetForegroundWindow()==main && GetFocus()==main && QApplication::focusWidget()==canvas));
        if (!moved) fail("主窗或几何未恢复");
        write("verified","moved");
    });
    QTimer::singleShot(dry ? 300 : 4000,&w,[&] {
        if (!moved || !correct() || !fixture()) fail("退出前状态变化");
        write("end","end");
        qApp->exit(failed ? 9 : 0);
    });
    return qApp->exec();
}
