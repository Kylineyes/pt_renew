// 只采集本进程的输入路由和就绪快照。禁止调用任何输入、激活或代答 API。
#include <QApplication>
#include <qt_windows.h>
#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "geometry/BoardGeometry.h"
#include <QAction>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QWindow>
#include <QFile>
#include <cstdlib>
#include <cmath>

int runExternalH2Core(qint64 start);
bool isH2Qualification() { return false; }

namespace {
using J=QJsonObject;
using S=QString;
const pt::PrimitiveId target{pt::PrimitiveKind::Track,1};
S handle(QWidget* w) { return S::number(w ? quintptr(w->internalWinId()) : 0); }
S native(HWND hwnd) { return S::number(quintptr(hwnd)); }
void insist(bool ok) { if (!ok) std::_Exit(14); }
qint64 tick() {
    LARGE_INTEGER t{};
    insist(QueryPerformanceCounter(&t) && t.QuadPart>0);
    return t.QuadPart;
}

class Pulse final : public QObject {
    QFile file{"pulse.jsonl"};
    QPointer<pt::MainWindow> w;
    QPointer<pt::BoardCanvas> canvas;
    QPointer<QWidget> panel;
    QTimer timer;
    pt::BoardHitTester tester;
    int sequence=0, changes=0, keys=0, mouse=0;
    bool bound=false;
    QPoint midpoint() const {
        const auto size=canvas->size();
        const auto scale=qMin((size.width()-80)/911.,(size.height()-100)/535.);
        return {int(std::nearbyint((size.width()-1)/2+299.5*scale)),
                int(std::nearbyint((size.height()-1)/2+162.5*scale))};
    }
    bool uniquePoint() {
        if (!canvas || canvas->width()<360 || canvas->height()<280 || canvas->zoom()!=1 || !canvas->layerVisible(6)) return false;
        const auto p=midpoint();
        const auto delta=canvas->boardToScreen({750,100})-p;
        const auto scale=canvas->boardToScreen({1,0}).x()-canvas->boardToScreen({0,0}).x();
        if (!(scale>0) || qAbs(delta.x())>.500001 || qAbs(delta.y())>.500001) return false;
        QSet<int> layers;
        for (int i=1;i<=13;++i) if (canvas->layerVisible(i)) layers.insert(i);
        tester.setDocument(w->editSession().document());
        for (int x=-1;x<=1;++x) for (int y=-1;y<=1;++y) {
            const auto hits=tester.hitTest(canvas->screenToBoard(p+QPoint(x,y)),6./scale,layers);
            if (hits.size()!=1 || hits.front()!=target) return false;
        }
        return true;
    }
    void record(const char* kind,J data={}) {
        data["qpc"]=S::number(tick());
        data["seq"]=++sequence;
        data["kind"]=kind;
        data["thread"]=int(GetCurrentThreadId());
        data["pid"]=int(GetCurrentProcessId());
        data["keys"]=keys;
        data["mouse"]=mouse;
        data["changes"]=changes;
        data["main"]=handle(w);
        data["control"]=handle(panel);
        data["modal"]=handle(QApplication::activeModalWidget());
        data["popup"]=handle(QApplication::activePopupWidget());
        data["front"]=native(GetForegroundWindow());
        data["local"]=native(GetFocus());
        const auto line=QJsonDocument(data).toJson(QJsonDocument::Compact)+'\n';
        insist(sequence<=45'000 && file.write(line)==line.size() && file.flush());
    }
    void sample() {
        if (!w || !canvas || !w->isVisible()) return;
        const auto start=tick();
        const auto& s=w->editSession();
        auto* modal=QApplication::activeModalWidget();
        auto* popup=QApplication::activePopupWidget();
        auto* focus=QApplication::focusWidget();
        auto* button=qobject_cast<QPushButton*>(focus);
        auto* box=qobject_cast<QMessageBox*>(modal);
        auto* x=modal ? modal->findChild<QLineEdit*>("moveDeltaX") : nullptr;
        auto* y=modal ? modal->findChild<QLineEdit*>("moveDeltaY") : nullptr;
        auto* menu=w->findChild<QMenu*>("menu.M");
        auto* move=w->findChild<QAction*>("move.track");
        auto* info=w->findChild<QPlainTextEdit*>("selectionText");
        const auto origin=canvas->mapToGlobal(QPoint());
        const auto p=origin+midpoint();
        const bool selected=canvas->selection()==target;
        const bool initial=s.revision()==2 && !modal && !popup;
        record("sample",{{"begin",S::number(start)},{"revision",int(s.revision())},{"dirty",s.dirty()},
            {"undo",s.canUndo()},{"redo",s.canRedo()},{"selected",selected},{"empty",!canvas->selection()},
            {"overlap",int(canvas->overlapCount())},{"matches",canvas->document()==s.document().get()},
            {"pending",int(w->findChildren<QFutureWatcherBase*>().size())},{"dpi",w->devicePixelRatioF()},
            {"focus",focus==canvas ? "canvas" : x && focus==x ? "x" : y && focus==y ? "y" : "other"},
            {"button",button ? button->text() : S()},{"enabled",focus && focus->isEnabled() && focus->isVisible()},
            {"defaultCancel",box && button && box->defaultButton()==button && box->escapeButton()==button},
            {"dialog",modal ? modal->objectName() : S()},{"x",x ? x->text() : S()},{"y",y ? y->text() : S()},
            {"move",move && move->isEnabled()},{"menu",menu && popup==menu && menu->isVisible() && move && menu->actions().count(move)==1},
            {"unique",initial && uniquePoint()},{"left",origin.x()},{"top",origin.y()},{"width",canvas->width()},
            {"height",canvas->height()},{"px",p.x()},{"py",p.y()},{"selection",initial && info ? info->toPlainText() : S()}});
    }
    bool eventFilter(QObject* obj,QEvent* e) override {
        if (e->type()==QEvent::Show) {
            if (auto* main=qobject_cast<pt::MainWindow*>(obj)) {
                insist(!bound);
                bound=true;
                w=main;
                canvas=w->findChild<pt::BoardCanvas*>("boardCanvas");
                insist(canvas);
                connect(canvas,&pt::BoardCanvas::selectionChanged,this,[this] {
                    ++changes;
                    record("selection",{{"selected",canvas->selection()==target},{"empty",!canvas->selection()}});
                });
            }
            if (auto* widget=qobject_cast<QWidget*>(obj); widget && widget->objectName()=="finishControl") {
                insist(!panel);
                panel=widget;
            }
        }
        if (!w) return false;
        if (e->type()==QEvent::KeyPress || e->type()==QEvent::KeyRelease) {
            if (auto* win=qobject_cast<QWindow*>(obj)) {
                auto* k=static_cast<QKeyEvent*>(e);
                auto* menu=w->findChild<QMenu*>("menu.M");
                auto* dialog=QApplication::activeModalWidget();
                ++keys;
                record("key",{{"down",e->type()==QEvent::KeyPress},{"vk",int(k->nativeVirtualKey())},
                    {"key",k->key()},{"repeat",k->isAutoRepeat()},{"modifiers",int(k->modifiers())},
                    {"spontaneous",k->spontaneous()},{"route",win==w->windowHandle() ? "main" :
                        menu && win==menu->windowHandle() ? "menu" : dialog && win==dialog->windowHandle() ? "dialog" : "other"}});
            }
        } else if (e->type()==QEvent::MouseButtonPress || e->type()==QEvent::MouseButtonRelease) {
            if (obj==canvas) {
                auto* m=static_cast<QMouseEvent*>(e);
                ++mouse;
                record("mouse",{{"down",e->type()==QEvent::MouseButtonPress},{"button",int(m->button())},
                    {"buttons",int(m->buttons())},{"modifiers",int(m->modifiers())},{"source",int(m->source())},
                    {"spontaneous",m->spontaneous()},{"exact",m->position().toPoint()==midpoint() && uniquePoint()},
                    {"px",m->globalPosition().toPoint().x()},{"py",m->globalPosition().toPoint().y()}});
            } else if (qobject_cast<QWindow*>(obj) && mouse==2) record("unexpected-mouse");
        } else if (e->type()==QEvent::MouseButtonDblClick || e->type()==QEvent::Wheel ||
                   e->type()==QEvent::TouchBegin || e->type()==QEvent::TabletPress || e->type()==QEvent::Drop) {
            record("unexpected-input");
        }
        return false;
    }
public:
    Pulse() {
        insist(file.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        qApp->installEventFilter(this);
        connect(&timer,&QTimer::timeout,this,[this]{sample();});
        timer.start(40);
    }
    ~Pulse() override { qApp->removeEventFilter(this); }
};
}

int enterH2(int argc,char** argv,qint64 start) {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);
    Pulse witness;
    return runExternalH2Core(start);
}
