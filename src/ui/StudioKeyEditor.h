#pragma once
#include <QtGlobal>
class QWidget;
namespace pt {
class LegacyKeyTable;
qsizetype selectLegacyKey(QWidget* parent, const LegacyKeyTable& source, LegacyKeyTable* destination = nullptr);
bool editLegacyKey(QWidget* parent, LegacyKeyTable& table, qsizetype index);
}
