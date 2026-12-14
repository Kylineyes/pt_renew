// 独立校准器。绝不在进程内选择、置前或发输入。只有外部一次正常点击才能通过可见分支。
#include "FileDialogTestEnvironment.h"
#include "geometry/BoardGeometry.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include <QAction>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QTimer>
#include <QWindow>
#include <cmath>

namespace {
// 对照提供方的窗口相对计算；真实命中另用产品自身的反变换与空间索引复核。
QPoint midpoint(QSize size) {
    const double scale = qMin((size.width()-80)/911., (size.height()-100)/535.);
    return {int(std::nearbyint((size.width()-1)/2 + 299.5*scale)),
            int(std::nearbyint((size.height()-1)/2 + 162.5*scale))};
}

const pt::PrimitiveId target{pt::PrimitiveKind::Track,1};

bool exact(pt::BoardCanvas &canvas, const pt::BoardHitTester &tester) {
    if (canvas.width()<360 || canvas.height()<280 || canvas.zoom()!=1 ||
        canvas.measurementMode() || canvas.trackPlacementMode() || !canvas.layerVisible(6)) return false;
    QSet<int> layers;
    for (int i=1; i<=13; ++i) if (canvas.layerVisible(i)) layers.insert(i);
    const auto p = midpoint(canvas.size());
    const auto delta = canvas.boardToScreen({750,100})-p;
    if (qAbs(delta.x())>0.500001 || qAbs(delta.y())>0.500001) return false;
    const auto scale = canvas.boardToScreen({1,0}).x()-canvas.boardToScreen({0,0}).x();
    for (int x=-1; x<=1; ++x) for (int y=-1; y<=1; ++y) {
        auto hits = tester.hitTest(canvas.screenToBoard(p+QPoint(x,y)),6./scale,layers);
        if (hits.size()!=1 || !(hits.front()==target)) return false;
    }
    return true;
}

struct InputAudit : QObject {
    pt::BoardCanvas *canvas = nullptr;
    int downs = 0, ups = 0;
    bool invalid = false;
    bool eventFilter(QObject *obj, QEvent *event) override {
        switch (event->type()) {
        case QEvent::KeyPress: case QEvent::Wheel: case QEvent::MouseButtonDblClick:
            invalid = true; break;
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: {
            auto *mouse = static_cast<QMouseEvent*>(event);
            const bool down = event->type()==QEvent::MouseButtonPress;
            if (obj!=canvas || mouse->button()!=Qt::LeftButton || mouse->modifiers()!=Qt::NoModifier ||
                mouse->position().toPoint()!=midpoint(canvas->size()) || !event->spontaneous() ||
                (down ? ++downs!=1 || ups : downs!=1 || ++ups!=1)) invalid = true;
            break;
        }
        default: break;
        }
        return false;
    }
};
}

