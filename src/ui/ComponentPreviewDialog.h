#pragma once

#include "domain/BoardDocument.h"
#include <QDialog>

namespace pt {
class ComponentPreviewDialog final : public QDialog {
public:
    ComponentPreviewDialog(std::shared_ptr<const BoardDocument> document, qsizetype index, QWidget* parent);
};
}
