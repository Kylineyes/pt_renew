#pragma once
#include <QtGlobal>
class QWidget;
namespace pt {
class LegacyKeyTable;
bool editLegacyKey(QWidget* parent, LegacyKeyTable& table, qsizetype index);
}
