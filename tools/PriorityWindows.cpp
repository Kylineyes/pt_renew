// 第一优先级：同批产品库的独立交互探针。不向桌面、发行进程或第三方窗口发键。
#include "CliProbeCommon.h"
#ifdef PT_COLD_UIA
#include <commctrl.h>
#endif
#ifdef PT_WORKER_WINDOW
#include "PriorityGate.h"
#include <mutex>
#endif
#include "ui/LibraryBrowser.h"
#include <QCryptographicHash>
#include <QClipboard>
#include <QCompleter>
#include <QScrollBar>
#include <QSplitter>
#include <functional>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QSessionManager>
#include <QTimer>
#include <QEventLoop>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QWindow>
#include <QToolButton>
#ifdef PT_OFFLINE_SESSION
#include <QScopedValueRollback>
#include <QtGui/private/qguiapplication_p.h>
#include <QtGui/private/qsessionmanager_p.h>
#include <QtGui/qpa/qplatformsessionmanager.h>
static_assert(QT_VERSION==QT_VERSION_CHECK(6,12,0));
#endif
#include <QStyleOptionViewItem>

namespace {
using namespace pt;
qint64 tick() { LARGE_INTEGER t{}; QueryPerformanceCounter(&t); return t.QuadPart; }
bool live=false;
DWORD stamp=0;
QFile journal;
void note(QJsonObject obj) {
#ifdef PT_WORKER_WINDOW
    static std::mutex lock;
    const std::lock_guard guard(lock);
    obj["tid"]=qint64(GetCurrentThreadId());
#endif
    obj["tick"]=tick(); obj["pid"]=qint64(GetCurrentProcessId());
    auto line=QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n';
    if (journal.write(line)!=line.size() || !journal.flush()) std::abort();
}
void message(QtMsgType level,const QMessageLogContext&,const QString& text) {
    if (level>=QtWarningMsg) note({{"warning",text}});
}
bool ours(QWidget* w) {
    if (!w || !w->isVisible() || !w->windowHandle() || !w->windowHandle()->isExposed()) return false;
    if (!live) return true;
    LASTINPUTINFO info{sizeof(info)};
    DWORD pid=0;
    auto hwnd=GetForegroundWindow();
    return hwnd && hwnd==HWND(w->winId()) && GetWindowThreadProcessId(hwnd,&pid)==GetCurrentThreadId()
        && pid==GetCurrentProcessId() && GetLastInputInfo(&info) && info.dwTime==stamp;
}
#define CHECK(x) do { if (!(x)) { note({{"失败行",__LINE__},{"条件",#x}}); return false; } } while (false)

// 被动测量只允许未激活的本进程 Qt 窗口；与前景测试分批，不接受任何输入。
bool passiveWindow(QWidget* window,HWND initial) {
    LASTINPUTINFO input{sizeof(input)};
    DWORD pid=0;
    return live && initial && GetForegroundWindow()==initial && GetLastInputInfo(&input) && input.dwTime==stamp
        && window && window->testAttribute(Qt::WA_ShowWithoutActivating) && window->isVisible()
        && window->windowHandle() && window->windowHandle()->isExposed() && !QApplication::focusWidget()
        && !QApplication::activeWindow() && !GetActiveWindow() && !GetFocus()
        && GetWindowThreadProcessId(HWND(window->winId()),&pid)==GetCurrentThreadId() && pid==GetCurrentProcessId();
}

// 只抓当前测试窗口的 Qt 客户区，禁止回落到桌面或其它窗口。
bool capture(QWidget* w,const QString& phase,QJsonObject record={},HWND passive=nullptr) {
    const auto begin=tick();
    CHECK(passive ? passiveWindow(w,passive) : ours(w));
    record["phase"]=phase;
    record["hwnd"]=QString::number(w->winId());
    record["focus"]=QApplication::focusWidget()?QApplication::focusWidget()->objectName():QString();
    if (live) {
        const auto image=w->grab();
        QFile file(phase+".png");
        CHECK(!image.isNull() && file.open(QIODevice::NewOnly|QIODevice::WriteOnly) && image.save(&file,"PNG") && file.flush());
        file.close();
        CHECK(file.open(QIODevice::ReadOnly));
        record["sha"]=QString::fromLatin1(QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256).toHex());
    }
    CHECK(passive ? passiveWindow(w,passive) : ours(w));
    record["elapsed"]=tick()-begin;
    CHECK(record["elapsed"].toInteger()<5000000);
    note(record);
    return true;
}
bool drain(MainWindow& w) {
    return QTest::qWaitFor([&]{return w.findChildren<QFutureWatcherBase*>().isEmpty()
        && QThreadPool::globalInstance()->activeThreadCount()==0;},3000);
}
bool key(QWidget* w,Qt::Key k,Qt::KeyboardModifiers mods=Qt::NoModifier) {
    const auto start=tick();
    CHECK(ours(w));
    auto* focus=QApplication::focusWidget();
    note({{"key",int(k)},{"modifiers",int(mods)},{"focus",focus?focus->objectName():QString()},
          {"active",w->isActiveWindow()},{"popup",bool(QApplication::activePopupWidget())}});
    CHECK(focus && focus->window()==w && w->isActiveWindow());
    QTest::keyClick(w->windowHandle(),k,mods);
    CHECK(tick()-start<5000000);
    return true;
}
bool click(QWidget* w,QWidget* child,QPoint at) {
    const auto pt=child->mapTo(w,at);
    CHECK(ours(w) && !QApplication::activePopupWidget() && child->visibleRegion().contains(at) && w->childAt(pt)==child);
    QTest::mouseClick(w->windowHandle(),Qt::LeftButton,Qt::NoModifier,pt);
    return true;
}

// Qt 认为窗口活动并不代表它是 Win32 前景。只记本窗口及布尔结果，不记录外部窗口身份。
bool foregroundWitness(QWidget* top,const QString& stage,bool qtWait=true) {
    const HWND hwnd=HWND(top->winId());
    const auto front=GetForegroundWindow();
    DWORD pid=0;
    const auto tid=GetWindowThreadProcessId(hwnd,&pid);
    LASTINPUTINFO info{sizeof(info)};
    const bool unchanged=GetLastInputInfo(&info) && info.dwTime==stamp;
    const bool exposed=top->isVisible() && top->windowHandle() && top->windowHandle()->isExposed();
    const bool owned=tid==GetCurrentThreadId() && pid==GetCurrentProcessId();
    const bool active=GetActiveWindow()==hwnd;
    const bool focused=GetFocus()==hwnd;
    const bool qtActive=QApplication::activeWindow()==top && top->isActiveWindow();
    note({{"foregroundCheck",stage},{"hwnd",QString::number(top->winId())},{"thread",qint64(tid)},
          {"exposed",exposed},{"owned",owned},{"unchanged",unchanged},{"hasFront",front!=nullptr},
          {"frontMatches",front==hwnd},{"nativeActive",active},{"nativeFocus",focused},{"qtActive",qtActive},
          {"qtFocus",QApplication::focusWidget()?QApplication::focusWidget()->objectName():QString()},
          {"qtWait",qtWait}});
    return qtWait && live && exposed && owned && unchanged && front==hwnd && active && focused && qtActive && ours(top);
}

// 仅观察目标画布实际收到的按下和释放，不能从选中状态倒推曾收到点击。
struct CanvasClick final : QObject {
    QJsonArray events;
    bool eventFilter(QObject* target,QEvent* event) override {
        const auto type=event->type();
        if (type==QEvent::MouseButtonPress || type==QEvent::MouseButtonRelease || type==QEvent::MouseButtonDblClick) {
            auto* mouse=static_cast<QMouseEvent*>(event);
            const auto point=mouse->position().toPoint();
            events.append(QJsonObject{{"press",type==QEvent::MouseButtonPress},{"release",type==QEvent::MouseButtonRelease},
                                      {"left",mouse->button()==Qt::LeftButton},{"x",point.x()},{"y",point.y()},
                                      {"guard",ours(static_cast<QWidget*>(target)->window())}});
        }
        return false;
    }
};

bool witnessedClick(QWidget* top,BoardCanvas* area,QPoint at) {
    CHECK(area && area->document() && !area->selection());
    if (live) CHECK(foregroundWitness(top,"beforeClick"));
    else CHECK(QApplication::platformName()=="offscreen");
    CanvasClick witness;
    area->installEventFilter(&witness);
    const bool sent=click(top,area,at);
    area->removeEventFilter(&witness);
    const auto id=area->selection();
    const bool hit=id && id->kind==PrimitiveKind::Track && id->index==0;
    note({{"clickTarget",area->objectName()},{"hwnd",QString::number(top->winId())},{"events",witness.events},
          {"x",at.x()},{"y",at.y()},{"hash",area->document()?area->document()->sha256:QString()},
          {"focus",area->hasFocus()},{"hit",hit}});
    CHECK(sent && hit && area->hasFocus() && witness.events.size()==2);
    if (live) CHECK(foregroundWitness(top,"afterClick"));
    for (int i=0;i<2;++i) {
        const auto event=witness.events[i].toObject();
        CHECK(event["press"].toBool()==(i==0) && event["release"].toBool()==(i==1)
              && event["left"].toBool() && event["guard"].toBool() && event["x"].toInt()==at.x() && event["y"].toInt()==at.y());
    }
    return true;
}

// 仅检查本次调用的前台对话框；不扫桌面，不发全局键鼠，不依赖 Qt 定时器。
QString nativeText(HWND h,bool kind=false) {
    wchar_t buf[1024]{};
    auto n=kind?GetClassNameW(h,buf,1024):GetWindowTextW(h,buf,1024);
    return QString::fromWCharArray(buf,n);
}
bool foreground(HWND h,HWND owner) {
    LASTINPUTINFO input{sizeof(input)};
    DWORD pid=0;
    return h && h==GetForegroundWindow() && IsWindowVisible(h) && IsWindowEnabled(h)
        && GetWindowThreadProcessId(h,&pid)==GetCurrentThreadId() && pid==GetCurrentProcessId()
        && GetWindow(h,GW_OWNER)==owner && !IsWindowEnabled(owner)
        && GetLastInputInfo(&input) && input.dwTime==stamp;
}
struct NativeDispatch {
    inline static NativeDispatch* current=nullptr;
    MainWindow& w;
    const bool replace;
    const QString b,output;
    LibraryBrowser* library=nullptr;
    bool openingLibrary() const {return library && !output.isEmpty();}
    UINT_PTR timer=0;
    HWND dialog=nullptr;
    qint64 begin=0,seen=0;
    bool busy=false,failed=false,sent=false,warned=false;
    QObject observer{nullptr};
    QStringList selections;
#ifdef PT_NET_SELECTION
    // 只准本次构建同槽的固定副本。文件名回读、Qt 选择信号和异步结果分别取证。
    NetlistBrowser* chooser=nullptr;
    QString expectedHash;
    bool selectNet(HWND h,HWND owner,qint64 start) {
        const auto field=GetFocus(),open=GetDlgItem(h,IDOK),cancel=GetDlgItem(h,IDCANCEL);
        const QFileInfo file(output);
        auto owned=[&](HWND child,int id,const QString& kind) {
            DWORD pid=0;
            RECT r{};
            return child && IsChild(h,child) && GetWindowThreadProcessId(child,&pid)==GetCurrentThreadId()
                && pid==GetCurrentProcessId() && IsWindowVisible(child) && IsWindowEnabled(child)
                && GetDlgCtrlID(child)==id && nativeText(child,true)==kind && GetWindowRect(child,&r)
                && r.right>r.left && r.bottom>r.top && WindowFromPoint({(r.left+r.right)/2,(r.top+r.bottom)/2})==child;
        };
        auto ready=[&](const QString& name) {
            QFile input(output);
            return file.canonicalFilePath()==output && !file.isSymLink() && file.isFile() && file.size()<=64
                && input.open(QIODevice::ReadOnly) && QCryptographicHash::hash(input.readAll(),QCryptographicHash::Sha256).toHex()==expectedHash.toLatin1()
                && !input.error() && h==dialog && foreground(h,owner) && !IsIconic(h) && GetDpiForWindow(h)==96
                && nativeText(h,true)=="#32770" && nativeText(h)=="只读载入 Protel 网表"
                && owned(field,1148,"Edit") && owned(open,IDOK,"Button") && owned(cancel,IDCANCEL,"Button")
                && nativeText(open)=="打开(&O)" && nativeText(cancel)=="取消" && GetFocus()==field
                && GetWindowTextLengthW(field)==name.size() && nativeText(field)==name && selections.isEmpty()
                && !w.editSession().dirty() && w.editSession().revision()==2 && tick()-start<5000000;
        };
        const auto dialogs=w.findChildren<QFileDialog*>();
        CHECK(chooser && dialogs.size()==1 && dialogs.first()->parentWidget()==chooser
            && dialogs.first()->fileMode()==QFileDialog::ExistingFile && dialogs.first()->acceptMode()==QFileDialog::AcceptOpen);
        QObject::connect(dialogs.first(),&QFileDialog::fileSelected,&observer,[this](const QString& path) {
            selections.append(QDir::fromNativeSeparators(path));
            note({{"phase","selected"},{"path",selections.last()},{"revision",qint64(w.editSession().revision())}});
        });
        const auto name=QDir::toNativeSeparators(output);
        CHECK(ready({}));
        note({{"phase","empty"},{"dialog",qint64(quintptr(h))},{"owner",qint64(quintptr(owner))},
              {"edit",qint64(quintptr(field))},{"open",qint64(quintptr(open))},{"value",nativeText(field)},{"begin",start}});
        CHECK(ready({}));
        SendMessageW(field,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(name.utf16()));
        CHECK(ready(name));
        note({{"phase","entered"},{"path",QDir::fromNativeSeparators(nativeText(field))},{"hash",expectedHash},
              {"dialog",qint64(quintptr(h))},{"edit",qint64(quintptr(field))},{"open",qint64(quintptr(open))}});
        CHECK(ready(name) && tick()-begin<50000000);
        sent=true;
        SendMessageW(open,BM_CLICK,0,0);
        return true;
    }
#endif
#ifdef PT_COLD_UIA
    NetlistBrowser* net=nullptr;
    HWND edit=nullptr;
    QByteArray challenge;
    QJsonObject initial, refreshed;
    bool watching=false;
    qsizetype refreshedCount=0;
    QJsonArray changes;
    QString lastValue;

    // 只观察同一 GUI 线程中已经验证归属的文件名 Edit；按实际通知及回读值计数。
    static LRESULT CALLBACK editEvent(HWND h,UINT message,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data) {
        auto* p=current;
        if (!p || !p->watching || p->edit!=h || reinterpret_cast<DWORD_PTR>(p)!=data)
            return DefSubclassProc(h,message,wp,lp);
        if (message==WM_NCDESTROY) {
            RemoveWindowSubclass(h,editEvent,id);
            p->watching=false;
            p->failed=true;
        }
        if (message==WM_SETFOCUS || message==WM_KILLFOCUS)
            p->change(message==WM_SETFOCUS?"focus-in":"focus-out",qint64(wp));
        const auto result=DefSubclassProc(h,message,wp,lp);
        if (p->watching && (message==EM_REPLACESEL || message==WM_SETTEXT || message==WM_CLEAR
                || message==WM_CUT || message==WM_PASTE || message==WM_UNDO || message==WM_CHAR)) {
            const auto value=nativeText(h);
            if (value!=p->lastValue) {
                if (!value.isEmpty() && value!=p->netPath()) p->failed=true;
                else {
                    p->lastValue=value;
                    p->change("value",value);
                }
            }
        }
        return result;
    }
    void change(const QString& kind,QJsonValue value) {
        if (changes.size()>=8) {failed=true;return;}
        changes.append(QJsonObject{{"kind",kind},{"value",value},{"edit",qint64(quintptr(edit))},
                                    {"thread",qint64(GetCurrentThreadId())},{"tick",tick()}});
    }
    bool beginWatch() {
        CHECK(!watching && current==this && GetFocus()==edit && !GetWindowTextLengthW(edit));
        CHECK(SetWindowSubclass(edit,editEvent,1,reinterpret_cast<DWORD_PTR>(this)));
        watching=true;
        return true;
    }
    bool watchIntact() const {
        DWORD_PTR data=0;
        return watching && !failed && GetWindowSubclass(edit,editEvent,1,&data)
            && data==reinterpret_cast<DWORD_PTR>(this) && nativeText(edit)==lastValue;
    }

