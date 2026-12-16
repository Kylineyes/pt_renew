#pragma once
// 仅供独立诊断副本使用。每个进程只允许一个目标请求；不提供跨进程控制或正式放行。
#include <QThread>
#include <QSemaphore>
#include <atomic>
#include <cstdio>
#include <chrono>

namespace priority {
inline std::atomic<bool> armed{false}, expired{false};
inline QSemaphore ready, proceed;
#ifdef PT_WORKER_WINDOW
void event(const char* name,qint64 value=0);
#else
inline void event(const char* name,qint64 value=0) {
    const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    std::fprintf(stdout,"%lld %lu %s %lld\n",static_cast<long long>(ns),
        static_cast<unsigned long>(quintptr(QThread::currentThreadId())),name,static_cast<long long>(value));
    std::fflush(stdout);
}
#endif
inline void enter(const char* name) {
    if (!armed.exchange(false)) return;
    event(name);
    event("gate-ready");
    ready.release();
    if (!proceed.tryAcquire(1,4000)) {
        expired=true;
        event("timeout");
    }
}
}