int main(int argc,char **argv) {
    pt::test::FileDialogTestEnvironment env;
    if (!env.initialize(argc,argv) || argc!=2 || QByteArray(qVersion())!="6.12.0") return 1;
    const bool dry = QApplication::platformName()=="offscreen";
    if ((!dry && QApplication::platformName()!="windows") ||
        QCoreApplication::arguments()[1]!=(dry?"--geometry-only":"--external-selection")) return 2;
    QFile file("A.PCB"), log("selection.jsonl");
    if (!file.open(QIODevice::ReadOnly) || file.size()!=207 ||
        QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256).toHex()!=
        "92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd" ||
        !log.open(QIODevice::WriteOnly|QIODevice::NewOnly)) return 3;
    file.close();
    pt::MainWindow window;
    auto c=window.findChild<pt::BoardCanvas*>("boardCanvas");
    auto move=window.findChild<QAction*>("move.track");
    auto text=window.findChild<QPlainTextEdit*>("selectionText");
    if (!c || !move || !text) return 4;
    int loads=0, changes=0, commands=0;
    QObject::connect(&window,&pt::MainWindow::boardLoadFinished,&window,[&](bool ok){loads+=ok?1:100;});
    QObject::connect(&window,&pt::MainWindow::commandInvoked,&window,[&]{++commands;});
    window.show();
    window.requestOpenFile(QFileInfo(file).absoluteFilePath());
    QElapsedTimer clock; clock.start();
    while (!loads && clock.elapsed()<3500) QApplication::processEvents(QEventLoop::WaitForMoreEvents,15);
    QApplication::processEvents();
    const auto &session=window.editSession();
    auto doc=session.document();
    const auto revision=session.revision();
    if (loads!=1 || !doc || c->document()!=doc.get() || c->selection() || move->isEnabled() ||
        session.dirty() || session.canUndo() || !session.editable(target,revision)) return 5;
    pt::BoardHitTester tester; tester.setDocument(doc);
    const auto write=[&](QJsonObject row){
        auto data=QJsonDocument(row).toJson(QJsonDocument::Compact)+'\n';
        return log.write(data)==data.size() && log.flush();
    };
    if (dry) {
        pt::BoardCanvas sample;
        sample.setDocument(doc);
        for (int w:{360,361,741,742,743,1280,1920}) for (int h:{280,281,580,795,796,797,1080}) {
            sample.resize(w,h);
            auto p=midpoint(sample.size());
            if (!exact(sample,tester) || sample.selection() ||
                !write({{"w",w},{"h",h},{"x",p.x()},{"y",p.y()}})) return 6;
        }
        sample.zoomIn(); if (exact(sample,tester)) return 7;
        sample.resetView(); sample.centerOn({750,100}); if (exact(sample,tester)) return 8;
        sample.resetView(); sample.setLayerVisible(6,false); if (exact(sample,tester)) return 9;
        return 0;
    }
    if (window.devicePixelRatioF()!=1 || !exact(*c,tester)) return 10;
    InputAudit audit; audit.canvas=c;
    // 只记实际画布收到的事件，不把 QWindow 转发及 QWidget 父级传播计为重复点击。
    c->installEventFilter(&audit);
    QObject::connect(c,&pt::BoardCanvas::selectionChanged,&audit,[&]{++changes;});
    const auto canvasRect=QRect(c->mapToGlobal(QPoint()),c->size());
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,&window,[&]{
        const bool selected=c->selection()==target && c->overlapCount()==1 && move->isEnabled();
        const bool valid=!audit.invalid && !commands && changes<=1 && loads==1 && doc==session.document() &&
            session.revision()==revision && !session.dirty() && !session.canUndo() && c->document()==doc.get() &&
            !QApplication::activeModalWidget() && !QApplication::activePopupWidget() && exact(*c,tester) &&
            canvasRect==QRect(c->mapToGlobal(QPoint()),c->size());
        if (!write({{"ms",int(clock.elapsed())},{"pid",int(qApp->applicationPid())},
                    {"hwnd",QString::number(window.winId())},{"x",canvasRect.x()},{"y",canvasRect.y()},
                    {"w",c->width()},{"h",c->height()},{"revision",QString::number(revision)},
                    {"focus",QApplication::focusWidget()==c},{"active",window.isActiveWindow()},
                    {"front",GetForegroundWindow()==reinterpret_cast<HWND>(window.winId())},
                    {"threadFocus",GetFocus()==reinterpret_cast<HWND>(window.winId())},
                    {"downs",audit.downs},{"ups",audit.ups},{"changes",changes},{"valid",valid},
                    {"selected",selected},{"panel",text->toPlainText()}}) || !valid) qApp->exit(11);
        else if (clock.elapsed()>=30000) qApp->exit(selected && changes==1 && audit.ups==1 &&
            window.isActiveWindow() && QApplication::focusWidget()==c ? 0 : 12);
    });
    qApp->setQuitOnLastWindowClosed(false);
    timer.start(40);
    return qApp->exec();
}