    // 仅在自有原生框上采样。读端和父端都不指定控件、路径或点击动作。
    bool netState(HWND h,HWND owner,QJsonObject& state) {
        CHECK(h==dialog && foreground(h,owner) && nativeText(h,true)=="#32770"
              && nativeText(h)=="只读载入 Protel 网表" && GetDpiForWindow(h)==96
              && selections.isEmpty() && !net->netlist() && w.editSession().revision()==2 && !w.editSession().dirty());
        const auto open=GetDlgItem(h,IDOK),cancel=GetDlgItem(h,IDCANCEL),focus=GetFocus();
        auto child=[&](HWND handle,int id,const QString& cls) {
            DWORD pid=0;
            return handle && IsChild(h,handle) && GetWindowThreadProcessId(handle,&pid)==GetCurrentThreadId()
                && pid==GetCurrentProcessId() && IsWindowEnabled(handle) && IsWindowVisible(handle)
                && GetDlgCtrlID(handle)==id && nativeText(handle,true)==cls;
        };
        CHECK(child(edit,1148,"Edit") && child(open,IDOK,"Button") && child(cancel,IDCANCEL,"Button")
              && nativeText(cancel)=="取消" && (focus==edit || focus==cancel));
        RECT field{},window{};
        CHECK(GetWindowRect(edit,&field) && GetWindowRect(h,&window) && !IsIconic(h));
        const POINT center{field.left+(field.right-field.left)/2,field.top+(field.bottom-field.top)/2};
        CHECK(MonitorFromPoint(center,MONITOR_DEFAULTTONULL) && WindowFromPoint(center)==edit);
        const auto value=nativeText(edit);
        CHECK(GetWindowTextLengthW(edit)==value.size() && (value.isEmpty() || value==netPath()));
        auto rect=[](RECT r) { return QJsonArray{int(r.left),int(r.top),int(r.right),int(r.bottom)}; };
        state={{"main",QString::number(quintptr(owner))},{"front",QString::number(quintptr(h))},
               {"thread",qint64(GetCurrentThreadId())},{"edit",qint64(quintptr(edit))},{"open",qint64(quintptr(open))},
               {"cancelId",qint64(quintptr(cancel))},{"focus",qint64(quintptr(focus))},{"value",value},
               {"rect",rect(field)},{"window",rect(window)},{"revision",2}};
        return foreground(h,owner) && GetFocus()==focus;
    }
    QString netPath() const { return QDir::toNativeSeparators(QDir::current().absoluteFilePath("A.NET")); }
    bool refreshNet(HWND h,HWND owner,qint64 start,const QString& mode) {
        QJsonObject now;
        CHECK(netState(h,owner,now) && now==(challenge.isEmpty()?initial:refreshed));
        // GUI 自有计时器独立于父端/读端。只在同一未变的空文件框上兜底取消，预留原五秒内的收尾时间。
        const bool awaitingRefresh=challenge.isEmpty();
        const auto marker=awaitingRefresh?"refresh.done":"settle.done";
        if (!QFileInfo::exists(marker)) {
            if (!watching || start-begin<35000000) return true;
            CHECK(watchIntact() && changes.isEmpty() && now==initial && !QFileInfo::exists("observed"));
            return cancelNet(h,owner,start,now,awaitingRefresh?"refresh":"settle");
        }
        if (awaitingRefresh) {
            QFile file("refresh");
            CHECK(file.open(QIODevice::ReadOnly));
            challenge=file.read(65);
            file.close();
            CHECK(challenge.size()==64 && challenge.startsWith(QCoreApplication::arguments().at(2).toLatin1())
                  && tick()-start<5000000 && foreground(h,owner) && GetFocus()==edit);
            const auto cancel=GetDlgItem(h,IDCANCEL);
            const bool refocus=mode=="native-net-refocus",revert=mode=="native-net-revert";
            if (watching) CHECK(watchIntact() && changes.isEmpty());
            if (mode=="native-net-focus" || refocus) {
                // 控制变量：只让本进程当前模态的焦点移至取消，不激活任何窗口。
                SendMessageW(h,WM_NEXTDLGCTL,reinterpret_cast<WPARAM>(cancel),TRUE);
                CHECK(GetFocus()==cancel);
                if (refocus) {
                    CHECK(netState(h,owner,now) && watchIntact() && changes.size()==1 && tick()-start<5000000);
                    note({{"intermediate",now},{"generation",changes.size()}});
                    SendMessageW(h,WM_NEXTDLGCTL,reinterpret_cast<WPARAM>(edit),TRUE);
                    CHECK(GetFocus()==edit);
                }
            } else if (mode=="native-net-path" || revert) {
                const auto name=netPath();
                QFile input(name);
                CHECK(QFileInfo(input).canonicalFilePath()==QDir::fromNativeSeparators(name)
                      && !QFileInfo(input).isSymLink() && input.open(QIODevice::ReadOnly) && input.size()==38
                      && QCryptographicHash::hash(input.readAll(),QCryptographicHash::Sha256).toHex()
                          =="9eb138d421f9f3af744fdefec48a4624a3154f3bf28d34bd6a08ac21db088a87");
                CHECK(foreground(h,owner) && GetFocus()==edit && !GetWindowTextLengthW(edit) && tick()-start<5000000);
                SendMessageW(edit,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(name.utf16()));
                CHECK(GetFocus()==edit && nativeText(edit)==name);
                if (revert) {
                    CHECK(netState(h,owner,now) && watchIntact() && changes.size()==1 && tick()-start<5000000);
                    note({{"intermediate",now},{"generation",changes.size()}});
                    SendMessageW(edit,EM_SETSEL,0,-1);
                    CHECK(foreground(h,owner) && GetFocus()==edit && nativeText(edit)==name && tick()-start<5000000);
                    SendMessageW(edit,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(L""));
                    CHECK(GetFocus()==edit && !GetWindowTextLengthW(edit));
                }
            }
            CHECK(netState(h,owner,refreshed) && tick()-start<5000000);
            QJsonObject row{{"phase","refresh"},{"challenge",QString::fromLatin1(challenge)},{"state",refreshed}};
            if (watching) {
                CHECK(watchIntact() && initial==refreshed && changes.size()==(refocus || revert?2:0));
                refreshedCount=changes.size();
                row["changes"]=changes;
            }
            note(row);
            CHECK(create("refreshed",challenge) && create("refreshed.done",{}));
            return true;
        }
        CHECK(unchanged("settle",challenge) && !QFileInfo::exists("observed"));
        return cancelNet(h,owner,start,now,{});
    }
    bool cancelNet(HWND h,HWND owner,qint64 start,const QJsonObject& now,const QString& missing) {
        QJsonObject currentState;
        CHECK(netState(h,owner,currentState) && currentState==now && !sent);
        if (!missing.isEmpty()) {
            CHECK(!QFileInfo::exists(missing+".done") && GetFocus()==edit && !GetWindowTextLengthW(edit));
        }
        const auto button=GetDlgItem(h,IDCANCEL);
        CHECK(button && qint64(quintptr(button))==now["cancelId"].toInteger() && foreground(h,owner) && tick()-start<5000000);
        if (watching) {
            CHECK(watchIntact() && changes.size()==refreshedCount && RemoveWindowSubclass(edit,editEvent,1));
            watching=false;
            note({{"watchClosed",true},{"changes",changes}});
        }
        sent=true;
        if (missing.isEmpty()) note({{"phase","settled"},{"state",now},{"accept",false}});
        else note({{"phase","autocancel"},{"state",now},{"accept",false},{"missing",missing},{"begin",begin}});
        CHECK(foreground(h,owner) && button==GetDlgItem(h,IDCANCEL) && IsWindowEnabled(button)
              && tick()-start<5000000 && tick()-begin<50000000);
        SendMessageW(button,BM_CLICK,0,0);
        return true;
    }
    bool observeNet(HWND h,HWND owner,qint64 start) {
        const auto mode=QCoreApplication::arguments().at(1);
        const bool binding=mode!="native-uia-net";
        if (binding && edit) return refreshNet(h,owner,start,mode);
        const auto focus=GetFocus(),button=GetDlgItem(h,IDCANCEL);
        CHECK(net && !library && !replace && h==dialog && foreground(h,owner) && nativeText(h,true)=="#32770"
              && nativeText(h)=="只读载入 Protel 网表" && focus && IsChild(h,focus) && nativeText(focus,true)=="Edit"
              && nativeText(focus).isEmpty() && IsWindowEnabled(focus) && IsWindowVisible(focus)
              && button && IsWindowEnabled(button) && IsWindowVisible(button) && nativeText(button)=="取消");
        const auto nonce=QCoreApplication::arguments().at(2).toLatin1();
        if (!edit) {
            const auto dialogs=w.findChildren<QFileDialog*>();
            CHECK(dialogs.size()==1 && dialogs.first()->parentWidget()==net && dialogs.first()->fileMode()==QFileDialog::ExistingFile
                  && dialogs.first()->acceptMode()==QFileDialog::AcceptOpen);
            QObject::connect(dialogs.first(),&QFileDialog::fileSelected,&observer,[this](const QString& path) {
                selections.append(path);
            });
            edit=focus;
            if (binding) {
                CHECK(netState(h,owner,initial));
                if (mode=="native-net-watch" || mode=="native-net-refocus" || mode=="native-net-revert"
                    || mode=="native-net-abort" || mode.startsWith("native-loss-")) {
                    CHECK(beginWatch() && watchIntact());
                    note({{"watchStarted",true},{"edit",qint64(quintptr(edit))},{"generation",0}});
                }
                note({{"phase","initial"},{"state",initial}});
            }
            note({{"phase","ready"},{"main",QString::number(quintptr(owner))},{"front",QString::number(quintptr(h))},
                  {"thread",qint64(GetCurrentThreadId())},{"title",w.windowTitle()},{"edit",qint64(quintptr(edit))},
                  {"dialogTitle",nativeText(h)},{"cancel",nativeText(button)}});
            CHECK(create("ready.tmp",nonce) && QFile::rename("ready.tmp","ready"));
            return true;
        }
        CHECK(focus==edit);
        if (!QFileInfo::exists("observed")) return true;
        CHECK(unchanged("observed",nonce) && selections.isEmpty() && foreground(h,owner) && GetFocus()==edit
              && button==GetDlgItem(h,IDCANCEL) && tick()-start<5000000);
        sent=true;
        note({{"phase","observed"},{"main",QString::number(quintptr(owner))},{"front",QString::number(quintptr(h))}});
        SendMessageW(button,BM_CLICK,0,0);
        return true;
    }
#endif
    static void CALLBACK step(HWND,UINT,UINT_PTR id,DWORD) {
        auto* p=current;
        if (!p || p->timer!=id || p->busy || p->failed || p->warned) return;
        p->busy=true;
        if (!p->dispatch()) {p->failed=true;KillTimer(nullptr,id);}
        p->busy=false;
    }
    bool dispatch() {
        const auto start=tick();
        const auto owner=HWND(library?library->winId():w.winId()), h=GetForegroundWindow();
#ifdef PT_COLD_UIA
        CHECK(net && start-begin<50000000);
#else
        CHECK(start-begin<50000000);
#endif
        if (sent) {
            if (!replace) return true;
            auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box || !ours(box)) return true;
            CHECK(!IsWindow(dialog) && box->parentWidget()==&w && box->windowTitle()=="尚未另存为"
                  && box->text().contains("重新另存为") && box->standardButtons()==QMessageBox::Ok);
            auto* ok=box->button(QMessageBox::Ok);
            CHECK(ok && capture(box,"warning",{{"reason",box->text()}}) && ours(box) && tick()-start<5000000);
            warned=true;
            return click(box,ok,ok->rect().center());
        }
        if (!dialog) {
            if (!foreground(h,owner)) return true;
#if defined(PT_COLD_UIA) || defined(PT_NET_SELECTION)
            CHECK(nativeText(h,true)=="#32770" && nativeText(h)=="只读载入 Protel 网表");
#else
            CHECK(nativeText(h,true)=="#32770" && nativeText(h)==(library?"打开旧封装库（只读）":"另存为新 PCB（不覆盖已有文件）"));
#endif
            dialog=h;seen=start;
            return true;
        }
        CHECK(h==dialog && foreground(h,owner));
        if (start-seen<1200000) return true;
#ifdef PT_COLD_UIA
        if (net) return observeNet(h,owner,start);
#elif defined(PT_NET_SELECTION)
        return selectNet(h,owner,start);
#endif
        const auto focus=GetFocus();
        const bool accept=replace || openingLibrary();
        const auto button=GetDlgItem(h,accept?IDOK:IDCANCEL);
        CHECK(focus && IsChild(h,focus) && button && IsWindowVisible(button) && IsWindowEnabled(button));
        if (library) CHECK(!replace && nativeText(focus).isEmpty());
        note({{"phase","native"},{"class",nativeText(h,true)},{"title",nativeText(h)},
              {"dialog",qint64(quintptr(h))},{"owner",qint64(quintptr(owner))},{"thread",qint64(GetCurrentThreadId())},
              {"focus",nativeText(focus,true)},{"name",nativeText(focus)},{"button",nativeText(button)},
              {"revision",qint64(w.editSession().revision())}});
        // 本机 Shell 隐藏建议文件名的扩展名。实际接受路径另用 Qt 的原信号核验。
        CHECK(nativeText(button,true)=="Button" && nativeText(focus,true)=="Edit" && nativeText(focus)==(library?"":"B-edited"));
        const auto dialogs=w.findChildren<QFileDialog*>();
        CHECK(dialogs.size()==1 && dialogs.first()->acceptMode()==(library?QFileDialog::AcceptOpen:QFileDialog::AcceptSave));
        if (library) CHECK(dialogs.first()->parentWidget()==library && dialogs.first()->fileMode()==QFileDialog::ExistingFile);
        QObject::connect(dialogs.first(),&QFileDialog::fileSelected,&observer,[this](const QString& file) {
            selections.append(QDir::fromNativeSeparators(file));
            note({{"phase","selected"},{"path",selections.last()}});
        });
        if (openingLibrary()) {
            // 只向本进程文件框内已聚焦的空文件名框插入本槽的绝对路径。控件回读不能代替选择信号。
            const auto name=QDir::toNativeSeparators(output);
            const QFileInfo file(output);
            CHECK(file.isFile() && !file.isSymLink() && output==QDir::current().absoluteFilePath("OWN.LIB")
                && file.canonicalFilePath()==output && !library->library() && w.editSession().revision()==5);
            auto owned=[&](HWND child) {
                DWORD pid=0;
                return IsChild(h,child) && GetWindowThreadProcessId(child,&pid)==GetCurrentThreadId()
                    && pid==GetCurrentProcessId() && IsWindowVisible(child) && IsWindowEnabled(child);
            };
            CHECK(owned(focus) && owned(button) && nativeText(button).startsWith("打开") && foreground(h,owner)
                && GetFocus()==focus && !GetWindowTextLengthW(focus) && tick()-start<5000000);
            SendMessageW(focus,EM_REPLACESEL,FALSE,reinterpret_cast<LPARAM>(name.utf16()));
            CHECK(foreground(h,owner) && GetFocus()==focus && owned(focus) && owned(button) && nativeText(focus)==name);
            note({{"phase","entered"},{"path",QDir::fromNativeSeparators(nativeText(focus))},
                  {"dialog",qint64(quintptr(h))},{"focus",nativeText(focus,true)}});
        }
        if (replace) {
            // 不改 Shell 编辑框文本。接受在本槽首次出现的原生建议路径，必须取得完整路径信号。
            CHECK(!QFileInfo::exists(output) && foreground(h,owner) && GetFocus()==focus && w.inspectFile(b));
            CHECK(foreground(h,owner) && w.editSession().original()->filePath==b
                && w.editSession().revision()==3 && nativeText(focus)=="B-edited");
            note({{"phase","replaced"},{"revision",3},{"output",output},{"dialog",qint64(quintptr(h))}});
        }
        CHECK(foreground(h,owner) && button==GetDlgItem(h,accept?IDOK:IDCANCEL) && IsWindowEnabled(button)
              && (library?GetFocus()==focus:!QFileInfo::exists(output)) && tick()-start<5000000);
        sent=true;
        note({{"phase","dispatch"},{"accept",accept},{"duration",tick()-start}});
        SendMessageW(button,BM_CLICK,0,0);
        return true;
    }
    bool invoke(QAction* action) {
        CHECK(!current && (library?(!action && !replace && ours(library)):(action && action->isEnabled() && ours(&w))));
        current=this;begin=tick();
        timer=SetTimer(nullptr,0,20,step);
        if (timer && library) {
            note({{"phase","shortcut"},{"key",int(Qt::Key_O)},{"modifiers",int(Qt::ControlModifier)},
                  {"focus",QApplication::focusWidget()?QApplication::focusWidget()->objectName():QString()}});
            QTest::keyClick(library->windowHandle(),Qt::Key_O,Qt::ControlModifier);
        } else if (timer) action->trigger();
#ifdef PT_COLD_UIA
        if (watching) {
            RemoveWindowSubclass(edit,editEvent,1);
            watching=false;
            failed=true;
        }
#endif
        current=nullptr;
        CHECK(timer && KillTimer(nullptr,timer) && !failed && sent && warned==replace && !IsWindow(dialog));
#ifdef PT_NET_SELECTION
        CHECK(chooser && selections==QStringList{output} && tick()-begin<50000000);
#else
        CHECK(selections==((replace || openingLibrary())?QStringList{output}:QStringList{}));
#endif
        return true;
    }
};

