// 只验证离屏布局假设：先完成原框业务，证实工作副本保留后才首次显示诊断控制窗。
// 不含可见入口、现场令牌或外部动作。对话框和收尾按钮均由进程内自测驱动。
#include "CommitFixture.h"
#include "FinishControl.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include <QApplication>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>
#include <cstdio>
#include <cstdlib>

namespace {
void require(bool ok, const char* reason) {
    if (!ok) {
        std::fprintf(stderr, "离屏校验失败：%s\n", reason);
        std::exit(10);
    }
}

class Witness final : public QObject {
public:
    pt::MainWindow main;
    FinishControl panel;
    bool verified = false;
    int shown = 0, destroyed = 0, finishClicks = 0, closes = 0;
    QPointer<QMessageBox> current;

    bool eventFilter(QObject* obj, QEvent* event) override {
        if (event->type() == QEvent::Show) {
            if (obj == &panel.window) {
                require(verified && destroyed == 1 && ++panel.shows == 1, "控制窗提前或重复显示");
            } else if (obj == &main) {
                require(++panel.mainShows == 1, "主窗重显");
            } else if (auto* box = qobject_cast<QMessageBox*>(obj)) {
                require(!current && box->parentWidget() == &main && box->objectName() == "discardChangesDialog" &&
                        shown == destroyed && ++shown <= 2, "确认框重入、归属错误或重复");
                current = box;
                connect(box, &QObject::destroyed, this, [this] { ++destroyed; });
            }
        }
        if (obj == &main && event->type() == QEvent::Close)
            require(verified && finishClicks == 1 && ++closes == 1, "非按钮触发的关窗");
        return false;
    }

    void answer(bool first, bool cancel, const QString& path) {
        auto* box = current.data();
        require(box && box == QApplication::activeModalWidget() && box->isVisible() &&
                shown == (first ? 1 : 2) && panel.window.isVisible() != first &&
                box->defaultButton() && box->defaultButton() == box->escapeButton() &&
                box->defaultButton()->text() == QStringLiteral("取消"), "原确认框与默认取消不符");
        if (first) {
            require(!main.inspectFile(path) && current == box && box == QApplication::activeModalWidget() &&
                    shown == 1 && !panel.window.isVisible(), "首框内重读未拒绝或控制窗提前显示");
        }
        const auto role = cancel ? QMessageBox::RejectRole : QMessageBox::DestructiveRole;
        for (auto* button : box->buttons()) {
            if (box->buttonRole(button) == role && button->isEnabled()) {
                button->click();
                return;
            }
        }
        require(false, "缺预期按钮");
    }
};
} // namespace

int main(int argc, char** argv) {
    if (argc != 2 || qgetenv("QT_QPA_PLATFORM") != "offscreen") return 2;
    const QByteArray mode(argv[1]);
    if (mode != "normal" && mode != "cancel-exit" && mode != "early-show" && mode != "early-close") return 2;
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    if (app.platformName() != "offscreen" || QByteArray(qVersion()) != "6.12.0" || !fixture()) return 3;
    app.setQuitOnLastWindowClosed(false);
    Witness witness;
    auto& w = witness.main;
    auto& panel = witness.panel;
    app.installEventFilter(&witness);
    QTimer::singleShot(8000, &app, [] { require(false, "事件循环超时"); });
    const auto path = QFileInfo("A.PCB").absoluteFilePath();
    w.show();
    require(w.inspectFile(path), "载入失败");
    auto* canvas = w.findChild<pt::BoardCanvas*>("boardCanvas");
    const auto& edit = w.editSession();
    const auto original = edit.original(), before = edit.document();
    require(original && before && edit.revision() == 2 && !edit.dirty() && canvas &&
            canvas->focusPrimitive({pt::PrimitiveKind::Track, 1}) && w.moveSelectedTrack({20,15}), "位移失败");
    const auto moved = edit.document();
    const auto retained = [&] {
        return moved && moved != before && moved != original && edit.original() == original && edit.document() == moved &&
            canvas->document() == moved.get() && movedOnce(*before,*moved) && edit.dirty() && edit.revision() == 3 &&
            edit.canUndo() && !edit.canRedo() && !canvas->selection() && !QApplication::activeModalWidget() &&
            w.findChildren<QFutureWatcherBase*>().isEmpty() && !QThreadPool::globalInstance()->activeThreadCount() && fixture();
    };
    const auto focused = [&] {
        return panel.initialShowsComplete() && panel.window.isActiveWindow() && panel.window.isVisible() &&
            w.isVisible() && panel.finish == QApplication::focusWidget() && panel.finish->isEnabled() &&
            !panel.proceed->isEnabled();
    };
    QObject::connect(panel.finish, &QPushButton::clicked, &app, [&] {
        require(witness.verified && retained() && focused() && ++witness.finishClicks == 1, "收尾状态不符");
        QTimer::singleShot(0, &app, [&] {
            require(retained() && focused(), "关窗前状态改变");
            QTimer::singleShot(50, &app, [&] { witness.answer(false,mode == "cancel-exit",path); });
            const bool closed = w.close();
            require(closed == (mode == "normal") && w.isVisible() != closed && witness.shown == 2 &&
                    witness.destroyed == 2 && witness.closes == 1 && panel.window.isVisible() && retained(), "退场后验不符");
            if (closed) require(panel.window.close() && !panel.window.isVisible(), "控制窗未正常关闭");
            std::puts(closed ? "第二框放弃，先关主窗再关控制窗" : "第二框取消，主窗和控制窗均保留，不再关闭");
            // quit() 会向尚未关闭的窗口再发 Close；取消反例只退出事件循环，不重试关闭。
            QTimer::singleShot(250, &app, [&,closed] {
                require(witness.closes == 1 && witness.finishClicks == 1 && witness.shown == 2 &&
                        w.isVisible() != closed && panel.window.isVisible() != closed && retained(),
                        "观察期内重复收尾或窗口、文档状态变化");
                app.exit(0);
            });
        });
    });
    QTimer::singleShot(50, &app, [&] {
        require(retained() && !panel.window.isVisible() && !panel.shows, "初始状态不符");
        if (mode == "early-show") panel.window.show();
        if (mode == "early-close") w.close();
        QTimer::singleShot(50, &app, [&] { witness.answer(true,false,path); });
        require(!w.inspectFile(path) && retained() && witness.destroyed == 1 && !witness.current && !panel.shows,
                "首框销毁或业务后验失败");
        std::puts("首框销毁，A 修订 3、几何及撤销历史保留，控制窗尚未显示");
        witness.verified = true;
        panel.window.show();
        QTimer::singleShot(100, &app, [&] {
            require(focused() && retained(), "首次显示未自然取得正常收尾焦点");
            std::puts("首次显示自然聚焦正常收尾");
            panel.finish->click();
        });
    });
    const int code = app.exec();
    app.removeEventFilter(&witness);
    return code == 0 && witness.finishClicks == 1 && witness.destroyed == 2 ? 0 : 10;
}
