// Windows 页签校准专用。先核原父管道与一次性许可，再确认用途；核验槽永不进入 Qt 主体。
#include <qt_windows.h>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cstdio>
#include <fcntl.h>
#include <io.h>

int tabWindowsBody(int argc,char** argv);

namespace {
QString number(quint64 value) { return QString::number(value); }
quint64 birth(HANDLE process) {
    FILETIME t{},end{},kernel{},user{};
    if (!GetProcessTimes(process,&t,&end,&kernel,&user)) return 0;
    return (quint64(t.dwHighDateTime)<<32)|t.dwLowDateTime;
}
QByteArray digest(const QByteArray& raw) {
    return QCryptographicHash::hash(raw,QCryptographicHash::Sha256).toHex();
}
QByteArray compact(const QJsonObject& value) {
    return QJsonDocument(value).toJson(QJsonDocument::Compact);
}
bool timely(qint64 start) {
    LARGE_INTEGER now{};
    return start>0 && QueryPerformanceCounter(&now) && now.QuadPart>=start && now.QuadPart-start<20000000;
}
// 后面还要在这条管道交接九个样本，不能用标准输入的缓冲预读，也不能等 EOF。
int receive(HANDLE pipe,qint64 start,QByteArray& line) {
    while (timely(start)) {
        DWORD available=0,size=0;
        char data[4096];
        if (!PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr)) return 4;
        if (!available) { Sleep(2); continue; }
        if (available>sizeof(data)-line.size() || !ReadFile(pipe,data,available,&size,nullptr) || !size) return 4;
        line.append(data,size);
        const auto i=line.indexOf('\n');
        if (i<0) continue;
        if (i!=line.size()-1) return 4;
        line.chop(1);
        return 0;
    }
    return 9;
}
}

int main(int argc,char** argv) {
    const QByteArray mode=argc==2 ? argv[1] : "";
    if ((mode!="letter-b" && mode!="menu" && mode!="net") || qgetenv("QT_QPA_PLATFORM")!="windows") return 2;
    const auto pipe=GetStdHandle(STD_INPUT_HANDLE);
    ULONG server=0;
    LARGE_INTEGER hz{},begin{};
    if (!QueryPerformanceFrequency(&hz) || hz.QuadPart!=10000000 || !QueryPerformanceCounter(&begin) ||
        GetFileType(pipe)!=FILE_TYPE_PIPE || !GetNamedPipeServerProcessId(pipe,&server) || !server ||
        _setmode(_fileno(stdout),_O_BINARY)<0) return 3;
    QByteArray raw;
    if (const int error=receive(pipe,begin.QuadPart,raw)) return error;
    const auto msg=QJsonDocument::fromJson(raw).object();
    const auto holder=reinterpret_cast<HANDLE>(quintptr(msg["handle"].toString().toULongLong()));
    const auto me=GetCurrentProcessId();
    const auto parentBirth=birth(holder), ownBirth=birth(GetCurrentProcess());
    const auto nonce=msg["nonce"].toString();
    const auto slot=QDir::currentPath();
    const auto purpose=msg["purpose"].toString();
    const bool verify=purpose=="verify";
    if (!parentBirth || !ownBirth || parentBirth>ownBirth || server==me || GetProcessId(holder)!=server ||
        WaitForSingleObject(holder,0)!=WAIT_TIMEOUT || !QRegularExpression("\\A[0-9a-f]{32}\\z").match(nonce).hasMatch() ||
        (!verify && purpose!="desktop") || QDir(slot).dirName()!=purpose+"-"+nonce || QDir(slot).canonicalPath()!=slot) return 5;
    wchar_t path[4096];
    const auto size=GetModuleFileNameW(nullptr,path,4096);
    if (!size || size>=4096) return 6;
    QFile exe(QString::fromWCharArray(path,int(size))), plan("entry.json");
    if (!exe.open(QIODevice::ReadOnly) || !plan.open(QIODevice::ReadOnly) || plan.size()>2048) return 6;
    const auto start=msg["start"].toString().toLongLong();
    QJsonObject expected{{"mode",QString::fromLatin1(mode)},{"nonce",nonce},{"slot",slot},{"purpose",purpose},
        {"image",QString::fromLatin1(digest(exe.readAll()))},{"holder",number(server)},
        {"holder_birth",number(parentBirth)},{"start",QString::number(start)}};
    if (plan.readAll()!=compact(expected)) return 7;
    expected["pid"]=number(me);
    expected["birth"]=number(ownBirth);
    expected["handle"]=number(quintptr(holder));
    if (raw!=compact(expected)) return 8;
    if (start>begin.QuadPart || !timely(start)) return 9;
    QFile used("entry-consumed.json");
    if (!used.open(QIODevice::WriteOnly|QIODevice::NewOnly) || used.write(raw)!=raw.size() || !used.flush()) return 11;
    used.close();
    const auto token=digest(raw);
    const auto receipt="consumed:"+token+'\n';
    if (std::fwrite(receipt.constData(),1,size_t(receipt.size()),stdout)!=size_t(receipt.size()) || std::fflush(stdout)) return 12;
    QByteArray confirm;
    if (const int error=receive(pipe,start,confirm)) return error;
    if (confirm!=(verify ? "verify:" : "show:")+token) return 13;
    if (!timely(start) || WaitForSingleObject(holder,0)!=WAIT_TIMEOUT || !CloseHandle(holder)) return 14;
    if (verify) return 0;
    return tabWindowsBody(argc,argv);
}