struct Scene {
    MainWindow w;
    BoardCanvas* canvas=w.findChild<BoardCanvas*>("boardCanvas");
    NetlistBrowser* browser=w.findChild<NetlistBrowser*>();
    QPlainTextEdit* info=w.findChild<QPlainTextEdit*>("fileInfoText");
    QPlainTextEdit* attr=w.findChild<QPlainTextEdit*>("selectionText");
    QLabel* why=w.findChild<QLabel*>("trackPlacementAvailability");
    const BoardEditSession& edit=w.editSession();
    QSignalSpy boards{&w,&MainWindow::boardLoadFinished}, commands{&w,&MainWindow::commandInvoked};
    QAction* action(const char* name) {return w.findChild<QAction*>(name);}
    bool expose(bool waitForActive=false) {
        w.show();
        CHECK(canvas && browser && info && attr && why && QTest::qWaitForWindowExposed(&w,1500));
        // 窗口暴露不等于激活。只等自然激活，仍在主窗声明的原期限内核前景和输入戳。
        if (waitForActive) {
            const bool active=QTest::qWaitForWindowActive(&w,500);
            CHECK(foregroundWitness(&w,"activation",active));
        }
        QTest::qWait(60);
        if (waitForActive) CHECK(foregroundWitness(&w,"settled"));
        CHECK(ours(&w));
        CHECK(QApplication::focusWidget()==canvas);
        return true;
    }
    bool frame(const QString& stage,QJsonObject record={}) {
        record["revision"]=qint64(edit.revision());record["dirty"]=edit.dirty();
        record["undo"]=edit.canUndo();record["redo"]=edit.canRedo();
        record["file"]=info->toPlainText();record["attr"]=attr->toPlainText();
        record["availability"]=why->text();record["hint"]=w.statusBar()->currentMessage();
        record["commands"]=qint64(commands.size());record["boards"]=qint64(boards.size());
        return capture(&w,stage,record);
    }
    bool selectFirst(QPointF point) {
        CHECK(click(&w,canvas,canvas->boardToScreen(point).toPoint()));
        auto id=canvas->selection();
        CHECK(id && id->kind==PrimitiveKind::Track && id->index==0 && QApplication::focusWidget()==canvas);
        return true;
    }
    bool reset() {
        CHECK(key(&w,Qt::Key_0,Qt::ControlModifier));
        QTest::qWait(35);
        CHECK(canvas->zoom()==1.0 && !commands.isEmpty() && commands.last().first().toString()=="view.reset");
        return true;
    }
    // 桌面仅滚动和选取本窗口文本。复制只在 Qt 离屏插件的独立进程内验证。
    bool inspectDigest(QWidget* window,QPlainTextEdit* text,const QString& hash) {
        CHECK(text && text->isReadOnly() && hash.size()==64 && text->toPlainText().count(hash)==1);
        CHECK(click(window,text->viewport(),text->viewport()->rect().center()) && QApplication::focusWidget()==text);
        auto* bar=text->verticalScrollBar();
        bar->triggerAction(QAbstractSlider::SliderToMaximum);
        const int bottom=bar->value();
        bar->triggerAction(QAbstractSlider::SliderToMinimum);
        CHECK(bottom==bar->maximum() && bar->value()==0);
        const auto cursor=text->document()->find(hash);
        CHECK(cursor.hasSelection() && cursor.selectedText()==hash);
        text->setTextCursor(cursor);
        text->ensureCursorVisible();
        QTest::qWait(40);
        const auto viewport=text->viewport()->rect();
        auto probe=cursor;
        int visible=0;
        for (int i=cursor.selectionStart();i<=cursor.selectionEnd();++i) {
            probe.setPosition(i);
            if (viewport.contains(text->cursorRect(probe))) ++visible;
        }
        QString copied;
        if (!live) {
            CHECK(QApplication::platformName()=="offscreen" && key(window,Qt::Key_C,Qt::ControlModifier));
            copied=QApplication::clipboard()->text();
        }
        note({{"field",text->objectName()},{"hash",text->textCursor().selectedText()},{"copied",copied},
              {"visible",visible},{"bottom",bottom},{"scroll",bar->value()},{"height",viewport.height()}});
        CHECK(ours(window) && visible==65 && text->textCursor().selectedText()==hash && (live || copied==hash));
        return true;
    }
    bool noticeWindows(bool narrow) {
        if (narrow) w.resize(1100,760);
        CHECK(w.inspectFile(QFileInfo("B.PCB").absoluteFilePath()) && browser && expose());
        CHECK(browser->loadFile(QFileInfo("A.NET").absoluteFilePath()));
        browser->show();browser->raise();QTest::qWait(80);
        const auto doc=edit.document();
        auto* details=browser->findChild<QPlainTextEdit*>("netlistDetails");
        auto* lib=w.findChild<LibraryBrowser*>();
        CHECK(lib && details && doc && browser->netlist() && browser->mapping().resolved==2);
        auto shot=[&](QWidget* window,BoardCanvas* area,QPointF position,const QString& phase) {
            const auto text=area->documentNotice();
            const auto fm=area->fontMetrics();
            const auto bounds=fm.boundingRect(QRect(0,0,area->width()-32,28),Qt::TextWordWrap,text);
            const auto point=area->mapTo(window,area->boardToScreen(position).toPoint());
            const auto at=area->mapTo(window,QPoint());
            const auto id=area->selection();
            CHECK(edit.document()==doc && edit.revision()==2 && !edit.dirty() && !edit.canUndo() && !edit.canRedo()
                  && commands.isEmpty() && boards.isEmpty() && window->childAt(point)==area);
            CHECK(capture(window,phase,{{"notice",text},{"window",QJsonArray{window->width(),window->height()}},
                {"area",QJsonArray{at.x(),at.y(),area->width(),area->height()}},
                {"ink",QJsonArray{bounds.width(),bounds.height()}},{"single",fm.horizontalAdvance(QString(text).replace('\n'," · "))},
                {"point",QJsonArray{point.x(),point.y()}},{"track",id && id->kind==PrimitiveKind::Track && id->index==0},
                {"revision",qint64(edit.revision())},{"hash",area->document()->sha256}}));
            return bounds.width()<=area->width()-32 && bounds.height()+6<=50;
        };
        const QPointF track(250,300);
        const auto boardPoint=canvas->mapTo(&w,canvas->boardToScreen(track).toPoint());
        CHECK(shot(&w,canvas,track,"board"));
        CHECK(inspectDigest(&w,info,doc->sha256) && inspectDigest(&w,details,browser->netlist()->sha256));
        CHECK(shot(&w,canvas,track,"board-digests") && witnessedClick(&w,canvas,canvas->mapFrom(&w,boardPoint)));
        QTest::qWait(45);
        CHECK(canvas->selection() && shot(&w,canvas,track,"board-hit"));
        if (narrow) lib->resize(700,680);
        w.openLibrary(QFileInfo("OWN.LIB").absoluteFilePath());
        CHECK(drain(w) && lib->library() && QTest::qWaitForWindowExposed(lib,1200));
        auto* preview=lib->findChild<BoardCanvas*>("libraryPreview");
        auto* source=lib->findChild<QPlainTextEdit*>("libraryDetails");
        CHECK(preview && preview->document() && preview->document()->tracks.size()==1);
        if (narrow) {
            auto* split=qobject_cast<QSplitter*>(preview->parentWidget()->parentWidget());
            CHECK(split && split->orientation()==Qt::Horizontal && split->count()==2);
            split->setSizes({split->width()-split->handleWidth()-360,360});
        }
        QTest::qWait(80);
        const auto libPoint=preview->mapTo(lib,preview->boardToScreen({0,0}).toPoint());
        CHECK(shot(lib,preview,{},"library") && witnessedClick(lib,preview,preview->mapFrom(lib,libPoint)));
        QTest::qWait(45);
        CHECK(preview->selection() && shot(lib,preview,{},"library-hit"));
        CHECK(inspectDigest(lib,source,lib->library()->sha256) && shot(lib,preview,{},"library-digest"));
        CHECK(lib->close());
        QTest::qWait(75);
        return shot(&w,canvas,track,"returned");
    }
    bool extreme() {
        CHECK(w.inspectFile(QFileInfo("B.PCB").absoluteFilePath()) && expose());
        auto* layers=w.findChild<QListWidget*>("layerList");
        CHECK(layers && layers->count()>=6);
        auto* item=layers->item(5);
        // 点击当前样式实际给出的复选框中心。不能用离屏平台固定的左侧偏移。
        QStyleOptionViewItem option;
        option.initFrom(layers);
        option.widget=layers;
        option.rect=layers->visualItemRect(item);
        option.features=QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay
                       | QStyleOptionViewItem::HasDecoration;
        option.checkState=item->checkState();
        const auto indicator=layers->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator,&option,layers);
        note({{"layer",item->text()},{"left",indicator.x()},{"width",indicator.width()},{"x",indicator.center().x()}});
        CHECK(item->data(Qt::UserRole).toInt()==6 && option.checkState==Qt::Checked && indicator.isValid());
        CHECK(option.rect.contains(indicator) && layers->itemAt(indicator.center())==item);
        CHECK(click(&w,layers->viewport(),indicator.center()));
        CHECK(item->checkState()==Qt::Unchecked && !canvas->layerVisible(6));
        CHECK(selectFirst({250,300}));
        if (!live) {
            // 离屏插件关闭模态框后没有活动窗，只在这一组用公开 API 构造远移起点。
            CHECK(w.moveSelectedTrack({900000,900000}));
        } else {
            CHECK(key(&w,Qt::Key_M));
            auto* menu=w.findChild<QMenu*>("menu.M");
            CHECK(menu && QApplication::activePopupWidget()==menu && ours(&w));
            bool accepted=false;
            QTimer::singleShot(45,&w,[&]{
                auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!d || !ours(d) || d->objectName()!="moveTrackDialog") return;
                auto* x=d->findChild<QLineEdit*>("moveDeltaX");
                auto* y=d->findChild<QLineEdit*>("moveDeltaY");
                if (!x || !y || QApplication::focusWidget()!=x) return;
                x->selectAll();QTest::keyClicks(x,"900000");
                if (!key(d,Qt::Key_Tab) || QApplication::focusWidget()!=y) return;
                y->selectAll();QTest::keyClicks(y,"900000");
                if (x->text()!="900000" || y->text()!="900000" || !capture(d,"offset")) return;
                accepted=key(d,Qt::Key_Return);
            });
            QTest::keyClick(menu->windowHandle(),Qt::Key_T);
            CHECK(accepted && commands.size()==1 && commands.first().first().toString()=="move.track");
        }
        QTest::qWait(60);
        const QPointF mid(900250,900300);
        CHECK(edit.revision()==3 && edit.dirty() && !canvas->rect().contains(canvas->boardToScreen(mid).toPoint()));
        CHECK(reset());
        auto readTrack=[&](bool distant,const QString& stage) {
            const auto& line=edit.document()->tracks.first();
            const auto center=distant?mid:QPointF(250,300);
            CHECK(line.start==center-QPointF(150,200) && line.end==center+QPointF(150,200) && line.width==10 && line.layer==1);
            CHECK(!canvas->layerVisible(6) && selectFirst(center) && attr->isVisible());
            const auto text=attr->toPlainText();
            for (const auto n:{line.start.x(),line.start.y(),line.end.x(),line.end.y()}) CHECK(text.contains(QString::number(int(n))+" mil"));
            CHECK(text.contains("线宽：10 mil") && text.contains("长度：500 mil"));
            auto pos=canvas->boardToScreen(center);
            return frame(stage,{{"x",pos.x()},{"y",pos.y()},{"zoom",canvas->zoom()},
                {"lengthPx",QLineF(canvas->boardToScreen(line.start),canvas->boardToScreen(line.end)).length()}});
        };
        // 不将亚像素对象的精确浮点位置当作实际可点击像素，单独审计附近整数点的命中率。
        auto fit=[&](const QString& phase) {
            BoardHitTester hit;hit.setDocument(edit.document());
            const auto center=canvas->boardToScreen(mid);
            const auto rounded=center.toPoint();
            const auto tol=QLineF(canvas->screenToBoard(rounded),canvas->screenToBoard(rounded+QPoint(6,0))).length();
            int candidates=0,matched=0;
            for (int x=-6;x<=6;++x) for (int y=-6;y<=6;++y) {
                const auto p=rounded+QPoint(x,y);
                if (QLineF(p,center).length()>5.99) continue;
                ++candidates;
                if (hit.hitTest(canvas->screenToBoard(p),tol,{1}).contains({PrimitiveKind::Track,0})) ++matched;
            }
            CHECK(matched==candidates && candidates>100);
            note({{"phase",phase},{"x",center.x()},{"y",center.y()},{"tested",candidates},{"matched",matched},
                  {"milTolerance",tol},{"lengthPx",3000.0/tol}});
            return true;
        };
        CHECK(fit("reset") && readTrack(true,"picked"));
        CHECK(key(&w,Qt::Key_Escape) && !canvas->selection());
        const auto pos=canvas->boardToScreen(mid).toPoint();
        CHECK(ours(&w));
        QWheelEvent wheel(pos,canvas->mapToGlobal(pos),{},QPoint(0,13*120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(canvas,&wheel);
        CHECK(canvas->zoom()==16 && readTrack(true,"zoom"));
        CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && edit.revision()==4 && !edit.dirty() && edit.canRedo());
        CHECK(reset() && readTrack(false,"undo"));
        CHECK(key(&w,Qt::Key_Y,Qt::ControlModifier) && edit.revision()==5 && edit.dirty() && !edit.canRedo());
        CHECK(reset() && fit("reset-again") && readTrack(true,"repicked"));
        CHECK(key(&w,Qt::Key_Escape) && !canvas->selection());
        const auto anchor=canvas->boardToScreen(mid).toPoint();
        CHECK(ours(&w));
        QWheelEvent again(anchor,canvas->mapToGlobal(anchor),{},QPoint(0,13*120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(canvas,&again);
        CHECK(readTrack(true,"redo"));
        CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && edit.revision()==6 && !edit.dirty());
        return true;
    }

    bool focusEdges() {
        CHECK(expose());
        auto* place=action("place.track");
        CHECK(place && !place->isEnabled());
        const auto mixed=QFileInfo("MIXED.PCB").absoluteFilePath();
        QFile file(mixed);
        CHECK(file.open(QIODevice::ReadOnly));
        const auto simple=file.readAll();
        const auto end=QByteArray("ENDPCB\r\n");
        CHECK(simple.endsWith(end));
        const QList<QPair<QString,QByteArray>> invalid{
            {"lf",QByteArray(simple).replace("\r\n","\n")},
            {"extra",QByteArray(simple).replace("12 1 1\r\n","12 1 42\r\n")},
            {"embedded",QByteArray(simple).replace(end,"NETDEF\r\nGND\r\n[\r\nopaque\r\n]\r\n(\r\nU1-1\r\n)\r\nENDPCB\r\n")}
        };
        for (const auto& pair:invalid) {
            const auto path=QFileInfo(pair.first+".PCB").absoluteFilePath();
            CHECK(create(path,pair.second) && w.inspectFile(path));
            const auto prior=edit.document();
            CHECK(QApplication::focusWidget()==canvas && !place->isEnabled() && key(&w,Qt::Key_F3));
            CHECK(commands.isEmpty() && edit.document()==prior && !canvas->trackPlacementMode());
            CHECK(why->text().contains("不可用") && unchanged(path,pair.second) && frame(pair.first));
        }
        CHECK(w.inspectFile(mixed) && place->isEnabled() && selectFirst({1000,1012}));
        CHECK(click(&w,attr->viewport(),attr->viewport()->rect().center()) && QApplication::focusWidget()==attr);
        CHECK(key(&w,Qt::Key_F3) && commands.isEmpty());
        CHECK(w.beginTrackPlacement(12,1));
        QTest::qWait(70);
        for (const auto name:{"trackPointX","trackPointY"}) {
            auto* field=w.findChild<QLineEdit*>(name);
            CHECK(field && click(&w,field,field->rect().center()) && QApplication::focusWidget()==field);
            QTest::keyClicks(field,"1010");
            CHECK(key(&w,Qt::Key_F3) && field->text()=="1010" && commands.isEmpty());
        }
        CHECK(canvas->trackPlacementMode() && frame("coordinates"));
        auto* cancel=w.findChild<QPushButton*>("trackPlacementCancel");
        CHECK(cancel && click(&w,cancel,cancel->rect().center()) && !canvas->trackPlacementMode());
        CHECK(w.beginTrackPlacement(12,1) && w.setTrackPlacementStart({1040,1040}) && w.previewTrackPlacementEnd({1175,1070}));
        CHECK(QApplication::focusWidget()==canvas && key(&w,Qt::Key_P));
        auto* menu=w.findChild<QMenu*>("menu.P");
        CHECK(menu && QApplication::activePopupWidget()==menu && ours(&w));
        QTest::keyClick(menu->windowHandle(),Qt::Key_Escape);
        QTest::qWait(40);
        CHECK(!canvas->trackPlacementMode() && !edit.dirty() && !edit.canUndo() && !QApplication::activePopupWidget());
        CHECK(frame("cancelled"));
        // 同时保留可撤销、可重做两侧历史，验证库窗口不误派发主板命令。
        CHECK(selectFirst({1000,1012}) && key(&w,Qt::Key_Delete));
        CHECK(selectFirst({1100,1012}) && key(&w,Qt::Key_Delete) && key(&w,Qt::Key_Z,Qt::ControlModifier));
        const auto changed=edit.document();
        const auto revision=edit.revision();
        CHECK(edit.dirty() && edit.canUndo() && edit.canRedo() && changed->tracks.size()==2);
        auto* lib=w.findChild<LibraryBrowser*>();
        CHECK(lib && frame("both"));
        w.openLibrary(QFileInfo("OWN.LIB").absoluteFilePath());
        CHECK(drain(w) && lib->library() && QTest::qWaitForWindowExposed(lib,1200));
        QTest::qWait(60);
        auto* entries=lib->findChild<QListWidget*>("libraryEntries");
        auto* preview=lib->findChild<BoardCanvas*>("libraryPreview");
        auto* details=lib->findChild<QPlainTextEdit*>("libraryDetails");
        CHECK(entries && entries->count()==1 && preview && details && !place->isEnabled());
        CHECK(click(lib,entries->viewport(),entries->visualItemRect(entries->item(0)).center()));
        CHECK(QApplication::focusWidget()==entries && key(lib,Qt::Key_F3));
        CHECK(click(lib,details->viewport(),details->viewport()->rect().center()) && QApplication::focusWidget()==details);
        CHECK(key(lib,Qt::Key_F3) && click(lib,preview,preview->rect().center()) && QApplication::focusWidget()==preview);
        for (auto k:{Qt::Key_Z,Qt::Key_Y,Qt::Key_I,Qt::Key_M,Qt::Key_G,Qt::Key_L}) CHECK(key(lib,k,Qt::ControlModifier));
        for (auto k:{Qt::Key_F5,Qt::Key_F6,Qt::Key_F9,Qt::Key_F10,Qt::Key_Delete}) CHECK(key(lib,k));
        CHECK(key(lib,Qt::Key_N,Qt::ControlModifier|Qt::ShiftModifier) && key(lib,Qt::Key_C,Qt::ControlModifier|Qt::AltModifier));
        CHECK(ours(lib) && lib->library() && commands.size()==3 && edit.document()==changed && edit.revision()==revision);
        CHECK(capture(lib,"isolated") && lib->close());
        if (!live) { action("edit.undo")->trigger(); return !edit.dirty(); }
        QTest::qWait(60);
        CHECK(ours(&w) && edit.canUndo() && edit.canRedo() && frame("retained"));
        CHECK(selectFirst({1100,1012}) && key(&w,Qt::Key_Z,Qt::ControlModifier));
        CHECK(!edit.dirty() && edit.document()->tracks.size()==3 && edit.canRedo() && frame("restored"));
        return true;
    }

    bool placement() {
        CHECK(expose());
        auto* place=action("place.track");
        auto* lib=w.findChild<LibraryBrowser*>();
        CHECK(place && lib && !place->isEnabled() && key(&w,Qt::Key_F3) && commands.isEmpty());
        CHECK(w.inspectFile(QFileInfo("MIXED.PCB").absoluteFilePath()) && place->isEnabled());
        const auto original=edit.document();
        CHECK(click(&w,info->viewport(),info->viewport()->rect().center()) && QApplication::focusWidget()==info);
        CHECK(key(&w,Qt::Key_F3) && commands.isEmpty());
        // 此纯 FT 板无元件，检索命令不可用。实际点击页签再进入相应文本框。
        CHECK(!action("jump.component")->isEnabled());
        auto page=[&](const QString& title) {
            for (auto* tab:w.findChildren<QTabBar*>()) if (tab->isVisible())
                for (int i=0;i<tab->count();++i) if (tab->tabText(i)==title) {
                    CHECK(click(&w,tab,tab->tabRect(i).center()));
                    QTest::qWait(60);
                    return tab->currentIndex()==i;
                }
            return false;
        };
        auto* components=w.findChild<QDockWidget*>("componentDock");
        CHECK(components && page(components->windowTitle()));
        auto* search=w.findChild<QLineEdit*>("componentSearch");
        CHECK(search && click(&w,search,search->rect().center()) && QApplication::focusWidget()==search);
        CHECK(search->window()==&w && key(&w,Qt::Key_F3) && commands.isEmpty());
        QTest::keyClicks(search,"pt");
        CHECK(search->text()=="pt" && !QApplication::activePopupWidget() && frame("component"));
        CHECK(page(browser->windowTitle()));
        auto* query=w.findChild<QLineEdit*>("netlistSearch");
        CHECK(query && click(&w,query,query->rect().center()) && QApplication::focusWidget()==query);
        CHECK(key(&w,Qt::Key_F3) && commands.isEmpty() && frame("net-search"));
        CHECK(selectFirst({1000,1012}));
        // 参数框已打开时启动换板。旧参数虽然可完成录入，却不得开始放置。
        QueueGate gate;
        CHECK(gate.block());
        bool sent=false;
        QTimer::singleShot(50,&w,[&]{
            auto* d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!d || !ours(d) || d->objectName()!="trackPlacementDialog") return;
            auto* layer=d->findChild<QLineEdit*>("trackLayer");
            if (!layer || QApplication::focusWidget()!=layer || !key(d,Qt::Key_F3)) return;
            w.requestOpenFile(QFileInfo("MIXED.PCB").absoluteFilePath());
            if (place->isEnabled() || !why->text().contains("正在读取") || !key(d,Qt::Key_1)) return;
            if (!capture(d,"parameters")) return;
            sent=key(d,Qt::Key_Return);
        });
        CHECK(key(&w,Qt::Key_F3) && sent && commands.size()==1);
        QTest::qWait(45);
        CHECK(edit.document()==original && edit.revision()==2 && !canvas->trackPlacementMode() && !place->isEnabled());
        CHECK(w.statusBar()->currentMessage().startsWith("正在后台读取板图"));
        if (!live) {
            CHECK(gate.finish() && drain(w) && edit.revision()==3 && !canvas->trackPlacementMode());
            return true;
        }
        CHECK(QApplication::focusWidget()==canvas);
        CHECK(key(&w,Qt::Key_F3) && commands.size()==1 && frame("busy"));
        CHECK(gate.finish() && drain(w) && boards.size()==1 && edit.revision()==3 && !edit.dirty());
        CHECK(place->isEnabled() && !canvas->trackPlacementMode() && frame("loaded"));
        CHECK(selectFirst({1000,1012}) && key(&w,Qt::Key_Delete) && edit.dirty());
        CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && edit.canRedo() && !edit.dirty());
        const auto restored=edit.document();
        const auto count=commands.size();
        // 经产品自身的库入口，测试只观察自然到达的焦点，不调用激活接口。
        w.openLibrary(QFileInfo("OWN.LIB").absoluteFilePath());
        CHECK(drain(w) && lib->library() && QTest::qWaitForWindowExposed(lib,1200));
        QTest::qWait(65);
        auto* preview=lib->findChild<BoardCanvas*>("libraryPreview");
        CHECK(ours(lib) && preview && preview->document() && !place->isEnabled() && why->text().contains("库预览"));
        CHECK(click(lib,preview,preview->rect().center()) && QApplication::focusWidget()==preview);
        CHECK(key(lib,Qt::Key_F3) && key(lib,Qt::Key_M) && key(lib,Qt::Key_T));
        CHECK(key(lib,Qt::Key_W,Qt::ControlModifier) && key(lib,Qt::Key_S,Qt::ShiftModifier|Qt::ControlModifier));
        CHECK(key(lib,Qt::Key_F,Qt::ControlModifier) && QApplication::focusWidget()==lib->findChild<QLineEdit*>("librarySearch"));
        CHECK(key(lib,Qt::Key_F3) && key(lib,Qt::Key_0,Qt::ControlModifier));
        CHECK(commands.size()==count && edit.document()==restored && edit.canRedo() && edit.revision()==5 && !edit.dirty());
        CHECK(!canvas->trackPlacementMode() && !QApplication::activeModalWidget() && capture(lib,"library"));
        CHECK(lib->close());
        QTest::qWait(75);
        CHECK(ours(&w) && place->isEnabled() && frame("return"));
        CHECK(selectFirst({1000,1012}) && key(&w,Qt::Key_Y,Qt::ControlModifier) && edit.dirty());
        CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && edit.revision()==7 && !edit.dirty());
        return frame("history");
    }

    // 仅当前 GUI 线程、自有窗口，查询是否愿意结束；绝不向系统申请注销或广播。
