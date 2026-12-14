#pragma once
#include "domain/BoardDocument.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>

namespace {
constexpr auto Sha = "92f1a18c0a7cd84b847431be564a9229b685cee9a626acb2e86c3d3ff10490dd";

bool fixture() {
    QFileInfo info("A.PCB");
    QFile file(info.absoluteFilePath());
    return info.isFile() && !info.isSymLink() && !info.isJunction() && file.open(QIODevice::ReadOnly) &&
        file.size() == 207 && QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex() == Sha;
}

bool movedOnce(const pt::BoardDocument& before, const pt::BoardDocument& after) {
    if (before.tracks.size() != 3 || after.tracks.size() != 3 || before.sha256 != after.sha256 ||
        before.filePath != after.filePath || before.sourceBytes != after.sourceBytes ||
        before.tracks[1].start != QPointF(600,100) || before.tracks[1].end != QPointF(900,100) ||
        before.tracks[1].source.line != 4 || before.tracks[1].source.component >= 0 ||
        before.tracks[1].width != 12 || before.tracks[1].layer != 6 || before.tracks[1].extra != 42) return false;
    for (int i = 0; i < 3; ++i) {
        const auto& a = before.tracks[i];
        const auto& b = after.tracks[i];
        const auto delta = i == 1 ? QPointF(20,15) : QPointF();
        if (a.start + delta != b.start || a.end + delta != b.end || a.width != b.width || a.layer != b.layer ||
            a.extra != b.extra || a.identity != b.identity || a.source.line != b.source.line ||
            a.source.component != b.source.component || a.source.byteOffset != b.source.byteOffset) return false;
    }
    return true;
}
} // namespace
