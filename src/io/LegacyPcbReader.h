#pragma once
#include "io/LegacyPcbLayout.h"

namespace pt {

// 只读、严格解析；遇到未知记录或畸形字段时整体失败，不显示悄悄丢失图元的板图。
class LegacyPcbReader {
public:
    // 语法记录包含 ENDPCB；字段行和元件隐式文字不单独计数。
    static constexpr qsizetype maximumRecords = 200000;
    static BoardReadResult readFile(const QString& path);
    static LegacyPcbLayoutReadResult readFileWithLayout(const QString& path);
    static BoardReadResult parse(const QByteArray& bytes, const QString& source = {});
    static LegacyPcbLayoutReadResult parseWithLayout(const QByteArray& bytes, const QString& source = {});
};

}
