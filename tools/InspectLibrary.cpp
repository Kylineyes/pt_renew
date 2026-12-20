#include "io/LegacyLibraryReader.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <iostream>

namespace {
QJsonArray dataRanges(const pt::FootprintLibrary& library) {
    using Reader=pt::LegacyLibraryReader;
    QList<const pt::LibraryEntry*> ordered;
    for (const auto& entry:library.entries) ordered.append(&entry);
    std::sort(ordered.begin(),ordered.end(),[](const auto* a,const auto* b){return a->firstRecord<b->firstRecord;});
    QJsonArray ranges;
    const QByteArrayView bytes(library.sourceBytes);
    const auto append=[&](qsizetype begin,qsizetype end,int slot) {
        const auto slice=bytes.sliced(begin*Reader::recordSize,(end-begin)*Reader::recordSize);
        ranges.append(QJsonObject{{"slot",slot},{"first_record",qint64(begin)},{"end_record",qint64(end)},
            {"sha256",QString::fromLatin1(QCryptographicHash::hash(slice,QCryptographicHash::Sha256).toHex())}});
    };
    qsizetype cursor=Reader::firstDataRecord;
    for (const auto* entry:ordered) {
        // 槽号从 1 开始，0 仅表示当前解析未引用，不表示可回收。
        if (cursor<entry->firstRecord) append(cursor,entry->firstRecord,0);
        append(entry->firstRecord,entry->endRecord,entry->slot+1);
        cursor=entry->endRecord;
    }
    const auto end=bytes.size()/Reader::recordSize;
    if (cursor<end) append(cursor,end,0);
    return ranges;
}
}

// 本地、只读的库结构诊断；仅输出摘要，不导出原封装图元。
int main(int argc,char** argv) {
    QCoreApplication application(argc,argv);
    if (application.arguments().size()<2) {
        std::cerr << "用法：pt-library-check <LIB 路径> [更多 LIB 路径]\n";
        return 1;
    }
    QJsonArray reports; int exitCode=0;
    for (const auto& path : application.arguments().mid(1)) {
        const auto result=pt::LegacyLibraryReader::readFile(path);
        QJsonObject report{{QStringLiteral("path"),path}};
        if (!result.succeeded()) {
            report.insert(QStringLiteral("error"),result.error); exitCode=1;
        } else {
            const auto& library=*result.library;
            int valid=0; qsizetype primitives=0; QJsonArray problems;
            for (const auto& entry : library.entries) {
                if (entry.preview) { ++valid; primitives+=entry.preview->primitiveCount(); }
                else problems.append(QJsonObject{{QStringLiteral("slot"),entry.slot+1},{QStringLiteral("name"),entry.name},{QStringLiteral("error"),entry.error}});
            }
            report.insert(QStringLiteral("sha256"),library.sha256);
            report.insert(QStringLiteral("entries"),int(library.entries.size()));
            report.insert(QStringLiteral("previewable"),valid);
            report.insert(QStringLiteral("primitives"),qint64(primitives));
            report.insert(QStringLiteral("unallocated_slots"),library.unallocatedSlots);
            report.insert(QStringLiteral("retained_name_slots"),library.retainedNameSlots);
            report.insert(QStringLiteral("invalid_unallocated_name_lengths"),library.invalidUnallocatedNameLengths);
            report.insert(QStringLiteral("data_record_ranges"),problems.isEmpty()?QJsonValue(dataRanges(library)):QJsonValue(QJsonValue::Null));
            report.insert(QStringLiteral("problems"),problems);
            if (!problems.isEmpty() && exitCode==0) exitCode=2;
        }
        reports.append(report);
    }
    std::cout << QJsonDocument(reports).toJson(QJsonDocument::Indented).constData();
    return exitCode;
}
