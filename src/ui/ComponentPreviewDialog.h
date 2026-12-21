#pragma once

#include "domain/BoardDocument.h"
#include <QDialog>

namespace pt {
class ComponentPreviewDialog final : public QDialog {
public:
    ComponentPreviewDialog(std::shared_ptr<const BoardDocument> original,
                           std::shared_ptr<const BoardDocument> document, qsizetype index,
                           std::shared_ptr<const Netlist> network, QWidget* parent);
private:
    bool event(QEvent* event) override;
    int m_selected = 0;
};
}
