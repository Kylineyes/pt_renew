#pragma once
// 仅供两个离屏探针共用：限时排队、小输入及同窗无障碍读取。
#include "FileDialogTestEnvironment.h"
#include "ui/BoardCanvas.h"
#include "ui/MainWindow.h"
#include "ui/NetlistBrowser.h"

#include <QAccessible>
#include <QAction>
#include <QFile>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSemaphore>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTabBar>
#include <QThreadPool>
#include <QtTest/QTest>
#include <cstdio>

namespace {
// 只控制本测试进程的线程池。释放后先等后台任务结束，不抽取 GUI 队列。
class QueueGate {
    struct State { QSemaphore entered, release, expired; };
    const std::shared_ptr<State> state = std::make_shared<State>();
    QThreadPool* const pool = QThreadPool::globalInstance();
    const int previous = pool->maxThreadCount();
public:
    bool block() {
        pool->setMaxThreadCount(1);
        pool->start([s=state] {
            s->entered.release();
            if (!s->release.tryAcquire(1, 10000)) s->expired.release();
        });
        return state->entered.tryAcquire(1, 3000);
    }
    bool finish() {
        state->release.release();
        return pool->waitForDone(3000) && !state->expired.available();
    }
    ~QueueGate() {
        state->release.release();
        pool->waitForDone(3000);
        pool->setMaxThreadCount(previous);
    }
};

// 仅从该主窗无障碍根向下取值。未枚举到的对象不通过 findChild 补值。
// 未选中的停靠页可能坐标在主窗以外，不能只看 invisible 位。
QJsonObject snapshot(pt::MainWindow& window) {
    auto* root=QAccessible::queryAccessibleInterface(&window);
    if (!root || !root->isValid()) return {};
    const auto bounds=root->rect();
    QJsonObject fields;
    int count=0;
    auto walk=[&](auto&& visit, QAccessibleInterface* item, int depth)->bool {
        if (!item || !item->isValid() || depth>24 || ++count>1024) return false;
        auto* obj=item->object();
        QString key=obj ? obj->objectName() : QString();
        if (item==root) key="mainWindow";
        if (item->role()==QAccessible::StatusBar) key="status";
        if (key=="mainWindow" || key=="status" || key=="fileInfoText" || key=="netlistStatus"
            || key=="netlistSource" || key=="netlistOpen" || key=="netlistClear"
            || key=="file.open" || key=="file.save_as" || key=="file.close") {
            if (fields.contains(key)) {
                std::fprintf(stderr,"重复字段：%s，角色 %d\n",qPrintable(key),int(item->role()));
                return false;
            }
            const auto state=item->state();
            QJsonObject node{{"role",int(item->role())},{"name",item->text(QAccessible::Name)},
                {"enabled",!state.disabled},{"visible",!state.invisible && !state.offscreen && bounds.intersects(item->rect())}};
            const auto box=item->rect();
            node["rect"]=QJsonArray{box.x(),box.y(),box.width(),box.height()};
            if (key=="fileInfoText") {
                auto* text=item->textInterface();
                if (!text) return false;
                node["text"]=text->text(0,text->characterCount());
            }
            if (key=="netlistSource") node["value"]=item->text(QAccessible::Value);
            fields[key]=node;
        }
        // 只采面板和菜单；组合框只读当前值，不枚举折叠选项或动态列表行。
        if (item->role()==QAccessible::ComboBox || item->role()==QAccessible::List) return true;
        for (int i=0;i<item->childCount();++i)
            if (!visit(visit,item->child(i),depth+1)) {
                std::fprintf(stderr,"遍历失败：%s，角色 %d，子项 %d，节点数 %d\n",
                             qPrintable(key),int(item->role()),i,count);
                return false;
            }
        return true;
    };
    if (!walk(walk,root,0)) return {};
    return {{"root",qint64(QAccessible::uniqueId(root))},{"pid",QCoreApplication::applicationPid()},
            {"count",count},{"fields",fields}};
}

bool create(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write(bytes)==bytes.size() && file.flush();
}

bool unchanged(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.readAll()==bytes;
}
}