#ifdef PT_OFFLINE_SESSION
    // 固定 Qt 版本的离屏 QPA 替身。只替换本测试进程的会话后端，不向系统发送结束消息。
    bool noninteractive(bool dirty) {
        CHECK(!live && QApplication::platformName()=="offscreen" && qVersion()==QStringLiteral("6.12.0"));
        CHECK(w.inspectFile(QFileInfo("B.PCB").absoluteFilePath()) && expose());
        if (dirty) CHECK(selectFirst({250,300}) && key(&w,Qt::Key_Delete) && edit.dirty());
        const auto snapshot=edit.document();
        QueueGate gate;
        CHECK(gate.block());
        const auto path=QFileInfo("MIXED.PCB").absoluteFilePath();
        w.requestOpenFile(path);
        auto* open=action("file.open");
        CHECK(open && !open->isEnabled() && !action("file.save_as")->isEnabled() && frame("queued"));
        auto* manager=QGuiApplicationPrivate::instance()->session_manager;
        CHECK(manager && !qApp->isSavingSession());
        auto* state=static_cast<QSessionManagerPrivate*>(QObjectPrivate::get(manager));
        CHECK(state && state->platformSessionManager);
        struct Session final:QPlatformSessionManager {
            using QPlatformSessionManager::QPlatformSessionManager;
            int queries=0,cancels=0;
            bool allowsInteraction() override {
                ++queries;
                note({{"phase","denied"},{"saving",qApp->isSavingSession()}});
                return false;
            }
            void cancel() override {
                ++cancels;
                note({{"phase","cancel"},{"saving",qApp->isSavingSession()}});
            }
        } backend(manager->sessionId(),manager->sessionKey());
        struct Watch final:QObject {
            int dialogs=0,requests=0;
            bool eventFilter(QObject* o,QEvent* e) override {
                if (e->type()==QEvent::Show && qobject_cast<QDialog*>(o)) ++dialogs;
                return false;
            }
        } watch;
        qApp->installEventFilter(&watch);
        QObject::connect(qApp,&QGuiApplication::commitDataRequest,&watch,[&](QSessionManager& m) {
            if (&m==manager && qApp->isSavingSession()) ++watch.requests;
        });
        QObject::connect(open,&QAction::enabledChanged,&watch,[&](bool enabled) {
            if (enabled) note({{"phase","unlocked"},{"saving",qApp->isSavingSession()}});
        });
        auto* previous=state->platformSessionManager;
        {
            QScopedValueRollback<QPlatformSessionManager*> restore(state->platformSessionManager,&backend);
            backend.appCommitData();
        }
        CHECK(state->platformSessionManager==previous && !qApp->isSavingSession() && watch.requests==1);
        CHECK(backend.queries==int(dirty) && backend.cancels==int(dirty) && !watch.dialogs);
        CHECK(boards.isEmpty() && edit.document()==snapshot && open->isEnabled()==dirty);
        CHECK(frame("returned",{{"queries",backend.queries},{"cancels",backend.cancels},{"requests",watch.requests}}));
        CHECK(gate.finish() && drain(w) && !watch.dialogs && open->isEnabled());
        if (dirty) {
            CHECK(boards.isEmpty() && edit.document()==snapshot && edit.dirty() && edit.revision()==3
                && edit.canUndo() && !edit.canRedo() && frame("preserved"));
            CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && !edit.dirty() && edit.canRedo() && frame("undone"));
        } else {
            CHECK(boards.size()==1 && boards.first().first().toBool() && edit.original()->filePath==path
                && !edit.dirty() && edit.revision()==3 && edit.document()!=snapshot && frame("installed"));
        }
        return watch.dialogs==0;
    }
#endif

#ifdef PT_WORKER_WINDOW
    // 真实 worker 内部停住时抓本窗口客户区；只用于开发版对照，不接入正式外部放行。
    bool workerWindow(const QString& mode) {
        const bool copper=mode.startsWith("copper-"), remove=mode.endsWith("-delete");
        const auto path=[](const char* name){return QDir::current().absoluteFilePath(name);};
        const auto a=path("A.NET"),b=path("B.NET");
        CHECK(w.inspectFile(path("ONE.PCB")) && browser && browser->loadFile(a) && expose());
        auto* details=browser->findChild<QPlainTextEdit*>("netlistDetails");
        auto* issues=browser->findChild<QListWidget*>("copperCoverageIssues");
        auto* coverage=browser->findChild<QWidget*>("copperCoverageBox");
        auto* query=browser->findChild<QLineEdit*>("netlistSearch");
        auto* status=browser->findChild<QLabel*>("netlistStatus");
        auto* nets=browser->findChild<QListWidget*>("netlistNets");
        auto* nodes=browser->findChild<QListView*>("netlistNodes");
        auto* open=browser->findChild<QPushButton*>("netlistOpen");
        CHECK(details && issues && coverage && query && status && nets && nodes && open);
        browser->show();browser->raise();QTest::qWait(65);
        const auto old=edit.document();
        const auto* original=browser->netlist();
        CHECK(original && original->filePath==a && old->tracks.size()==1 && !edit.dirty() && edit.revision()==2);
        QSignalSpy netSignal(browser,&NetlistBrowser::netlistLoaded);
        QSignalSpy copperSignal(browser,&NetlistBrowser::copperAnalysisFinished);
        auto view=[&](const char* stage) {
            const auto* source=browser->netlist();
            CHECK(source && !QApplication::activeModalWidget() && !QApplication::activePopupWidget());
            CHECK(browser->mapping().resolved==2 && nodes->model()->rowCount()==2 && nets->currentRow()==0);
            CHECK(!query->visibleRegion().isEmpty() && !details->visibleRegion().isEmpty()
                && !nets->visibleRegion().isEmpty() && !status->visibleRegion().isEmpty());
            return frame(stage,{{"path",source->filePath},{"hash",source->sha256},{"resolved",browser->mapping().resolved},
                {"net",nets->currentItem()->text()},{"query",query->text()},{"details",details->toPlainText()},
                {"status",status->text()},{"open",open->isEnabled()},{"analyzing",browser->copperAnalysisRunning()},
                {"coverage",coverage->isVisible()},{"issues",issues->count()},{"netSignals",netSignal.size()},
                {"copperSignals",copperSignal.size()},{"tracks",edit.document()->tracks.size()}});
        };
        auto held=[&] {
            return !priority::expired && !priority::proceed.available() && netSignal.isEmpty() && copperSignal.isEmpty()
                && browser->netlist()==original && (copper?browser->copperAnalysisRunning():!open->isEnabled()) && ours(&w);
        };
        CHECK(ours(&w) && commands.isEmpty() && !priority::armed);
        priority::event("request",edit.revision());
        priority::armed=true;
        if (copper) browser->runCopperAnalysis();
        else browser->requestFile(b);
        CHECK(priority::ready.tryAcquire(1,1500) && !priority::armed && held() && edit.document()==old);
        CHECK(details->toPlainText().contains("正在后台执行")==copper);
        QTest::qWait(40);
        CHECK(held() && view("waiting") && held());
        if (remove) {
            CHECK(selectFirst({250,300}) && held() && key(&w,Qt::Key_Delete));
            CHECK(commands.size()==1 && commands.first().first().toString()=="delete.track");
            CHECK(edit.dirty() && edit.revision()==3 && edit.canUndo() && edit.document()!=old);
            CHECK(edit.document().get()==canvas->document() && edit.document()->tracks.isEmpty());
            CHECK(held() && !coverage->isVisible() && !issues->count() && browser->mapping().resolved==2);
            priority::event("document-published",edit.revision());
            CHECK(click(&w,query,query->rect().center()) && QApplication::focusWidget()==query && held());
            QTest::keyClicks(query,"SOURCE_A");
            QTest::qWait(40);
            CHECK(held() && query->text()=="SOURCE_A" && view("published"));
        }
        const auto published=edit.document();
        const auto text=details->toPlainText(),notice=status->text();
        CHECK(held());
        priority::event("diagnostic-release");
        priority::proceed.release();
        CHECK(drain(w) && !priority::expired && !priority::proceed.available());
        QTest::qWait(45);
        CHECK(edit.document()==published && edit.dirty()==remove && open->isEnabled() && !browser->copperAnalysisRunning());
        if (remove) {
            CHECK(netSignal.isEmpty() && copperSignal.isEmpty() && browser->netlist()==original);
            CHECK(query->text()=="SOURCE_A" && details->toPlainText()==text && status->text()==notice);
            CHECK(!coverage->isVisible() && !issues->count() && text.contains("SOURCE_A")
                && !text.contains("当前工作文档修订") && !text.contains("正在后台执行"));
        } else if (copper) {
            CHECK(browser->netlist()==original && copperSignal.size()==1 && netSignal.isEmpty());
            CHECK(issues->count()==1 && coverage->isVisible() && details->toPlainText().contains("当前工作文档修订：2"));
        } else {
            CHECK(netSignal.size()==1 && netSignal.first().first().toBool() && copperSignal.isEmpty());
            CHECK(browser->netlist()->filePath==b && details->toPlainText().contains("SOURCE_B"));
        }
        CHECK(view("settled"));
        if (remove) {
            CHECK(click(&w,canvas,canvas->rect().center()) && QApplication::focusWidget()==canvas);
            CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && edit.revision()==4 && edit.canRedo());
        }
        CHECK(!edit.dirty() && edit.document()->tracks.size()==1 && boards.isEmpty());
        priority::event("checked",edit.revision());
        return true;
    }
