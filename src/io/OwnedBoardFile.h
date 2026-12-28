#pragma once
#include <QByteArray>
#include <QString>

namespace pt {
class OwnedBoardFile {
public:
    bool valid() const { return !m_identity.isEmpty(); }
    QString conflict(const QString& path) const;
    static QString backup(const QString& directory,const QByteArray& bytes,QString* backupPath);
private:
    friend class MainWindow;
    friend class StudioSession;
    void remember(const QString& path,const QByteArray& bytes);
    QString update(const QString& path,const QByteArray& bytes,QString* backupPath);
    QString m_canonical;
    QByteArray m_identity,m_bytes;
};
}
