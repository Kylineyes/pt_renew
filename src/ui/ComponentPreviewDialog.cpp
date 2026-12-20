#include "ui/ComponentPreviewDialog.h"
#include "geometry/BoardGeometry.h"
#include "ui/BoardRenderer.h"
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace pt {
namespace {
class OffsetView final : public QWidget {
public:
    OffsetView(std::shared_ptr<const BoardDocument> document, ComponentProjection projection, QWidget* parent)
        : QWidget(parent), m_document(std::move(document)), m_projection(std::move(projection)) {
        setObjectName(QStringLiteral("componentOffsetView"));
        setMinimumSize(360, 240);
        m_background.setDocument(m_document);
    }

    QString preview(const QString& x, const QString& y) {
        bool xOk, yOk;
        const QPoint delta(x.toInt(&xOk), y.toInt(&yOk));
        m_target = xOk && yOk ? m_projection.targetOrigin(delta) : std::nullopt;
        update();
        if (!xOk || !yOk) return QStringLiteral("请输入 X 和 Y 的整数位移。");
        if (!m_target) return QStringLiteral("坐标超出 ±1000000 mil（含标签、原点及成员），未显示目标。");
        return QStringLiteral("目标原点：(%1, %2) mil").arg(int(m_target->x())).arg(int(m_target->y()));
    }

private:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(26, 30, 35));
        const auto origin = m_projection.origin;
        const auto offset = m_target.value_or(origin) - origin;
        const auto box = m_projection.bounds.united(QRectF(origin - QPointF(1, 1), QSizeF(2, 2)));
        const auto area = box.united(box.translated(offset));
        const auto scale = qMin((width() - 60) / area.width(), (height() - 60) / area.height());
        painter.translate(width() / 2.0, height() / 2.0);
        painter.scale(scale, -scale);
        painter.translate(-area.center());
        painter.setOpacity(0.45);
        m_background.draw(painter, QSet<int>(boardLayerDrawOrder.begin(), boardLayerDrawOrder.end()));
        painter.setOpacity(1);
        painter.setRenderHint(QPainter::Antialiasing);
        auto outline = [&](QColor color, Qt::PenStyle style) {
            QPen pen(color, 2, style);
            pen.setCosmetic(true);
            painter.setPen(pen);
            for (auto id : m_projection.members) painter.drawPath(primitiveOutline(*m_document, id));
            const QPointF dx(8 / scale, 0), dy(0, 8 / scale);
            painter.drawLine(origin - dx, origin + dx);
            painter.drawLine(origin - dy, origin + dy);
        };
        outline(QColor(114, 217, 255), Qt::DashLine);
        if (m_target && !offset.isNull()) {
            painter.translate(offset);
            outline(QColor(255, 219, 89), Qt::SolidLine);
        }
    }

    std::shared_ptr<const BoardDocument> m_document;
    ComponentProjection m_projection;
    BoardRenderIndex m_background;
    std::optional<QPointF> m_target;
};
}

ComponentPreviewDialog::ComponentPreviewDialog(std::shared_ptr<const BoardDocument> document,
                                               qsizetype index, QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("componentPreviewDialog"));
    setWindowTitle(QStringLiteral("预览元件位移（只读）"));
    resize(680, 540);
    auto projection = componentProjection(*document, index);
    if (!projection) return;
    auto* layout = new QVBoxLayout(this);
    const auto& component = document->components[index];
    auto* name = new QLabel(this);
    name->setTextFormat(Qt::PlainText);
    name->setText(QStringLiteral("元件 #%1  ·  %2  ·  %3").arg(index + 1).arg(component.designator, component.footprint));
    name->setToolTip(name->text().toHtmlEscaped());
    name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(name);
    layout->addWidget(new QLabel(QStringLiteral("原点：(%1, %2) mil  ·  %3 个模型图元  ·  X 向右，Y 向上")
        .arg(int(component.origin.x())).arg(int(component.origin.y())).arg(projection->members.size()), this));
    if (component.sourceLine > 0) {
        auto label = [](const ComponentLabel& anchor, const QString& text) {
            const auto state = anchor.visible ? QStringLiteral("显示") : QStringLiteral("隐藏");
            return QStringLiteral("(%1, %2) %3%4").arg(int(anchor.position.x())).arg(int(anchor.position.y()))
                .arg(state, text.isEmpty() ? QStringLiteral("、空文本") : QString());
        };
        auto* anchors = new QLabel(QStringLiteral("原板第 %1 行 · 标号 %2 · 备注 %3")
            .arg(component.sourceLine).arg(label(component.designatorLabel, component.designator),
                                          label(component.commentLabel, component.comment)), this);
        anchors->setObjectName(QStringLiteral("componentAnchors"));
        anchors->setWordWrap(true);
        layout->addWidget(anchors);
        const auto low = projection->minimumDelta(), high = projection->maximumDelta();
        auto* limits = new QLabel(QStringLiteral("位移范围（含隐藏和空标签）：X [%1, %2]，Y [%3, %4] mil")
            .arg(int(low.x())).arg(int(high.x())).arg(int(low.y())).arg(int(high.y())), this);
        limits->setObjectName(QStringLiteral("componentLimits"));
        limits->setWordWrap(true);
        layout->addWidget(limits);
    }
    auto* row = new QHBoxLayout;
    layout->addLayout(row);
    auto field = [&](const QString& label, const QString& id) {
        auto* edit = new QLineEdit(QStringLiteral("0"), this);
        edit->setObjectName(id);
        auto* title = new QLabel(label, this);
        title->setBuddy(edit);
        row->addWidget(title);
        row->addWidget(edit);
        return edit;
    };
    auto* dx = field(QStringLiteral("X 位移 (mil)"), QStringLiteral("componentDx"));
    auto* dy = field(QStringLiteral("Y 位移 (mil)"), QStringLiteral("componentDy"));
    auto* target = new QLabel(this);
    target->setObjectName(QStringLiteral("componentTarget"));
    layout->addWidget(target);
    auto* view = new OffsetView(std::move(document), std::move(*projection), this);
    layout->addWidget(view, 1);
    auto* note = new QLabel(QStringLiteral("蓝色虚线为原位，黄色实线为偏移后轮廓，十字为原点。背景显示所有图层。\n"
        "仅预览模型图元，文字用近似框表示。自由走线不跟随。不检查连接或间距，不修改板图。"), this);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    auto refresh = [=] { target->setText(view->preview(dx->text(), dy->text())); };
    connect(dx, &QLineEdit::textChanged, this, refresh);
    connect(dy, &QLineEdit::textChanged, this, refresh);
    refresh();
    dx->selectAll();
    dx->setFocus();
}
}