#endif

#ifdef PT_NET_SELECTION
    bool selectFile(const QString& mode) {
        const bool layout=mode.startsWith("native-layout-");
        const bool first=mode=="native-select-first",bad=layout || mode=="native-select-invalid",swap=mode=="native-select-switch";
        const auto path=[](const QString& name){return QDir::current().absoluteFilePath(name);};
        const auto a=path(QString(mode.endsWith("-long")?96:1,QLatin1Char('A'))+".NET");
        const auto target=first?a:path(bad?"INVALID.NET":"B.NET");
        CHECK(live && !QApplication::testAttribute(Qt::AA_DontUseNativeDialogs) && browser && w.inspectFile(path("ONE.PCB")));
        if (mode.startsWith("native-layout-narrow-")) w.resize(1100,760);
        if (!first && !layout) CHECK(browser->loadFile(a));
        CHECK(expose());
        browser->show();browser->raise();QTest::qWait(80);
        const auto dock=browser->geometry(),area=canvas->geometry();
        const auto midpoint=[&]{return canvas->mapTo(&w,canvas->boardToScreen({250,300}).toPoint());};
        const auto point=midpoint();
        if (layout) {
            CHECK(!browser->netlist() && browser->loadFile(a));
            QTest::qWait(80);
        } else if (first) CHECK(!browser->netlist());
        auto* query=browser->findChild<QLineEdit*>("netlistSearch");
        auto* status=browser->findChild<QLabel*>("netlistStatus");
        auto* open=browser->findChild<QPushButton*>("netlistOpen");
        auto* nodes=browser->findChild<QListView*>("netlistNodes");
        auto* details=browser->findChild<QPlainTextEdit*>("netlistDetails");
        CHECK(query && status && open && nodes && details && open->isEnabled() && !status->visibleRegion().isEmpty());
        if (!first) query->setText("SOURCE_A");
        const auto old=edit.document();
        const auto* prior=browser->netlist();
        const auto priorDetails=details->toPlainText();
        QSignalSpy loaded(browser,&NetlistBrowser::netlistLoaded);
        QObject observer;
        QObject::connect(browser,&NetlistBrowser::netlistLoaded,&observer,[&](bool success) {
            note({{"phase","result"},{"success",success},{"revision",qint64(edit.revision())},
                  {"path",browser->netlist()?browser->netlist()->filePath:QString()}});
        });
        auto view=[&](const QString& phase) {
            const auto* source=browser->netlist();
            const auto doc=edit.document();
            CHECK(doc && doc.get()==canvas->document() && !edit.dirty() && !edit.canUndo() && !edit.canRedo());
            QJsonArray pads;
            for (int i=0;i<nodes->model()->rowCount();++i) pads.append(nodes->model()->index(i,0).data(Qt::UserRole).toLongLong());
            QJsonObject record={{"board",doc->filePath},{"boardHash",doc->sha256},{"tracks",doc->tracks.size()},
                {"path",source?source->filePath:QString()},{"hash",source?source->sha256:QString()},
                {"resolved",browser->mapping().resolved},{"pads",pads},{"details",details->toPlainText()},
                {"status",status->text()},{"query",query->text()},{"open",open->isEnabled()},{"loaded",loaded.size()},
                {"watchers",browser->findChildren<QFutureWatcherBase*>().size()}};
            if (layout) {
                const auto rect=[](QRect r) {return QJsonArray{r.x(),r.y(),r.width(),r.height()};};
                const auto pos=midpoint();
                const auto selected=canvas->selection();
                record["window"]=QJsonArray{w.width(),w.height()};
                record["dock"]=rect(browser->geometry());
                record["area"]=rect(canvas->geometry());
                record["point"]=QJsonArray{pos.x(),pos.y()};
                record["hit"]=selected && selected->kind==PrimitiveKind::Track && selected->index==0;
                record["label"]=QJsonArray{status->width(),status->height(),status->heightForWidth(status->width())};
                CHECK(frame(phase,record));
                CHECK(doc==old && browser->geometry()==dock && canvas->geometry()==area && pos==point
                      && (QRegion(status->rect())-status->visibleRegion()).isEmpty()
                      && status->height()>=status->heightForWidth(status->width()));
                return true;
            }
            return frame(phase,record);
        };
        CHECK(old && old->filePath==path("ONE.PCB") && edit.revision()==2 && view("before-file"));
        NativeDispatch choose{w,false,{},target};
        choose.chooser=browser;
        choose.expectedHash=first?"0da80a2084c51afccae3a1d7ef37077bf8b784556057afa215057e2a16f93049":
            bad?"32ad9c7469ead3b46d9c61d63d792201a7813eae7a0b4990500ef785d60c19c5":
                "40d88df3f67044fbd76a8a7b320c77bd82269e8664a6d4e709836a0ab0151aa5";
        CHECK(choose.invoke(action("netlist.load")) && commands.size()==1 && commands.first().first().toString()=="netlist.load");
        // 不泵事件：这里只证明完成回调尚未交付，不假定工作线程仍在读盘。
        CHECK(loaded.isEmpty() && !open->isEnabled() && browser->netlist()==prior && edit.document()==old
            && browser->findChildren<QFutureWatcherBase*>().size()==1 && view("pending"));
        if (swap) {
            CHECK(w.inspectFile(path("B.PCB")) && edit.document()!=old && edit.revision()==3 && !browser->netlist());
            browser->raise();
            CHECK(open->isEnabled() && loaded.isEmpty() && view("switched"));
        }
        const auto current=edit.document();
        CHECK(drain(w));
        QTest::qWait(85);
        CHECK(ours(&w) && !QApplication::activeModalWidget() && edit.document()==current && open->isEnabled());
        if (swap) CHECK(loaded.isEmpty() && !browser->netlist() && !browser->mapping().resolved);
        else {
            CHECK(loaded.size()==1 && loaded.first().first().toBool()==!bad && browser->netlist()
                  && browser->mapping().resolved==2 && nodes->model()->rowCount()==2);
            if (bad) CHECK(browser->netlist()==prior && query->text()=="SOURCE_A" && details->toPlainText()==priorDetails
                           && status->text().contains("网络块缺少 )。"));
            else CHECK(browser->netlist()->filePath==target && browser->netlist()->sha256==choose.expectedHash);
        }
        CHECK(view("settled"));
        if (!layout) return true;
        // 用加载前的主窗坐标点选原走线，不按错误后的画布位置重新取点。
        CHECK(!canvas->selection() && click(&w,canvas,canvas->mapFrom(&w,point)));
        const auto hit=canvas->selection();
        CHECK(hit && hit->kind==PrimitiveKind::Track && hit->index==0 && QApplication::focusWidget()==canvas);
        browser->requestFile(path("B.NET"));
        CHECK(drain(w) && loaded.size()==2 && loaded.last().first().toBool());
        QTest::qWait(80);
        CHECK(browser->netlist() && browser->netlist()->filePath==path("B.NET") && view("recovered"));
        auto* clear=browser->findChild<QPushButton*>("netlistClear");
        CHECK(clear && clear->isEnabled() && click(&w,clear,clear->rect().center()));
        QTest::qWait(80);
        CHECK(!browser->netlist() && !clear->isEnabled() && view("cleared"));
        return true;
    }
#endif

