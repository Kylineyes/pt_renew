#include "io/OwnedBoardFile.h"
#include "io/NewFile.h"
#include <QDir>
#include <QLockFile>
#include <QSaveFile>
#include <QUuid>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <io.h>
#else
#include <sys/stat.h>
#endif

namespace pt {
namespace {
QByteArray identity(QFile& file) {
    if (file.handle()<0) return {};
#ifdef Q_OS_WIN
    BY_HANDLE_FILE_INFORMATION info{};
    const auto handle=reinterpret_cast<HANDLE>(_get_osfhandle(file.handle()));
    if (!GetFileInformationByHandle(handle,&info) || info.nNumberOfLinks!=1
        || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || (!info.nFileIndexHigh && !info.nFileIndexLow)) return {};
    return QByteArray::number(info.dwVolumeSerialNumber)+':'+QByteArray::number(info.nFileIndexHigh)+':'
        +QByteArray::number(info.nFileIndexLow)+':'+QByteArray::number(info.ftCreationTime.dwHighDateTime)+':'
        +QByteArray::number(info.ftCreationTime.dwLowDateTime);
#else
    struct stat info{};
    if (fstat(file.handle(),&info)!=0 || !S_ISREG(info.st_mode) || info.st_nlink!=1) return {};
    return QByteArray::number(qulonglong(info.st_dev))+':'+QByteArray::number(qulonglong(info.st_ino));
#endif
}
QByteArray verify(const QString& path,const QString& canonical,const QByteArray& bytes) {
    const QFileInfo info(path);
    if (canonical.isEmpty() || !info.isFile() || info.isSymLink() || info.isJunction() || info.canonicalFilePath()!=canonical) return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size()!=bytes.size() || file.read(bytes.size()+1)!=bytes || file.error()!=QFile::NoError) return {};
    return identity(file);
}
}
void OwnedBoardFile::remember(const QString& path,const QByteArray& bytes) {
    m_canonical=QFileInfo(path).canonicalFilePath();
    m_identity=verify(path,m_canonical,bytes);
    m_bytes=valid() ? bytes : QByteArray{};
}
QString OwnedBoardFile::conflict(const QString& path) const {
    if (!valid() || verify(path,m_canonical,m_bytes)!=m_identity)
        return QStringLiteral("目标路径、文件身份或内容已改变，或不能独占复核。请另存为新 PCB。");
    return {};
}
QString OwnedBoardFile::backup(const QString& directory,const QByteArray& bytes,QString* backupPath) {
    if (backupPath) backupPath->clear();
    if (directory.isEmpty() || !QDir(directory).exists()) return QStringLiteral("未找到备份目录。");
    const auto name=QStringLiteral("pt-backup-%1.pcb").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    const auto path=QDir(directory).absoluteFilePath(name);
    if (const auto reason=writeNewFile(path,QStringLiteral("pcb"),bytes); !reason.isEmpty()) return reason;
    if (verify(path,QFileInfo(path).canonicalFilePath(),bytes).isEmpty()) return QStringLiteral("备份回读不符，操作已中止。");
    if (backupPath) *backupPath=path;
    return {};
}
QString OwnedBoardFile::update(const QString& path,const QByteArray& bytes,QString* backupPath) {
    if (backupPath) backupPath->clear();
    if (bytes.isEmpty()) return QStringLiteral("不能写入空板图数据。");
    if (const auto reason=conflict(path); !reason.isEmpty()) return reason;
    const auto lockPath=m_canonical+QStringLiteral(".pt-renew.lock");
    QLockFile lock(lockPath);
    lock.setStaleLockTime(0);
    if (QFileInfo::exists(lockPath) || QFileInfo(lockPath).isSymLink() || !lock.tryLock(0))
        return QStringLiteral("无法独占保存目标，请改用另存。");
    QSaveFile file(m_canonical);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.flush()) return file.errorString();
    if (const auto error=backup(QFileInfo(m_canonical).absolutePath(),m_bytes,backupPath); !error.isEmpty()) return error;
    if (const auto error=conflict(path); !error.isEmpty()) return error;
    if (!file.commit()) return file.errorString();
    remember(path,bytes);
    if (!valid()) return QStringLiteral("替换已执行，但结果无法复核。保留旧版备份，请检查磁盘并另存。");
    return {};
}
}
