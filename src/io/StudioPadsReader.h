#pragma once
#include "io/DosText.h"
#include <QHash>
#include <QMap>
#include <QPoint>
#include <QSet>
#include <QString>

namespace pt::pads {
struct Lines {
    QList<QByteArray> rows;
    QString kind;
    int index=0;
    [[noreturn]] void fail(const QString& cause) const {
        throw QStringLiteral("%1 第 %2 行：%3").arg(kind).arg(qMax(1,index)).arg(cause);
    }
    Lines(const QByteArray& data,const QString& name,int limit) : kind(name) {
        const auto end=dosTextEnd(data);
        if (data.size()>limit || data.count('\n')>100000 || end<0) fail(QStringLiteral("文件超限或 DOS EOF 无效。"));
        rows=data.left(end).split('\n');
    }
    QByteArray next(bool literal=false) {
        while (index<rows.size()) {
            auto line=rows.at(index++);
            if (line.endsWith('\r')) line.chop(1);
            if (line.size()>512) fail(QStringLiteral("单行超过 512 字节。"));
            for (char c : std::as_const(line)) if ((c<32 && c!='\t') || c>126) fail(QStringLiteral("仅支持 ASCII。"));
            if (literal) return line;
            line=line.simplified();
            if (line.isEmpty() || line=="*REMARK*" || line.startsWith("*REMARK* ")) continue;
            return line;
        }
        return {};
    }
    int number(const QByteArray& value,int lo,int hi) const {
        bool ok=false;
        const int n=value.toInt(&ok);
        if (!ok || n<lo || n>hi) fail(QStringLiteral("整数 %1 不在 %2 至 %3 之间。").arg(QString::fromLatin1(value)).arg(lo).arg(hi));
        return n;
    }
    QPoint xy(const QByteArray& x,const QByteArray& y) const {
        return {number(x,-1000000,1000000),number(y,-1000000,1000000)};
    }
};
struct Terminal { QPoint center; int layer; };
struct Instances {
    QByteArray records;
    QHash<QByteArray,Terminal> pins;
    int count=0,tracks=0,multiple=0,alternatives=0,gates=0,auxiliary=0;
    bool unmirroredOutline=false;
};
Instances readParts(Lines& source,const QMap<int,int>& map,QSet<int>& used,QPoint origin,
                    int labelHeight,int stroke,int budget,QByteArray& nextSection);
}