#ifdef PT_COLD_UIA
    bool observeFile() {
        CHECK(live && !QApplication::testAttribute(Qt::AA_DontUseNativeDialogs));
        CHECK(w.inspectFile(QFileInfo("B.PCB").absoluteFilePath()) && expose());
        browser->show();browser->raise();QTest::qWait(80);
        auto* button=browser->findChild<QPushButton*>("netlistOpen");
        CHECK(button && button->isEnabled() && !browser->netlist() && frame("before-file"));
        const auto doc=edit.document();
        QSignalSpy signalsSeen(browser,&NetlistBrowser::netlistLoaded);
        NativeDispatch cancel{w,false,{}, {}};
        cancel.net=browser;
        CHECK(cancel.invoke(action("netlist.load")));
        QTest::qWait(85);
        CHECK(drain(w) && ours(&w) && !QApplication::activeModalWidget() && !browser->netlist()
              && signalsSeen.isEmpty() && edit.document()==doc && !edit.dirty() && edit.revision()==2);
        return frame("cancelled",{{"loaded",signalsSeen.size()}});
    }

    // 单个目标只服务一次冷读。原父进程核验读端退出后才允许目标正常收尾。
    // 同次客户区采样前后核对两个正文按钮，不用对话框指定值推断有效默认。
    bool buttons(QMessageBox* box,bool tab,QJsonArray& result) {
        CHECK(box && ours(box) && box==QApplication::activeModalWidget() && box->parentWidget()==&w
              && box->objectName()=="discardChangesDialog" && box->devicePixelRatioF()==1.0);
        auto* cancel=box->defaultButton();
        auto list=box->buttons();
        CHECK(cancel && cancel==box->escapeButton() && list.size()==2 && list.removeOne(cancel));
        auto* discard=qobject_cast<QPushButton*>(list.first());
        CHECK(discard && box->buttonRole(cancel)==QMessageBox::RejectRole
              && box->buttonRole(discard)==QMessageBox::DestructiveRole);
        for (auto* button:{cancel,discard}) {
            auto* node=QAccessible::queryAccessibleInterface(button);
            CHECK(node && node->isValid() && node->role()==QAccessible::Button && node->object()==button
                  && node->text(QAccessible::Name)==button->text() && button->window()==box);
            const auto state=node->state();
            const auto r=node->rect();
            CHECK(!state.disabled && !state.invisible && !state.offscreen && button->isEnabled() && button->isVisible()
                  && r==QRect(button->mapToGlobal(QPoint()),button->size()) && !r.isEmpty()
                  && button->isDefault()==(button==(tab?discard:cancel)) && button->hasFocus()==button->isDefault()
                  && bool(state.defaultButton)==button->isDefault() && bool(state.focused)==button->hasFocus());
            result.append(QJsonObject{{"name",button->text()},{"reject",button==cancel},
                {"effective",button->isDefault()},{"focus",button->hasFocus()},
                {"accessibleDefault",bool(state.defaultButton)},{"accessibleFocus",bool(state.focused)},
                {"id",qint64(QAccessible::uniqueId(node))},{"rect",QJsonArray{r.x(),r.y(),r.x()+r.width(),r.y()+r.height()}}});
        }
        return true;
    }

    // 在每轮外部缓存前后各取一次本窗口状态，区分当前网表与失败的候选。
    bool netProjection(QJsonObject& record) {
        CHECK(ours(&w) && w.devicePixelRatioF()==1 && QApplication::focusWidget()==canvas
              && edit.document() && edit.document().get()==canvas->document() && edit.revision()==2
              && !edit.dirty() && !edit.canUndo() && !edit.canRedo() && commands.isEmpty() && boards.isEmpty());
        const auto* net=browser->netlist();
        QJsonObject fields;
        for (const auto name:{"boardCanvas","netlistStatus","netlistDetails","netlistSearch","fileInfoText",
                              "netlistOpen","netlistClear","copperAnalyze"}) {
            auto* widget=w.findChild<QWidget*>(name);
            CHECK(widget && widget->isVisible() && widget->window()==&w);
            auto* node=QAccessible::queryAccessibleInterface(widget);
            CHECK(node && node->isValid() && node->object()==widget);
            const auto r=node->rect();
            CHECK(!r.isEmpty() && r==QRect(widget->mapToGlobal(QPoint()),widget->size()));
            QJsonObject field{{"id",qint64(QAccessible::uniqueId(node))},{"enabled",widget->isEnabled()},
                              {"focus",widget->hasFocus()},{"rect",QJsonArray{r.x(),r.y(),r.x()+r.width(),r.y()+r.height()}}};
            if (auto* label=qobject_cast<QLabel*>(widget)) field["text"]=label->text();
            if (auto* box=qobject_cast<QPlainTextEdit*>(widget)) field["text"]=box->toPlainText();
            if (auto* search=qobject_cast<QLineEdit*>(widget)) field["text"]=search->text();
            fields[name]=field;
        }
        record={{"fields",fields},{"notice",canvas->documentNotice()},{"revision",2},
                {"board",edit.document()->sha256},{"net",net?net->sha256:QString()},
                {"resolved",browser->mapping().resolved}};
        return true;
    }

    // 同一个文档切换前后保留控件身份。库是非模态窗口，主板仍应持有自己的说明。
    bool canvasProjection(QJsonObject& record,LibraryBrowser* lib) {
        CHECK(!edit.dirty() && !edit.canUndo() && !edit.canRedo() && canvas->document()==edit.document().get());
        record={{"revision",qint64(edit.revision())},{"mainTitle",w.windowTitle()}};
        auto field=[&](BoardCanvas* area) {
            CHECK(area && area->devicePixelRatioF()==1);
            auto* node=QAccessible::queryAccessibleInterface(area);
            CHECK(node && node->isValid() && node->object()==area && node->role()==QAccessible::Client);
            const auto r=node->rect();
            const auto* doc=area->document();
            const auto text=area->documentNotice();
            const auto description=node->text(QAccessible::Description);
            CHECK(description==QString(text).replace('\n'," · ") && node->text(QAccessible::Name)=="板图工作区");
            CHECK(!area->isVisible() || (!r.isEmpty() && r==QRect(area->mapToGlobal(QPoint()),area->size())));
            const auto id=area->selection();
            record[area->objectName()]=QJsonObject{{"id",qint64(QAccessible::uniqueId(node))},
                {"enabled",area->isEnabled()},{"focus",area->hasFocus()},{"visible",area->isVisible()},
                {"rect",QJsonArray{r.x(),r.y(),r.x()+r.width(),r.y()+r.height()}},
                {"notice",text},{"description",description},{"hash",doc?doc->sha256:QString()},
                {"hit",id && id->kind==PrimitiveKind::Track && id->index==0}};
            return true;
        };
        return field(canvas) && (!lib || field(lib->findChild<BoardCanvas*>("libraryPreview")));
    }

    bool prepareCanvas(const QString& mode,LibraryBrowser*& lib) {
        CHECK(live && witnessedClick(&w,canvas,canvas->boardToScreen({250,300}).toPoint()));
        QTest::qWait(45);
        if (mode=="uia-canvas-board") return true;
        QJsonObject initial;
        CHECK(canvasProjection(initial,nullptr) && frame("before",{{"projection",initial}}));
        if (mode=="uia-canvas-swap") {
            CHECK(w.inspectFile(QFileInfo("MIXED.PCB").absoluteFilePath()));
            QTest::qWait(60);
            CHECK(edit.revision()==3 && witnessedClick(&w,canvas,canvas->boardToScreen({1000,1012}).toPoint()));
            QTest::qWait(45);
            return true;
        }
        if (mode=="uia-canvas-clear") {
            auto* close=action("file.close");
            CHECK(close && close->isEnabled());
            close->trigger();
            QTest::qWait(60);
            return !edit.document() && edit.revision()==3 && canvas->hasFocus();
        }
        lib=w.findChild<LibraryBrowser*>();
        CHECK(lib && (mode=="uia-canvas-lib" || mode=="uia-canvas-libclear"));
        // 不走 showBrowser() 中显式的 raise/activateWindow，只接受 show() 后的自然前景。
        lib->show();
        lib->requestLibrary(QFileInfo("OWN.LIB").absoluteFilePath());
        CHECK(drain(w) && lib->library() && QTest::qWaitForWindowExposed(lib,1200));
        QTest::qWait(80);
        auto* area=lib->findChild<BoardCanvas*>("libraryPreview");
        CHECK(area && witnessedClick(lib,area,area->boardToScreen({0,0}).toPoint()));
        QTest::qWait(45);
        CHECK(area->hasFocus() && area->selection() && area->selection()->kind==PrimitiveKind::Track
              && area->selection()->index==0);
        if (mode=="uia-canvas-libclear") {
            QJsonObject loaded;
            CHECK(canvasProjection(loaded,lib) && capture(lib,"loaded",{{"projection",loaded}}));
            auto* close=lib->findChild<QPushButton*>("libraryClose");
            auto* search=lib->findChild<QLineEdit*>("librarySearch");
            CHECK(close && search && click(lib,close,close->rect().center()));
            QTest::qWait(60);
            CHECK(!lib->library() && !area->document() && !area->isVisible() && click(lib,search,search->rect().center()));
        }
        return edit.revision()==2;
    }

    // 被动观察同一窗口的初始空板、两次换入和关闭；不向后台窗口投递输入。
    bool emptyHelp(const QString& mode,HWND initial) {
        CHECK(initial && live && canvas && !edit.document() && canvas->documentNotice().isEmpty());
        if (mode=="uia-read-help-wide") w.resize(1440,850);
        if (mode=="uia-read-help-large") {
            w.resize(1058,760);
            auto font=canvas->font();
            font.setPixelSize(20);
            canvas->setFont(font);
        }
        w.setAttribute(Qt::WA_ShowWithoutActivating);
        w.show();
        CHECK(QTest::qWaitForWindowExposed(&w,1200) && passiveWindow(&w,initial));
        QTest::qWait(75);
        const auto geometry=canvas->geometry();
        const auto font=canvas->font();
        auto shot=[&](const QString& stage) {
            QJsonObject state;
            CHECK(passiveWindow(&w,initial) && canvas->geometry()==geometry && canvas->font()==font);
            CHECK(canvasProjection(state,nullptr));
            return capture(&w,stage,{{"projection",state},{"pixels",font.pixelSize()},
                {"window",QJsonArray{w.width(),w.height()}}},initial);
        };
        CHECK(shot("empty"));
        const auto empty=canvas->grab().toImage();
        CHECK(!empty.isNull() && passiveWindow(&w,initial));
        for (const auto& name:{QStringLiteral("B.PCB"),QStringLiteral("MIXED.PCB")}) {
            CHECK(w.inspectFile(QFileInfo(name).absoluteFilePath()));
            QTest::qWait(60);
            CHECK(edit.document() && shot(name=="B.PCB"?"loaded":"swapped"));
        }
        auto* close=action("file.close");
        CHECK(close && close->isEnabled() && !edit.dirty() && passiveWindow(&w,initial));
        close->trigger();
        QTest::qWait(60);
        CHECK(passiveWindow(&w,initial) && !edit.document() && canvas->geometry()==geometry
              && canvas->font()==font && canvas->grab().toImage()==empty);
        return true;
    }

    bool passiveCanvas(const QString& mode,LibraryBrowser*& lib,HWND initial) {
        if (mode.startsWith("uia-read-help-")) return emptyHelp(mode,initial);
        CHECK(initial && live && canvas && browser && w.inspectFile(QFileInfo("B.PCB").absoluteFilePath()));
        w.setAttribute(Qt::WA_ShowWithoutActivating);
        w.show();
        CHECK(QTest::qWaitForWindowExposed(&w,1200) && passiveWindow(&w,initial));
        QTest::qWait(75);
        if (mode=="uia-read-board") return true;
        QJsonObject before;
        CHECK(canvasProjection(before,nullptr) && capture(&w,"before",{{"projection",before}},initial));
        if (mode=="uia-read-swap") {
            CHECK(w.inspectFile(QFileInfo("MIXED.PCB").absoluteFilePath()));
        } else if (mode=="uia-read-clear") {
            auto* close=action("file.close");
            CHECK(close && close->isEnabled() && !edit.dirty());
            close->trigger(); // 仅初始化本进程无修改文档的关闭状态，不投递按键或点击。
            CHECK(!edit.document());
        } else {
            lib=w.findChild<LibraryBrowser*>();
            CHECK(lib && lib->loadLibrary(QFileInfo("OWN.LIB").absoluteFilePath()));
            lib->setAttribute(Qt::WA_ShowWithoutActivating);
            lib->show();
            CHECK(QTest::qWaitForWindowExposed(lib,1200) && passiveWindow(lib,initial));
            if (mode=="uia-read-libclear") {
                QTest::qWait(60);
                QJsonObject loaded;
                CHECK(canvasProjection(loaded,lib) && capture(lib,"loaded",{{"projection",loaded}},initial));
                lib->clearLibrary();
            }
        }
        QTest::qWait(75);
        return passiveWindow(&w,initial) && (!lib || passiveWindow(lib,initial));
    }

    bool observeQt(bool dirty,bool tab,const QString& binding={},const QString& netMode={}) {
        const bool project=!netMode.isEmpty();
        const bool passive=netMode.startsWith("uia-read-");
        const HWND initial=passive?GetForegroundWindow():nullptr;
        const bool areaMode=passive || netMode.startsWith("uia-canvas-");
        LibraryBrowser* lib=nullptr;
        if (areaMode || netMode=="uia-state-narrow") w.resize(1100,760);
        if (passive) {
            CHECK(!dirty && !tab && binding.isEmpty() && passiveCanvas(netMode,lib,initial));
        } else CHECK(live && w.inspectFile(QFileInfo("B.PCB").absoluteFilePath()) && expose(areaMode));
        QJsonArray results;
        if (project && !areaMode) {
            CHECK(!dirty && !tab && binding.isEmpty() && !browser->netlist());
            QObject witness;
            QObject::connect(browser,&NetlistBrowser::netlistLoaded,&witness,[&](bool ok){results.append(ok);});
            if (netMode!="uia-state-empty") {
                browser->requestFile(QFileInfo("A.NET").absoluteFilePath());
                CHECK(drain(w) && results==QJsonArray{true} && browser->netlist() && browser->mapping().resolved==2);
                if (netMode=="uia-state-retained" || netMode=="uia-state-narrow") {
                    const auto* original=browser->netlist();
                    auto* search=browser->findChild<QLineEdit*>("netlistSearch");
                    CHECK(search);
                    search->setText("GND");
                    browser->requestFile(QFileInfo("INVALID.NET").absoluteFilePath());
                    CHECK(drain(w) && results.size()==2 && !results.last().toBool() && browser->netlist()==original
                          && search->text()=="GND" && browser->mapping().resolved==2);
                } else if (netMode=="uia-state-cleared") {
                    browser->clearExternal();
                    CHECK(!browser->netlist() && !browser->mapping().resolved);
                }
            }
        }
        if (!passive) {
            browser->show();browser->raise();QTest::qWait(75);
            CHECK(ours(&w) && QApplication::focusWidget()==canvas);
            if (areaMode) CHECK(prepareCanvas(netMode,lib));
        }
        auto projection=[&](QJsonObject& state) {
            return areaMode ? canvasProjection(state,lib) : netProjection(state);
        };
        auto observe=[&](QWidget* top) {
            auto validWindow=[&] { return passive ? passiveWindow(top,initial) : ours(top); };
            CHECK(validWindow() && !QApplication::activePopupWidget());
            const auto nonce=QCoreApplication::arguments().at(2).toLatin1();
            const auto main=QString::number(w.winId()),front=QString::number(top->winId());
            const auto tid=qint64(GetCurrentThreadId());
            auto* box=qobject_cast<QMessageBox*>(top);
            QJsonArray frameButtons;
            QJsonObject projected;
            int generation=0;
            QObject focusWatch;
            if (!binding.isEmpty() || project) {
                QObject::connect(qApp,&QApplication::focusChanged,&focusWatch,[&](QWidget*,QWidget*) { ++generation; });
            }
            if (tab) {
                QJsonArray initial;
                CHECK(buttons(box,false,initial) && key(box,Qt::Key_Tab));
            }
            const auto before=QApplication::focusWidget();
            CHECK(passive ? !before : before && before->window()==top);
            if (dirty) {
                const auto begin=tick();
                QJsonArray after;
                CHECK(buttons(box,tab,frameButtons) && capture(box,"dialog",{{"default",box->defaultButton()->text()},
                    {"focusIsDefault",before==box->defaultButton()},{"title",box->windowTitle()},{"buttons",frameButtons}})
                    && buttons(box,tab,after) && after==frameButtons && tick()-begin<5000000);
            } else {
                if (project) CHECK(projection(projected));
                if (lib || passive) CHECK(capture(top,"canvas",{{"title",top->windowTitle()},{"projection",projected}},initial));
                else CHECK(frame("canvas",{{"title",w.windowTitle()},{"canvasName",canvas->accessibleName()},
                                           {"projection",projected},{"results",results}}));
            }
            const auto start=tick();
            note({{"phase","ready"},{"main",main},{"front",front},{"thread",tid},{"title",w.windowTitle()},{"passive",passive}});
            CHECK(create("ready.tmp",nonce) && QFile::rename("ready.tmp","ready"));
            // 保持 GUI 事件分派；不在每次处理完队列后让 GUI 线程休眠。
            QEventLoop loop;
            QTimer monitor;
            bool valid=true;
            int samples=0;
            QByteArray challenge;
            const int needed=binding=="uia-abort"?2:4;
            auto witness=[&]() {
                if (project) {
                    if (samples==needed) return true;
                    const auto prefix=QString("sample-%1").arg(samples);
                    if (!QFileInfo::exists(prefix+".ask")) return true;
                    QJsonObject current;
                    CHECK(unchanged(prefix+".ask",nonce) && projection(current) && current==projected && generation==0);
                    note({{"sample",samples},{"generation",generation},{"projection",current},{"front",front},{"thread",tid}});
                    CHECK(create(prefix+".tmp",nonce) && QFile::rename(prefix+".tmp",prefix+".ack"));
                    ++samples;
                    return true;
                }
                if (!dirty) return true;
                QJsonArray current;
                CHECK(buttons(box,tab,current) && current==frameButtons);
                // 四次同步点只读取状态。读端不向窗口发送按键或消息。
                if (samples==needed) {
                    if (binding.isEmpty() || !challenge.isEmpty() || !QFileInfo::exists("refresh.done")) return true;
                    QFile file("refresh");
                    if (!file.open(QIODevice::ReadOnly)) {
                        note({{"失败行",__LINE__},{"刷新读取失败",file.errorString()}});
                        return false;
                    }
                    challenge=file.read(65);
                    file.close();
                    CHECK(challenge.size()==64 && challenge.startsWith(nonce) && generation==0);
                    // 仅负对照：故意在读端退出后切走再切回。最终焦点与最初相同，但代次已变化。
                    if (binding=="uia-cycle") {
                        QJsonArray away,back;
                        CHECK(key(box,Qt::Key_Tab) && buttons(box,true,away) && generation==1);
                        note({{"phase","away"},{"generation",generation},{"buttons",away}});
                        CHECK(key(box,Qt::Key_Tab) && buttons(box,false,back) && back==frameButtons && generation==2);
                    }
                    CHECK(ours(box) && QApplication::focusWidget()==before && edit.dirty() && edit.revision()==3);
                    note({{"phase","refresh"},{"generation",generation},{"challenge",QString::fromLatin1(challenge)},
                          {"front",front},{"main",main},{"thread",tid},{"buttons",frameButtons},{"revision",3}});
                    CHECK(create("refreshed",challenge) && create("refreshed.done",{}));
                    return true;
                }
                const auto prefix=QString("sample-%1").arg(samples);
                if (!QFileInfo::exists(prefix+".ask")) return true;
                CHECK(unchanged(prefix+".ask",nonce));
                CHECK(binding.isEmpty() || generation==0);
                note({{"sample",samples},{"generation",generation},{"buttons",current},{"front",front},{"thread",tid}});
                CHECK(create(prefix+".tmp",nonce) && QFile::rename(prefix+".tmp",prefix+".ack"));
                ++samples;
                return true;
            };
            QObject::connect(&monitor,&QTimer::timeout,&loop,[&]{
                valid=valid && validWindow() && QApplication::focusWidget()==before && tick()-start<55000000 && witness();
                if (!valid || QFileInfo::exists(binding.isEmpty()?"observed":"settle.done")) loop.quit();
            });
            monitor.start(10);
            loop.exec();
            monitor.stop();
            CHECK(valid && validWindow() && QApplication::focusWidget()==before && (!dirty || (samples==needed && witness())));
            if (!binding.isEmpty()) {
                CHECK(!challenge.isEmpty() && unchanged("settle",challenge) && !QFileInfo::exists("observed")
                      && generation==(binding=="uia-cycle"?2:0));
                note({{"phase","settled"},{"generation",generation},{"front",front},{"main",main}});
                return true;
            }
            CHECK(unchanged("observed",nonce));
            if (project) {
                QJsonObject current;
                CHECK(samples==needed && generation==0 && projection(current) && current==projected);
            }
            note({{"phase","observed"},{"main",main},{"front",front}});
            return true;
        };
        if (areaMode) return lib ? observe(lib) && lib->close() : observe(&w);
        if (!dirty) return observe(&w) && !edit.dirty() && edit.revision()==2;
        CHECK(selectFirst({250,300}) && key(&w,Qt::Key_Delete) && edit.dirty() && edit.revision()==3);
        const auto changed=edit.document();
        bool seen=false;
        QObject witness{nullptr};
        QTimer::singleShot(85,&witness,[&] {
            auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box) return;
            if (!observe(box)) {
                // 保留失败，避免父端在窗口已经停止取样后继续空等。
                if (!binding.isEmpty() && ours(box) && box==QApplication::activeModalWidget()
                    && box->parentWidget()==&w && box->objectName()=="discardChangesDialog") box->reject();
                return;
            }
            if (!ours(box) || box!=QApplication::activeModalWidget()) return;
            QJsonArray restored;
            if ((tab && !key(box,Qt::Key_Tab)) || !buttons(box,false,restored)) return;
            if (!binding.isEmpty()) {
                // 诊断无任何放行分支，由本进程直接拒绝对话框，绝不根据文件执行按钮动作。
                box->reject();
                seen=!box->isVisible();
                return;
            }
            auto* cancel=box->defaultButton();
            seen=cancel && box->buttonRole(cancel)==QMessageBox::RejectRole && click(box,cancel,cancel->rect().center());
        });
        CHECK(!w.close() && seen && !QApplication::activeModalWidget() && edit.document()==changed && edit.canUndo());
        QTest::qWait(75);
        CHECK(ours(&w) && edit.dirty() && edit.revision()==3 && frame("preserved"));
        CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && edit.revision()==4 && !edit.dirty());
        return true;
    }
