#pragma once
// 本批的进程私有等待器。只改变等候管道数据的唤醒方式，不修改系统时钟粒度。
#include <QCoreApplication>
#include <QEvent>
#include <qt_windows.h>

namespace {
class TabWait final {
    HANDLE timer = nullptr;
    qint64 lastStart = 0, lastWake = 0, longest = 0;
    int count = 0;
#ifdef PT_TIMING_OFFLINE
    const bool control = qgetenv("PT_TIMING_WAIT")=="control";
#else
    static constexpr bool control = false;
#endif
public:
    TabWait() = default;
    TabWait(const TabWait&) = delete;
    TabWait& operator=(const TabWait&) = delete;
    ~TabWait() { if (timer) CloseHandle(timer); }

    static qint64 tick() {
        LARGE_INTEGER now{};
        return QueryPerformanceCounter(&now) ? now.QuadPart : 0;
    }
    static void pump() {
        QCoreApplication::processEvents(QEventLoop::AllEvents);
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    }
    bool pause() {
        lastStart=tick();
        if (control) {
            QTest::qWait(2);
        } else {
            if (!timer) timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                     TIMER_MODIFY_STATE|SYNCHRONIZE);
            if (!timer) return false;
            LARGE_INTEGER due{};
            due.QuadPart=-20000; // 相对时间，2 毫秒；有窗口消息则提前唤醒。
            if (!SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)) return false;
            pump();
            const auto reason=MsgWaitForMultipleObjectsEx(1,&timer,20,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            if (reason!=WAIT_OBJECT_0 && reason!=WAIT_OBJECT_0+1) return false;
            pump();
        }
        lastWake=tick();
        longest=qMax(longest,lastWake-lastStart);
        ++count;
        return lastStart>0 && lastWake>=lastStart;
    }
    QJsonObject measurements(qint64 published,qint64 seen,qint64 readAt,qint64 before,qint64 after) const {
        return {{"control",control},{"count",count},{"published",published},{"longest",longest},
                {"lastStart",lastStart},{"lastWake",lastWake},{"seen",seen},{"readAt",readAt},
                {"before",before},{"after",after}};
    }
};
}
