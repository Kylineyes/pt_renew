// 独立离屏测量：只链接共用观察对象，不链接正式入口、业务核心或持有者。
#include <QApplication>
#include <QAction>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>
#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include <cmath>
#include <cstdlib>

int enterH2(int argc,char** argv,qint64 start);

int runExternalH2Core(qint64 start) {
    if (start!=0 || QApplication::platformName()!="offscreen") return 2;
    pt::MainWindow w;
    w.show();
    if (!w.inspectFile(QFileInfo("A.PCB").absoluteFilePath())) return 3;
    auto* c=w.findChild<pt::BoardCanvas*>("boardCanvas");
    if (!c || w.editSession().revision()!=2) return 4;
    qApp->setQuitOnLastWindowClosed(false);
    QTimer timer;
    timer.setSingleShot(true);
    int step=0;
    QObject::connect(&timer,&QTimer::timeout,&w,[&] {
        auto* modal=QApplication::activeModalWidget();
        if (step>=3 && step<=7 && (!modal || modal->objectName()!="moveTrackDialog")) std::_Exit(5);
        timer.start(125);
        switch (step++) {
        case 0: {
            const auto size=c->size();
            const double scale=qMin((size.width()-80)/911.,(size.height()-100)/535.);
            const QPoint p(int(std::nearbyint((size.width()-1)/2+299.5*scale)),
                           int(std::nearbyint((size.height()-1)/2+162.5*scale)));
            QTest::mouseClick(w.windowHandle(),Qt::LeftButton,Qt::NoModifier,c->mapTo(&w,p));
            break;
        }
        case 1: QTest::keyClick(w.windowHandle(),Qt::Key_M); break;
        case 2: QTest::keyPress(w.windowHandle(),Qt::Key_T); break;
        case 3: QTest::keyRelease(modal->windowHandle(),Qt::Key_T); break;
        case 4: modal->findChild<QLineEdit*>("moveDeltaX")->setText("20"); break;
        case 5: QTest::keyClick(modal->windowHandle(),Qt::Key_Tab); break;
        case 6: modal->findChild<QLineEdit*>("moveDeltaY")->setText("15"); break;
        case 7: modal->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click(); break;
        default: qApp->exit(w.editSession().revision()==3 && w.editSession().canUndo() ? 0 : 6);
        }
    });
    QTimer::singleShot(6000,&w,[]{std::_Exit(7);});
    timer.start(125);
    return qApp->exec();
}

int main(int argc,char** argv) {
    if (argc!=1 || qgetenv("QT_QPA_PLATFORM")!="offscreen") return 2;
    return enterH2(argc,argv,0);
}