#endif

    bool session(bool discard) {
        CHECK(live && w.inspectFile(QFileInfo("B.PCB").absoluteFilePath()) && expose());
        auto hwnd=HWND(w.winId());
        int requests=0;
        QObject scope;
        QObject::connect(qApp,&QGuiApplication::commitDataRequest,&scope,[&](QSessionManager&){++requests;});
        CHECK(ours(&w) && SendMessageW(hwnd,WM_QUERYENDSESSION,0,0)==1 && requests==1);
        SendMessageW(hwnd,WM_ENDSESSION,FALSE,0);
        CHECK(selectFirst({250,300}) && key(&w,Qt::Key_Delete) && edit.dirty());
        auto snapshot=edit.document();
        QueueGate gate;
        CHECK(gate.block());
        w.requestOpenFile(QFileInfo("MIXED.PCB").absoluteFilePath());
        CHECK(!action("file.open")->isEnabled() && !action("file.save_as")->isEnabled() && ours(&w));
        bool clicked=false;
        QTimer::singleShot(45,&scope,[&] {
            auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box || !ours(box) || box->parentWidget()!=&w || !qApp->isSavingSession()
                || box->objectName()!="discardChangesDialog" || box->buttonRole(box->defaultButton())!=QMessageBox::RejectRole) return;
            if (!capture(box,"query")) return;
            for (auto* b:box->buttons()) if (box->buttonRole(b)==(discard?QMessageBox::DestructiveRole:QMessageBox::RejectRole)) {
                clicked=click(box,b,b->rect().center());return;
            }
        });
        const auto allowed=SendMessageW(hwnd,WM_QUERYENDSESSION,0,ENDSESSION_LOGOFF);
        // 模拟系统最终取消。即使选择了放弃也不发送真正结束会话通知。
        SendMessageW(hwnd,WM_ENDSESSION,FALSE,ENDSESSION_LOGOFF);
        CHECK(clicked && requests==2 && allowed==int(discard) && !qApp->isSavingSession());
        CHECK(gate.finish() && drain(w) && boards.isEmpty() && edit.document()==snapshot && edit.dirty());
        CHECK(edit.canUndo() && !edit.canRedo() && edit.revision()==3 && action("file.open")->isEnabled());
        CHECK(frame("preserved",{{"allowed",bool(allowed)},{"requests",requests}}));
        CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && !edit.dirty());
        return true;
    }

    bool libraryDialog(const QString& mode) {
        const bool native=mode!="lib-choose";
        const bool cancelOnly=mode=="native-lib";
        const auto pcb=QFileInfo("MIXED.PCB").absoluteFilePath();
        const auto path=QFileInfo("OWN.LIB").absoluteFilePath();
        auto* lib=w.findChild<LibraryBrowser*>();
        auto* place=action("place.track");
        auto* commit=w.findChild<QPushButton*>("trackPlacementCommit");
        CHECK(lib && place && commit && w.inspectFile(pcb) && expose());
        CHECK(selectFirst({1000,1012}) && key(&w,Qt::Key_Delete) && selectFirst({1100,1012}));
        CHECK(key(&w,Qt::Key_Delete) && key(&w,Qt::Key_Z,Qt::ControlModifier));
        const auto changed=edit.document();
        const auto original=edit.original();
        auto intact=[&] {
            return edit.document()==changed && edit.original()==original && edit.revision()==5
                && edit.dirty() && edit.canUndo() && edit.canRedo() && changed->tracks.size()==2
                && boards.isEmpty() && !canvas->trackPlacementMode() && !commit->isEnabled();
        };
        CHECK(commands.size()==3 && intact() && place->isEnabled());
        CHECK(w.beginTrackPlacement(12,1) && w.setTrackPlacementStart({1040,1040})
              && w.previewTrackPlacementEnd({1175,1070}) && commit->isEnabled());
        QTest::qWait(65);
        CHECK(canvas->trackPlacementMode() && QApplication::focusWidget()==canvas && frame("preview"));
        QSignalSpy loaded(lib,&LibraryBrowser::libraryLoaded);
        if (native) {
            CHECK(live && !QApplication::testAttribute(Qt::AA_DontUseNativeDialogs));
            if (cancelOnly) {
                w.openLibrary(path);
            } else {
                CHECK(key(&w,Qt::Key_L,Qt::ControlModifier) && QTest::qWaitForWindowExposed(lib,1200));
                QTest::qWait(75);
                CHECK(ours(lib) && intact() && !lib->library() && loaded.isEmpty() && commands.size()==4
                    && commands.last().first().toString()=="library.browse");
                CHECK(key(lib,Qt::Key_F,Qt::ControlModifier) && QApplication::focusWidget()==lib->findChild<QLineEdit*>("librarySearch"));
                CHECK(capture(lib,"empty-library",{{"revision",5},{"command","library.browse"}}));
                NativeDispatch choose{w,false,{},path};
                choose.library=lib;
                CHECK(choose.invoke(nullptr) && intact() && commands.size()==4);
            }
        } else {
            CHECK(QApplication::testAttribute(Qt::AA_DontUseNativeDialogs) && action("library.file")->isEnabled());
            // 主窗快捷键进入库文件框。只允许本槽的合成副本，不操作系统文件框或其它窗口。
            QObject observer{nullptr};
            QStringList selected;
            bool sent=false;
            auto choose=[&] {
                const auto start=tick();
                auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                CHECK(dialog && ours(dialog) && dialog->parentWidget()==lib && dialog->fileMode()==QFileDialog::ExistingFile
                    && dialog->windowTitle()=="打开旧封装库（只读）" && dialog->acceptMode()==QFileDialog::AcceptOpen);
                auto* name=dialog->findChild<QLineEdit*>("fileNameEdit");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                auto* open=buttons?buttons->button(QDialogButtonBox::Open):nullptr;
                CHECK(intact() && name && open && name->text().isEmpty() && QApplication::focusWidget()==name);
                QObject::connect(dialog,&QFileDialog::fileSelected,&observer,[&](const QString& file){
                    selected.append(QDir::fromNativeSeparators(file));
                    note({{"phase","selected"},{"path",selected.last()}});
                });
                QTest::keyClicks(name,path);
                auto* popup=QApplication::activePopupWidget();
                CHECK(ours(dialog) && name->text()==path && name->completer() && popup && popup->isVisible()
                    && popup==name->completer()->popup() && name->completer()->widget()==name && popup->windowHandle());
                note({{"phase","completion"},{"name",name->text()},{"owner",name->objectName()}});
                QTest::keyClick(popup->windowHandle(),Qt::Key_Escape);
                CHECK(!QApplication::activePopupWidget() && ours(dialog) && QApplication::focusWidget()==name
                    && name->text()==path && open->isEnabled() && dialog->selectedFiles()==QStringList{path});
                note({{"phase","qt-open"},{"path",path},{"focus",name->objectName()},
                      {"command",commands.last().first().toString()},{"placement",canvas->trackPlacementMode()}});
                CHECK(tick()-start<5000000);
                return click(dialog,open,open->rect().center());
            };
            QTimer::singleShot(95,&observer,[&]{ sent=choose(); });
            CHECK(ours(&w) && !QApplication::activeModalWidget());
            QTest::keyClick(w.windowHandle(),Qt::Key_L,Qt::ControlModifier|Qt::ShiftModifier);
            CHECK(sent && selected==QStringList{path} && commands.size()==4 && commands.last().first().toString()=="library.file");
        }
        CHECK(drain(w) && loaded.size()==1 && loaded.first().first().toBool() && QTest::qWaitForWindowExposed(lib,1200));
        QTest::qWait(70);
        auto* search=lib->findChild<QLineEdit*>("librarySearch");
        auto* entries=lib->findChild<QListWidget*>("libraryEntries");
        auto* preview=lib->findChild<BoardCanvas*>("libraryPreview");
        auto* status=lib->findChild<QLabel*>("libraryStatus");
        auto* open=lib->findChild<QPushButton*>("libraryOpen");
        auto* clear=lib->findChild<QPushButton*>("libraryClose");
        const auto* library=lib->library();
        CHECK(library && library->filePath==path && library->entries.size()==1 && intact() && search && entries && preview);
        CHECK(library->sha256=="44dba6001867150936b95b071109ff847d459914cabd8f27eb589088bb897818");
        if (!live) {
            // 离屏插件的文件框关闭后没有可靠的活动窗口；只核读入和清理，不补造桌面焦点。
            note({{"phase","offline-loaded"},{"path",path},{"revision",qint64(edit.revision())}});
            CHECK(lib->close());
            action("edit.undo")->trigger();
            return !edit.dirty();
        }
        CHECK(ours(lib) && status && open && clear && open->isEnabled() && clear->isEnabled());
        CHECK(!place->isEnabled() && !action("file.save_as")->isEnabled() && entries->currentRow()==0 && preview->document());
        CHECK(key(lib,Qt::Key_F,Qt::ControlModifier) && QApplication::focusWidget()==search);
        const auto filter=library->entries.first().name.left(1);
        CHECK(!filter.isEmpty() && filter.front().isLetter() && filter.front().unicode()<128);
        QTest::keyClicks(search,filter);
        const auto current=preview->document();
        const auto summary=status->text();
        CHECK(search->text()==filter && summary.contains("匹配 1 / 1") && entries->currentRow()==0);
        CHECK(capture(lib,"filtered",{{"path",path},{"hash",library->sha256},{"query",filter},{"status",summary}}));
        if (cancelOnly) {
            // 在库窗口内聚焦检索框后 Ctrl+O，原生框只取消，不填文件名。
            NativeDispatch cancel{w,false,{}, {}};
            cancel.library=lib;
            CHECK(cancel.invoke(nullptr));
            QTest::qWait(80);
            CHECK(ours(lib) && !QApplication::activeModalWidget() && intact() && commands.size()==3);
            CHECK(lib->library()==library && preview->document()==current && search->text()==filter && entries->currentRow()==0
                  && status->text()==summary && loaded.size()==1 && open->isEnabled() && clear->isEnabled());
            CHECK(capture(lib,"cancelled",{{"query",search->text()},{"status",status->text()}}));
        }
        CHECK(click(lib,clear,clear->rect().center()) && !lib->library() && search->text().isEmpty() && !entries->count());
        CHECK(!preview->document() && !clear->isEnabled() && open->isEnabled() && intact());
        CHECK(capture(lib,"cleared",{{"status",status->text()}}) && lib->close());
        QTest::qWait(75);
        CHECK(ours(&w) && intact() && place->isEnabled() && commands.size()==(cancelOnly?3:4) && frame("retained"));
        CHECK(selectFirst({1100,1012}) && key(&w,Qt::Key_Y,Qt::ControlModifier));
        CHECK(edit.document()->tracks.size()==1 && !edit.canRedo() && edit.revision()==6 && frame("redone"));
        CHECK(key(&w,Qt::Key_Z,Qt::ControlModifier) && key(&w,Qt::Key_Z,Qt::ControlModifier));
        CHECK(!edit.dirty() && !edit.canUndo() && edit.canRedo() && edit.revision()==8 && edit.document()->tracks.size()==3);
        return frame("clean");
    }

    bool switchBoard(bool parameters) {
        CHECK(w.inspectFile(QFileInfo("MIXED.PCB").absoluteFilePath()) && expose());
        const auto path=QFileInfo("B.PCB").absoluteFilePath();
        auto* place=action("place.track");
        auto* commit=w.findChild<QPushButton*>("trackPlacementCommit");
        const auto before=edit.document();
        CHECK(place && commit && place->isEnabled() && edit.revision()==2 && frame("original"));
        auto busy=[&] {
            return edit.document()==before && !canvas->trackPlacementMode() && !commit->isEnabled()
                && why->text().contains("正在读取") && !place->isEnabled() && !action("file.open")->isEnabled()
                && !action("file.save_as")->isEnabled() && w.statusBar()->currentMessage().startsWith("正在后台读取板图")
                && boards.isEmpty() && !edit.dirty() && edit.revision()==2;
        };
        auto installed=[&] {
            return boards.size()==1 && boards.first().first().toBool() && edit.original() && edit.original()->filePath==path
                && edit.document()!=before && edit.revision()==3 && edit.document()->tracks.size()==3
                && !canvas->trackPlacementMode() && !commit->isEnabled() && !place->isEnabled()
                && why->text().contains("规范 CRLF") && !edit.dirty() && !edit.canUndo() && !edit.canRedo();
        };
        if (parameters) {
            // 同一个模态参数框内启动小板真实异步请求，等安装完成再接受旧参数。
            QPointer<QDialog> dialog;
            bool requested=false,accepted=false;
            QObject witness{nullptr};
            QObject::connect(&w,&MainWindow::boardLoadFinished,&witness,[&](bool ok) {
                if (!ok || !requested || !dialog || QApplication::activeModalWidget()!=dialog || !installed()) return;
                QTimer::singleShot(20,&witness,[&]{
                    if (!dialog || QApplication::activeModalWidget()!=dialog || !ours(dialog) || !installed()) return;
                    auto* layer=dialog->findChild<QLineEdit*>("trackLayer");
                    if (!layer || QApplication::focusWidget()!=layer || !key(dialog,Qt::Key_1) || layer->text()!="1") return;
                    if (!capture(dialog,"installed",{{"revision",3},{"path",path},{"reason",why->text()}})) return;
                    accepted=key(dialog,Qt::Key_Return);
                });
            });
            QTimer::singleShot(55,&witness,[&]{
                dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog || !ours(dialog) || dialog->objectName()!="trackPlacementDialog") return;
                w.requestOpenFile(path);
                if (!busy()) return;
                note({{"phase","requested"},{"revision",2},{"hint",w.statusBar()->currentMessage()}});
                requested=true;
            });
            CHECK(key(&w,Qt::Key_F3) && requested && accepted && commands.size()==1
                && commands.first().first().toString()=="place.track" && !QApplication::activeModalWidget());
            CHECK(w.statusBar()->currentMessage().contains("选择参数期间板图或读取状态已变化"));
        } else {
            CHECK(w.beginTrackPlacement(12,1) && w.setTrackPlacementStart({1040,1040})
                  && w.previewTrackPlacementEnd({1175,1070}) && commit->isEnabled());
            QTest::qWait(65);
            CHECK(ours(&w) && canvas->trackPlacementMode() && frame("preview"));
            // 不阻塞线程池。发键前与画布真实收到 F3 时都要仍处于读取态。
            struct Watch final:QObject {
                BoardCanvas* canvas=nullptr;
                std::function<bool()> loading;
                int keys=0;
                bool matched=false;
                bool eventFilter(QObject* receiver,QEvent* event) override {
                    if (receiver==canvas && event->type()==QEvent::KeyPress
                        && static_cast<QKeyEvent*>(event)->key()==Qt::Key_F3) {
                        ++keys;matched=loading();
                        note({{"phase","received"},{"busy",matched},{"focus",QApplication::focusWidget()==canvas}});
                    }
                    return false;
                }
            } watch;
            watch.canvas=canvas;
            watch.loading=[&]{return busy() && ours(&w) && QApplication::focusWidget()==canvas;};
            canvas->installEventFilter(&watch);
            w.requestOpenFile(path);
            CHECK(busy() && QApplication::focusWidget()==canvas && commands.isEmpty());
            note({{"phase","requested"},{"revision",2},{"hint",w.statusBar()->currentMessage()}});
            CHECK(key(&w,Qt::Key_F3) && watch.keys==1 && watch.matched && commands.isEmpty());
        }
        CHECK(drain(w) && installed() && !QApplication::activeModalWidget() && !QApplication::activePopupWidget());
        QTest::qWait(60);
        return frame("result");
    }

    bool nativeSave(bool replace) {
        const auto a=QFileInfo("B.PCB").absoluteFilePath(),b=QFileInfo("MIXED.PCB").absoluteFilePath();
        const auto output=QFileInfo("B-edited.pcb").absoluteFilePath();
        CHECK(live && !QApplication::testAttribute(Qt::AA_DontUseNativeDialogs) && !QFileInfo::exists(output));
        CHECK(w.inspectFile(a) && expose() && frame("before") && edit.revision()==2);
        const auto old=edit.original();
        NativeDispatch dispatch{w,replace,b,output};
        CHECK(dispatch.invoke(action("file.save_as")));
        QTest::qWait(60);
        CHECK(ours(&w) && edit.original()->filePath==(replace?b:a) && (edit.original()!=old)==replace
            && edit.revision()==(replace?3:2) && !edit.dirty() && !edit.canUndo() && !edit.canRedo()
            && !QFileInfo::exists(output) && !info->toPlainText().contains("最近另存为：")
            && action("file.save_as")->isEnabled() && boards.isEmpty());
        return frame("returned",{{"warned",dispatch.warned},{"commandCount",qint64(commands.size())}});
    }
    bool cancelWindow(bool early,const QString& input) {
        CHECK(!live && expose());
        QSignalSpy nets(browser,&NetlistBrowser::netlistLoaded);
        auto* menu=w.findChild<QMenu*>("menu.F");
        auto* open=action("file.open");auto* save=action("file.save_as");auto* close=action("file.close");
        const auto start=tick();
        w.requestOpenFileWithNetlist(input,QFileInfo("A.NET").absoluteFilePath());
        QTest::qWait(55);
        CHECK(key(&w,Qt::Key_F) && menu && menu==QApplication::activePopupWidget());
        auto allow=[&](const QString& stage) {
            const auto sample=tick();
            const auto tree=snapshot(w);
            const auto fields=tree["fields"].toObject();
            const bool busy=fields.size()==10 && fields["status"].toObject()["name"].toString().startsWith("正在后台读取板图")
                && !open->isEnabled() && !save->isEnabled() && close->isEnabled() && edit.revision()==1 && !edit.original()
                && boards.isEmpty() && nets.isEmpty() && QApplication::activePopupWidget()==menu
                && QApplication::focusWidget()==canvas && menu->isVisible() && ours(&w);
            note({{"phase",stage},{"fromStart",sample-start},{"busy",busy},{"tree",tree}});
            return busy && tick()-sample<5000000;
        };
        CHECK(allow("before"));
        // 迟到对照等待正常交付，绝不按先前的状态给已经安装的板发 C。
        if (early) QTest::qWait(95);
        else CHECK(drain(w));
        const bool permit=allow("decision");
        CHECK(permit==early);
        QTest::keyClick(menu->windowHandle(),permit?Qt::Key_C:Qt::Key_Escape);
        CHECK(!QApplication::activePopupWidget() && drain(w));
        if (!early) {
            CHECK(commands.isEmpty() && boards.size()==1 && nets.size()==1 && edit.revision()==2);
            CHECK(edit.original() && edit.original()->filePath==QDir::fromNativeSeparators(input) && browser->mapping().resolved==2);
            return frame("refused");
        }
        CHECK(commands.size()==1 && commands.first().first().toString()=="file.close" && boards.isEmpty() && nets.isEmpty());
        CHECK(edit.revision()==2 && !edit.document() && !browser->netlist() && frame("empty"));
        w.requestOpenFile(QFileInfo("B.PCB").absoluteFilePath());
        CHECK(drain(w) && edit.revision()==3 && boards.size()==1 && nets.isEmpty() && !browser->netlist());
        CHECK(edit.original() && edit.original()->filePath==QFileInfo("B.PCB").absoluteFilePath());
        return frame("successor");
    }

    bool stacked() {
        // 先在完整布局中取消排队请求。只在空板上整理停靠窗，不占用关板动作的时限。
        QueueGate gate;
        QSignalSpy nets(browser,&NetlistBrowser::netlistLoaded);
        CHECK(gate.block());
        const auto path=QFileInfo("B.PCB").absoluteFilePath();
        w.requestOpenFileWithNetlist(path,QFileInfo("A.NET").absoluteFilePath());
        auto* menu=w.findChild<QMenu*>("menu.F");
        CHECK(menu && expose() && key(&w,Qt::Key_F));
        const auto start=tick();
        const auto loading=snapshot(w);
        const auto busy=loading["fields"].toObject();
        CHECK(ours(&w) && QApplication::activePopupWidget()==menu && QApplication::focusWidget()==canvas
            && busy.size()==10 && busy["status"].toObject()["name"].toString().startsWith("正在后台读取板图")
            && !action("file.open")->isEnabled() && !action("file.save_as")->isEnabled() && action("file.close")->isEnabled());
        note({{"phase","queued"},{"tree",loading}});
        CHECK(tick()-start<5000000);
        QTest::keyClick(menu->windowHandle(),Qt::Key_C);
        CHECK(commands.size()==1 && commands.first().first().toString()=="file.close" && !QApplication::activePopupWidget());
        CHECK(gate.finish() && drain(w) && !edit.document() && edit.revision()==2 && boards.isEmpty() && nets.isEmpty());
        auto* dock=w.findChild<QDockWidget*>("selectionDock");
        auto* layers=w.findChild<QDockWidget*>("layerDock");
        CHECK(layers && dock && w.dockWidgetArea(dock)==Qt::RightDockWidgetArea && dock->isVisible());
        auto rect=[](const QRect& r) { return QJsonArray{r.x(),r.y(),r.width(),r.height()}; };
        auto bounds=[](QWidget* v) { return QRect(v->mapToGlobal(QPoint()),v->size()); };
        QTest::qWait(55);
        // 只拖现有图元属性窗的标题栏；不调用 splitDockWidget、resizeDocks 或更改布局选项。
        const QPoint from=dock->mapTo(&w,QPoint(dock->width()/3,dock->widget()->y()/2));
        const QPoint to=layers->mapTo(&w,QPoint(layers->width()/2,5));
        CHECK(w.childAt(from)==dock && w.childAt(to)==layers && !QApplication::activePopupWidget());
        CHECK(frame("empty",{{"from",QJsonArray{from.x(),from.y()}},{"to",QJsonArray{to.x(),to.y()}},
                             {"selection",rect(bounds(dock))},{"layers",rect(bounds(layers))}}));
        CHECK(ours(&w));
        QTest::mousePress(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,from);
        QTest::mouseMove(w.windowHandle(),from-QPoint(32,0));
        QTest::mouseMove(w.windowHandle(),to);
        QTest::mouseRelease(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,to);
        QTest::qWait(350);
        note({{"phase","drop"},{"area",int(w.dockWidgetArea(dock))},{"floating",dock->isFloating()},
              {"selection",rect(bounds(dock))},{"layers",rect(bounds(layers))},{"ours",ours(&w)}});
        CHECK(ours(&w) && !dock->isFloating() && w.dockWidgetArea(dock)==Qt::LeftDockWidgetArea
              && bounds(dock).bottom()<bounds(layers).top() && bounds(&w).contains(bounds(dock)));
        QTabBar* bar=nullptr;
        for (auto* b:w.findChildren<QTabBar*>()) if (b->isVisible() && b->count()==3 && b->tabText(2)==browser->windowTitle()) {
            CHECK(!bar);bar=b;
        }
        CHECK(bar && bar->currentIndex()==0 && bar->tabText(0)==layers->windowTitle()
              && bar->tabText(1)=="元件检索与定位（只读）" && bar->tabAt(bar->tabRect(2).center())==2);
        // 拖动标题栏会改变焦点。固定点击空画布一次，不强制激活或依赖旧焦点。
        CHECK(frame("docked") && !edit.document() && click(&w,canvas,canvas->rect().center()));
        QTest::qWait(65);
        auto* current=QApplication::focusWidget();
        note({{"phase","canvas"},{"active",w.isActiveWindow()},{"main",QApplication::activeWindow()==&w},
              {"focus",current?current->objectName():QStringLiteral("无焦点")},{"selected",bool(canvas->selection())}});
        CHECK(ours(&w) && w.isActiveWindow() && current==canvas && !canvas->selection());
        CHECK(click(&w,bar,bar->tabRect(2).center()));
        auto inspect=[&](const QString& stage,bool loaded) {
            QTest::qWait(75);
            const auto before=snapshot(w);
            QTest::qWait(75);
            const auto after=snapshot(w);
            note({{"phase",stage+"-stable"},{"tree",after},{"stable",before==after},
                  {"focus",QApplication::focusWidget()?QApplication::focusWidget()->objectName():QString()},
                  {"index",bar->currentIndex()},{"boards",qint64(boards.size())},{"nets",qint64(nets.size())}});
            CHECK(!before.isEmpty() && before==after && browser->isVisible() && bar->currentIndex()==2);
            CHECK(!browser->netlist() && !edit.dirty() && !edit.canUndo() && !edit.canRedo());
            CHECK(QApplication::focusWidget()==canvas && nets.isEmpty() && boards.size()==int(loaded));
            CHECK(key(&w,Qt::Key_F) && QApplication::activePopupWidget()==menu && menu->isVisible());
            const auto at=tick();
            const auto tree=snapshot(w);
            const auto fields=tree["fields"].toObject();
            const QRect popup=menu->frameGeometry();
            CHECK(ours(&w) && fields.size()==10 && bounds(&w).contains(popup) && !popup.intersects(bounds(info))
                && fields["netlistSource"].toObject()["value"]=="尚无网络来源"
                && fields["netlistStatus"].toObject()["name"].toString().startsWith("尚无网表。")
                && action("file.open")->isEnabled() && action("file.close")->isEnabled()==loaded
                && action("file.save_as")->isEnabled()==loaded && edit.revision()==(loaded?3:2));
            QJsonArray tabs;
            auto* iface=QAccessible::queryAccessibleInterface(bar);
            CHECK(iface && bar->count()==3 && bounds(&w).contains(bounds(bar)));
            for (int i=0;i<3;++i) {
                const auto box=bar->tabRect(i);
                const auto name=bar->tabText(i);
                const int need=bar->fontMetrics().horizontalAdvance(name);
                auto* node=iface->child(i);
                CHECK(node && node->role()==QAccessible::PageTab && node->text(QAccessible::Name)==name
                    && node->state().selected==(i==2) && bar->rect().contains(box) && box.width()>=need
                    && bar->tabAt(box.center())==i && w.childAt(bar->mapTo(&w,box.center()))==bar);
                for (auto* button:bar->findChildren<QToolButton*>()) CHECK(!button->isVisible());
                tabs.append(QJsonObject{{"name",name},{"width",box.width()},{"text",need},{"selected",i==2}});
            }
            int gap=w.height();
            for (auto name:{"netlistOpen","netlistClear","netlistSource","netlistStatus"}) {
                auto* child=browser->findChild<QWidget*>(name);
                CHECK(child && child->isVisible() && QRegion(child->rect()).subtracted(child->visibleRegion()).isEmpty());
                const auto box=bounds(child);
                CHECK(bounds(browser).contains(box) && !popup.intersects(box) && fields[name].toObject()["rect"].toArray()==rect(box));
                gap=qMin(gap,box.top()-popup.bottom()-1);
            }
            CHECK(gap>0 && !popup.intersects(bounds(bar)) && bounds(dock).bottom()<bounds(browser).top());
            note({{"phase",stage},{"tree",tree},{"menu",rect(popup)},{"dock",rect(bounds(browser))},
                  {"bar",rect(bounds(bar))},{"tabs",tabs},{"gap",gap},{"revision",qint64(edit.revision())}});
            CHECK(ours(&w) && menu==QApplication::activePopupWidget() && QApplication::focusWidget()==canvas
                  && tick()-at<5000000);
            QTest::keyClick(menu->windowHandle(),Qt::Key_Escape);
            QTest::qWait(75);
            CHECK(!QApplication::activePopupWidget() && QApplication::focusWidget()==canvas && commands.size()==1);
            return frame(stage+"-dismissed");
        };
        CHECK(inspect("pre-b",false));
        w.requestOpenFile(path);
        CHECK(drain(w) && edit.original() && edit.original()->filePath==path);
        return inspect("post-b",true);
    }

    bool tabs() {
        CHECK(expose());
        QTabBar* bar=nullptr;
        int index=-1;
        for (auto* candidate:w.findChildren<QTabBar*>()) for (int i=0;i<candidate->count();++i)
            if (candidate->isVisible() && candidate->tabText(i)==browser->windowTitle()) {
                CHECK(!bar);bar=candidate;index=i;
            }
        CHECK(bar && click(&w,bar,bar->tabRect(index).center()));
        QTest::qWait(60);
        auto inspect=[&](const QString& stage) {
            QJsonArray labels;
            auto* iface=QAccessible::queryAccessibleInterface(bar);
            CHECK(iface && bar->currentIndex()==index && bar->count()==3);
            bool whole=true;
            for (int i=0;i<bar->count();++i) {
                const auto box=bar->tabRect(i);
                const auto name=bar->tabText(i);
                const int need=bar->fontMetrics().horizontalAdvance(name);
                auto* node=iface->child(i);
                CHECK(node && node->role()==QAccessible::PageTab && node->text(QAccessible::Name)==name);
                CHECK(node->state().selected==(i==index));
                bool clipped=!bar->rect().contains(box) || box.width()<need;
                for (auto* button:bar->findChildren<QToolButton*>()) if (button->isVisible() && box.intersects(button->geometry())) clipped=true;
                labels.append(QJsonObject{{"name",name},{"width",box.width()},{"text",need},{"clipped",clipped}});
                whole &= !clipped;
            }
            CHECK(key(&w,Qt::Key_F));
            auto* menu=w.findChild<QMenu*>("menu.F");
            CHECK(menu && QApplication::activePopupWidget()==menu);
            QJsonArray overlaps;
            for (auto name:{"netlistOpen","netlistClear","netlistSource","netlistStatus"}) {
                auto* child=browser->findChild<QWidget*>(name);
                CHECK(child && child->isVisible() && child->visibleRegion().contains(child->rect()));
                if (menu->frameGeometry().intersects(QRect(child->mapToGlobal(QPoint()),child->size()))) overlaps.append(name);
            }
            note({{"phase",stage},{"width",browser->width()},{"tabs",labels},{"overlap",overlaps},{"whole",whole}});
            QTest::keyClick(menu->windowHandle(),Qt::Key_Escape);
            QTest::qWait(30);
            CHECK(!QApplication::activePopupWidget() && QApplication::focusWidget()==canvas);
            return capture(&w,stage+"-dismissed");
        };
        CHECK(inspect("normal"));
        const auto x=(browser->geometry().right()+canvas->geometry().left())/2;
        const QPoint from(x,browser->geometry().center().y()),to=from-QPoint(150,0);
        CHECK(!w.childAt(from) && ours(&w));
        QTest::mousePress(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,from);
        QTest::mouseMove(w.windowHandle(),to);
        QTest::mouseRelease(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,to);
        QTest::qWait(75);
        return inspect("narrow");
    }
};

