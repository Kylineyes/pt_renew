#pragma once
// 页签采样交接。只在原 stdin 管道等待当前样本，不读取桌面或接受目标、输入路径。
#include <QCryptographicHash>
#include <QElapsedTimer>

namespace {
bool writeSample(const QByteArray& data) {
    const auto line=data+'\n';
    return std::fwrite(line.constData(),1,size_t(line.size()),stdout)==size_t(line.size()) && std::fflush(stdout)==0;
}

bool pairedSample(QJsonObject row, pt::MainWindow& window, QMenu* menu, QTabBar* tabs) {
#ifdef PT_TAB_WINDOWS
    LARGE_INTEGER now{},hz{};
    if (!QueryPerformanceFrequency(&hz) || hz.QuadPart!=10000000 || !QueryPerformanceCounter(&now)) return false;
    row["qpc"]=QString::number(now.QuadPart);
    const auto expires=now.QuadPart+5000000;
#endif
    const auto pipe=GetStdHandle(STD_INPUT_HANDLE);
    if (GetFileType(pipe)!=FILE_TYPE_PIPE) return false;
    DWORD available=0;
    if (!PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr) || available) return false;
    auto* focus=QApplication::focusWidget();
    const int index=tabs->currentIndex();
    const auto popup=QApplication::activePopupWidget();
    FILETIME birth,exitTime,kernel,user;
    if (!GetProcessTimes(GetCurrentProcess(),&birth,&exitTime,&kernel,&user)) return false;
    row["birth"]=QString::number((quint64(birth.dwHighDateTime)<<32)|birth.dwLowDateTime);
    row["thread"]=int(GetCurrentThreadId());
    row["platform"]=QApplication::platformName();
    row["main"]=QString::number(quintptr(window.winId()));
    row["other"]=QString::number(popup ? quintptr(popup->winId()) : 0);
    row["scale"]=window.devicePixelRatioF();
    auto stable=[&] {
        return window.isVisible() && window.isActiveWindow() && !QApplication::activeModalWidget()
            && focus && focus==QApplication::focusWidget() && index==tabs->currentIndex()
            && popup==QApplication::activePopupWidget() && (popup==nullptr || popup==menu)
            && row["popup"].toBool()==menu->isVisible()
            && row["main"].toString()==QString::number(quintptr(window.winId()))
            && row["other"].toString()==QString::number(popup ? quintptr(popup->winId()) : 0)
            && row["scale"].toDouble()==window.devicePixelRatioF();
    };
    if (!stable()) return false;
    const auto data=QJsonDocument(row).toJson(QJsonDocument::Compact);
    const auto digest=QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
#ifdef PT_TAB_WINDOWS
    // 读端原帧摘要由持有者给出。目标核本行与阶段，回显另一份摘要供父级按原件复算。
    const auto prefix=QByteArray("uia:")+QByteArray::number(row["seq"].toInt())+':'+digest+':';
    constexpr int budget=500;
#else
    const auto expected=QByteArray("offline:")+QByteArray::number(row["seq"].toInt())+':'+digest+'\n';
    constexpr int budget=1500;
#endif
    QElapsedTimer clock;
    clock.start();
    if (!writeSample(data)) return false;
    // 仅约束本次管道交接，不能替代持有者对完整取样时间的独立检查。
    QByteArray received;
    while (clock.elapsed()<budget) {
        QTest::qWait(2);
        if (!stable() || !PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr)) return false;
        if (!available) continue;
        char buf[160];
        DWORD size=0;
        if (available>sizeof(buf) || !ReadFile(pipe,buf,available,&size,nullptr) || !size) return false;
        received.append(buf,size);
#ifdef PT_TAB_WINDOWS
        if (received.size()>prefix.size()+65 || !received.startsWith(prefix.left(received.size()))) return false;
        if (received.size()<prefix.size()+65) continue;
        const auto uia=received.mid(prefix.size(),64);
        if (!received.endsWith('\n') || QByteArray::fromHex(uia).toHex()!=uia) return false;
#else
        if (!expected.startsWith(received)) return false;
        if (received!=expected) continue;
#endif
        const auto after=snapshot(window);
        if (after!=row["tree"].toObject() || !stable() || clock.elapsed()>=budget) {
            const QJsonObject failure{{"rejected",row["phase"]},{"after",after},{"ms",clock.elapsed()}};
            writeSample(QJsonDocument(failure).toJson(QJsonDocument::Compact));
            return false;
        }
        QJsonObject end{{"ack",QString::fromLatin1(digest)},{"seq",row["seq"]},{"after",after},
            {"focus",name(QApplication::focusWidget())},{"ms",clock.elapsed()}};
#ifdef PT_TAB_WINDOWS
        if (!QueryPerformanceCounter(&now) || now.QuadPart>=expires) return false;
        end["qpc"]=QString::number(now.QuadPart);
        end["uia"]=QString::fromLatin1(uia);
#endif
        return writeSample(QJsonDocument(end).toJson(QJsonDocument::Compact));
    }
    return false;
}
}
