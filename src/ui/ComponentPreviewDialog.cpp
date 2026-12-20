#include "ui/ComponentPreviewDialog.h"
#include "application/ComponentMovePreflight.h"
#include "geometry/BoardGeometry.h"
#include "ui/BoardRenderer.h"
#include <QFutureWatcher>
#include <QSemaphore>
#include <QtConcurrent/QtConcurrentRun>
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

    QPoint delta() const { return m_target ? (*m_target - m_projection.origin).toPoint() : QPoint(); }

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

class CopperCheck final : public QWidget {
    struct Report {
        ComponentCopperImpact impact;
        QString restriction;
    };
public:
    CopperCheck(std::shared_ptr<const BoardDocument> original, std::shared_ptr<const BoardDocument> board,
                qsizetype index, std::shared_ptr<const Netlist> network, QWidget* parent) : QWidget(parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* row = new QHBoxLayout;
        layout->addLayout(row);
        m_check = new QPushButton(QStringLiteral("比较铜连接"), this);
        m_check->setObjectName(QStringLiteral("componentCopperCheck"));
        m_check->setAutoDefault(false);
        row->addWidget(m_check);
        m_result = new QLabel(this);
        m_result->setObjectName(QStringLiteral("componentCopperResult"));
        m_result->setWordWrap(true);
        m_result->setTextFormat(Qt::PlainText);
        m_result->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        row->addWidget(m_result, 1);
        m_policy = new QLabel(this);
        m_policy->setObjectName(QStringLiteral("componentMoveConditions"));
        m_policy->setWordWrap(true);
        m_policy->setTextFormat(Qt::PlainText);
        layout->addWidget(m_policy);
        if (!network) {
            m_policy->setText(QStringLiteral("移动预检需要外部 NET，当前仅可查看位移。"));
            m_check->setEnabled(false);
            m_result->setText(QStringLiteral("无活动网表。请先载入 NET 或使用板内 NETDEF。"));
            return;
        }
        m_source = network->embedded ? QStringLiteral("板内 NETDEF") : QStringLiteral("外部 NET");
        m_check->setToolTip(QStringLiteral("%1 · 工作修订 %2\n网表 SHA-256：%3")
            .arg(m_source).arg(board->workingRevision).arg(network->sha256));
        connect(m_check, &QPushButton::clicked, this, [this, original, board, index, network] {
            if (m_pending || m_delta.isNull()) return;
            m_policy->clear();
            // 关闭对话框不会中断正在求交的任务，入队前限流，避免反复打开积压板图快照。
            static QSemaphore slot(1);
            if (!slot.tryAcquire()) {
                m_result->setToolTip({});
                m_result->setText(m_source + QStringLiteral("：上一项比较仍在结束，请稍后重试。"));
                return;
            }
            const auto delta = m_delta;
            m_pending = true;
            m_stale = false;
            m_result->setToolTip({});
            m_result->setText(m_source + QStringLiteral("：正在比较原位与目标……"));
            m_check->setEnabled(false);
            const auto line = board->components.at(index).sourceLine;
            m_watcher.setFuture(QtConcurrent::run([original, board, line, network, delta, permit = QSemaphoreReleaser(slot)]() mutable {
                auto release = std::move(permit);
                const auto plan = ComponentMovePreflight::check(original, board, network, line, delta);
                return Report{plan.impact(), plan.error()};
            }));
        });
        connect(&m_watcher, &QFutureWatcher<Report>::finished, this, [this] {
            m_pending = false;
            if (m_stale) setDelta(m_delta);
            else {
                const auto report = m_watcher.result();
                showImpact(report.impact);
                m_policy->setText(report.restriction.isEmpty()
                    ? QStringLiteral("符合受限移动模型。仅供预检，不能提交或保存元件位移。")
                    : report.restriction == report.impact.error ? QStringLiteral("移动预检未通过，原因见上。")
                    : QStringLiteral("移动预检未通过：") + report.restriction);
                m_check->setEnabled(!m_delta.isNull());
            }
        });
    }

    void setDelta(QPoint delta) {
        if (m_source.isEmpty()) return;
        m_delta = delta;
        m_stale = true;
        m_policy->setText(QStringLiteral("点击“比较铜连接”也会检查移动条件（只读）。"));
        m_result->setToolTip({});
        m_result->setText(m_source + (delta.isNull() ? QStringLiteral("：请输入有效的非零位移。")
            : m_pending ? QStringLiteral("：位移已变，等待上次计算结束。") : QStringLiteral("：尚未比较当前位移。")));
        m_check->setEnabled(!delta.isNull() && !m_pending);
    }

private:
    void showImpact(const ComponentCopperImpact& impact) {
        if (!impact.error.isEmpty()) {
            m_result->setText(m_source + QStringLiteral("：无法比较。") + impact.error);
            return;
        }
        auto text = QStringLiteral("%1 · %2 个声明焊盘，按对计：同网断开 %3、接通 %4；跨网新增 %5、解除 %6；不确定 %7。")
            .arg(m_source).arg(impact.declaredPads).arg(impact.lostSameNet).arg(impact.gainedSameNet)
            .arg(impact.addedCrossNet).arg(impact.removedCrossNet).arg(impact.uncertainPairs);
        if (!impact.example.isEmpty()) {
            text += QStringLiteral("\n例如：") + fontMetrics().elidedText(impact.example, Qt::ElideMiddle, 380);
            m_result->setToolTip(impact.example.toHtmlEscaped());
        }
        m_result->setText(text);
    }

    QFutureWatcher<Report> m_watcher;
    QPushButton* m_check;
    QLabel* m_result;
    QLabel* m_policy;
    QString m_source;
    QPoint m_delta;
    bool m_pending = false, m_stale = false;
};
}

ComponentPreviewDialog::ComponentPreviewDialog(std::shared_ptr<const BoardDocument> original,
                                               std::shared_ptr<const BoardDocument> document,
                                               qsizetype index, std::shared_ptr<const Netlist> network,
                                               QWidget* parent) : QDialog(parent) {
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
    auto* view = new OffsetView(document, std::move(*projection), this);
    layout->addWidget(view, 1);
    auto* copper = new CopperCheck(std::move(original), std::move(document), index, std::move(network), this);
    layout->addWidget(copper);
    auto* note = new QLabel(QStringLiteral("蓝虚线为原位，黄色为目标，十字为原点。显示所有图层，文字用近似框。自由走线不跟随。\n"
        "仅读取当前网表，比较受限模型内的连接变化。零变化不表示安全；不查间距，不做 DRC，不修改板图。"), this);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    auto refresh = [=] {
        target->setText(view->preview(dx->text(), dy->text()));
        copper->setDelta(view->delta());
    };
    connect(dx, &QLineEdit::textChanged, this, refresh);
    connect(dy, &QLineEdit::textChanged, this, refresh);
    refresh();
    dx->selectAll();
    dx->setFocus();
}
}