bool run(const QString& mode,const QString& path) {
    Scene scene;
    bool ok=false;
#ifdef PT_COLD_UIA
    if (mode=="uia-main" || mode=="uia-dirty" || mode=="uia-tab") ok=scene.observeQt(mode!="uia-main",mode=="uia-tab");
    else if (mode=="uia-read-help-wide" || mode=="uia-read-help-narrow" || mode=="uia-read-help-large"
             || mode=="uia-read-board" || mode=="uia-read-swap" || mode=="uia-read-clear"
             || mode=="uia-read-lib" || mode=="uia-read-libclear") ok=scene.observeQt(false,false,{},mode);
    else if (mode=="uia-canvas-board" || mode=="uia-canvas-swap" || mode=="uia-canvas-clear"
             || mode=="uia-canvas-lib" || mode=="uia-canvas-libclear") ok=scene.observeQt(false,false,{},mode);
    else if (mode=="uia-state-empty" || mode=="uia-state-loaded" || mode=="uia-state-retained"
             || mode=="uia-state-cleared" || mode=="uia-state-narrow") ok=scene.observeQt(false,false,{},mode);
    else if (mode=="uia-bound" || mode=="uia-cycle" || mode=="uia-stale" || mode=="uia-abort")
        ok=scene.observeQt(true,false,mode);
    else if (mode=="native-uia-net" || mode=="native-net-bound" || mode=="native-net-focus"
             || mode=="native-net-path" || mode=="native-net-stale" || mode=="native-net-watch"
             || mode=="native-net-refocus" || mode=="native-net-revert" || mode=="native-net-abort"
             || mode=="native-loss-empty" || mode=="native-loss-error" || mode=="native-loss-timeout"
             || mode=="native-loss-settle") ok=scene.observeFile();
#elif defined(PT_NET_SELECTION)
    if (mode=="native-select-first" || mode=="native-select-replace" || mode=="native-select-invalid" || mode=="native-select-switch"
        || mode=="native-layout-wide-short" || mode=="native-layout-wide-long"
        || mode=="native-layout-narrow-short" || mode=="native-layout-narrow-long")
        ok=scene.selectFile(mode);
#elif defined(PT_WORKER_WINDOW)
    if (mode=="net-control" || mode=="net-delete" || mode=="copper-control" || mode=="copper-delete")
        ok=scene.workerWindow(mode);
#else
    if (mode=="extreme") ok=scene.extreme();
    else if (mode=="placement") ok=scene.placement();
    else if (mode=="notice-wide" || mode=="notice-narrow") ok=scene.noticeWindows(mode=="notice-narrow");
    else if (mode=="edges") ok=scene.focusEdges();
    else if (mode=="session-allow" || mode=="session-cancel") ok=scene.session(mode=="session-allow");
#ifdef PT_OFFLINE_SESSION
    else if (mode=="session-dirty" || mode=="session-clean") ok=scene.noninteractive(mode=="session-dirty");
#endif
    else if (mode=="early" || mode=="late") ok=scene.cancelWindow(mode=="early",path);
    else if (mode=="tabs") ok=scene.tabs();
    else if (mode=="stacked") ok=scene.stacked();
    else if (mode=="lib-choose" || mode=="native-lib" || mode=="native-lib-open") ok=scene.libraryDialog(mode);
    else if (mode=="switch-params" || mode=="switch-preview") ok=scene.switchBoard(mode=="switch-params");
    else if (mode=="native-cancel" || mode=="native-replace") ok=scene.nativeSave(mode=="native-replace");
#endif
    CHECK(ok && !scene.edit.dirty() && !QApplication::activeModalWidget() && !QApplication::activePopupWidget());
    CHECK(drain(scene.w) && scene.w.close());
    return true;
}
}

#ifdef PT_WORKER_WINDOW
void priority::event(const char* name,qint64 value) {
    note({{"phase",QString::fromLatin1(name)},{"value",value}});
}
#endif

int main(int argc,char** argv) {
    if (argc!=4) return 2;
    live=qgetenv("QT_QPA_PLATFORM")=="windows";
    if (!live && qgetenv("QT_QPA_PLATFORM")!="offscreen") return 3;
#ifdef PT_OFFLINE_SESSION
    if (live || (QByteArray(argv[1])!="session-dirty" && QByteArray(argv[1])!="session-clean")) return 3;
#endif
    const auto parent=GetStdHandle(STD_INPUT_HANDLE);
    DWORD server=0,read=0;
    char data[192]{};
    if (!GetNamedPipeServerProcessId(parent,&server) || !ReadFile(parent,data,sizeof(data),&read,nullptr) || read>=sizeof(data)) return 4;
    const auto parts=QByteArray(data,int(read)).split(':');
    if (parts.size()!=8 || parts[0]!=argv[1] || parts[1].toUInt()!=server || parts[2].toUInt()!=GetCurrentProcessId()
        || parts[3]!=argv[2] || parts[3].size()!=32 || QDir::current().dirName()!=QString::fromLatin1(parts[0])) return 5;
    auto holder=HANDLE(quintptr(parts[5].toULongLong()));
    FILETIME created{},end{},kernel{},user{};
    if (!holder || GetProcessId(holder)!=server || !GetProcessTimes(holder,&created,&end,&kernel,&user)
        || ((quint64(created.dwHighDateTime)<<32)|created.dwLowDateTime)!=parts[6].toULongLong()
        || WaitForSingleObject(holder,0)!=WAIT_TIMEOUT || tick()<parts[7].toLongLong()
        || tick()-parts[7].toLongLong()>=20000000 || !CloseHandle(holder)) return 5;
    stamp=parts[4].toUInt();
    LASTINPUTINFO initial{sizeof(initial)};
    if (live && (!stamp || !GetLastInputInfo(&initial) || initial.dwTime!=stamp || GetTickCount()-stamp<15000)) return 6;
    std::unique_ptr<pt::test::FileDialogTestEnvironment> env;
    std::unique_ptr<pt::test::TestRegistry> registry;
    std::unique_ptr<QApplication> app;
    const bool native=QByteArray(argv[1]).startsWith("native-");
    if (native) {
        registry=std::make_unique<pt::test::TestRegistry>();
        if (!live || !registry->initialize()) return 7;
        app=std::make_unique<QApplication>(argc,argv);
    } else {
        env=std::make_unique<pt::test::FileDialogTestEnvironment>();
        if (!env->initialize(argc,argv)) return 7;
    }
    if (QApplication::platformName()!=QString::fromLatin1(qgetenv("QT_QPA_PLATFORM"))) return 7;
    journal.setFileName("events.jsonl");
    if (!journal.open(QIODevice::WriteOnly|QIODevice::NewOnly)) return 8;
    qInstallMessageHandler(message);
    const auto args=QCoreApplication::arguments();
    note({{"mode",args[1]},{"run",args[2]},{"platform",QApplication::platformName()},{"qt",qVersion()}});
    QTimer guard;
    guard.setInterval(40);
    QObject::connect(&guard,&QTimer::timeout,[] {
        auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        static qint64 since=0;
        if (!modal) since=0;
        else if (!since) since=tick();
        else if (tick()-since>4000000) {note({{"超时",modal->objectName()}});modal->reject();}
    });
#ifdef PT_COLD_UIA
    if (!live) return 3;
    // 保留 GUI 事件循环；本组外部观察期间不使用其它用例的短模态守卫。
    QTimer::singleShot(7600,[]{
        if (auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            note({{"超时",modal->objectName()}});modal->reject();
        }
    });
#else
    if (!native) guard.start();
#endif
    bool ok=run(args[1],args[3]);
    note({{"closed",ok}});
    qInstallMessageHandler(nullptr);
    return ok?0:9;
}
