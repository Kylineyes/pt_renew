// 同一入口对象分别链接无窗核验端与正式诊断宿主，不能在运行时切换用途。
#include <qt_windows.h>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <io.h>
#include <fcntl.h>
#include <cstdio>

bool isH2Qualification();
int enterH2(int argc, char** argv, qint64 start);

namespace {
using S = QString;
using J = QJsonObject;
S decimal(quint64 n) { return S::number(n); }
quint64 birth(HANDLE process) {
    FILETIME t{}, end{}, kernel{}, user{};
    if (!GetProcessTimes(process,&t,&end,&kernel,&user)) return 0;
    return (quint64(t.dwHighDateTime)<<32) | t.dwLowDateTime;
}
QByteArray hash(const QByteArray& bytes) {
    return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();
}
QByteArray compact(const J& row) { return QJsonDocument(row).toJson(QJsonDocument::Compact); }
bool ready(qint64 start) {
    LARGE_INTEGER now{}, hz{};
    return QueryPerformanceFrequency(&hz) && hz.QuadPart==10'000'000 && QueryPerformanceCounter(&now) &&
        start>0 && start<=now.QuadPart && now.QuadPart-start<3'000'000'000LL;
}
}

int main(int argc,char** argv) {
    const bool check=isH2Qualification();
    const QByteArray mode=check ? "--check-h2-entry" : "--external-h2";
    if (argc!=2 || argv[1]!=mode || qgetenv("QT_QPA_PLATFORM")!=(check ? "offscreen" : "windows")) return 2;
    const auto pipe=GetStdHandle(STD_INPUT_HANDLE);
    ULONG server=0;
    if (GetFileType(pipe)!=FILE_TYPE_PIPE || !GetNamedPipeServerProcessId(pipe,&server) || !server ||
        _setmode(_fileno(stdin),_O_BINARY)<0) return 3;
    // 由创建者写完并关闭；完整读取至 EOF，拒绝第二条消息、重复字段或非规范数字。
    char data[4097];
    const auto n=fread(data,1,sizeof(data),stdin);
    if (!n || n>=sizeof(data) || !feof(stdin) || ferror(stdin)) return 4;
    const QByteArray raw(data,int(n));
    const auto msg=QJsonDocument::fromJson(raw).object();
    const auto start=msg["start"].toString().toLongLong();
    const auto nonce=msg["nonce"].toString();
    auto holder=reinterpret_cast<HANDLE>(quintptr(msg["handle"].toString().toULongLong()));
    const auto me=GetCurrentProcessId();
    const auto ownBirth=birth(GetCurrentProcess());
    const auto parentBirth=birth(holder);
    const S slot=QDir::currentPath();
    wchar_t image[4096];
    const auto size=GetModuleFileNameW(nullptr,image,4096);
    if (!size || size>=4096 || !ownBirth || !parentBirth || GetProcessId(holder)!=server || server==me ||
        parentBirth>ownBirth || WaitForSingleObject(holder,0)!=WAIT_TIMEOUT ||
        !QRegularExpression("\\A[0-9a-f]{32}\\z").match(nonce).hasMatch() ||
        QDir(slot).dirName()!=(check?"check-":"ex030-")+nonce || QDir(slot).canonicalPath()!=slot) return 5;
    QFile exe(S::fromWCharArray(image,int(size)));
    QFile plan("entry.json");
    if (!exe.open(QIODevice::ReadOnly) || !plan.open(QIODevice::ReadOnly) || plan.size()>2048) return 6;
    const auto planBytes=plan.readAll();
    const J expected{{"mode",S::fromLatin1(mode)},{"nonce",nonce},{"start",S::number(start)},
        {"slot",slot},{"image",S::fromLatin1(hash(exe.readAll()))},{"holder",decimal(server)},
        {"holder_birth",decimal(parentBirth)}};
    if (planBytes!=compact(expected)) return 7;
    J receipt=expected;
    receipt["pid"]=decimal(me);
    receipt["birth"]=decimal(ownBirth);
    receipt["handle"]=decimal(quintptr(holder));
    if (raw!=compact(receipt)) return 8;
    if (!ready(start)) return 9;
    for (const auto* name:{"events.jsonl","pulse.jsonl","expected-continuation.json","continue.json","continuation-consumed.json"})
        if (QFile::exists(name)) return 10;
    QFile consumed("entry-consumed.json");
    if (!consumed.open(QIODevice::WriteOnly|QIODevice::NewOnly) || consumed.write(raw)!=raw.size() || !consumed.flush()) return 11;
    consumed.close();
    if (!ready(start) || WaitForSingleObject(holder,0)!=WAIT_TIMEOUT || !CloseHandle(holder)) return 12;
    return enterH2(argc,argv,start);
}
