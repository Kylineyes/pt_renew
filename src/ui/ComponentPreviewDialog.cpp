#include "ui/ComponentPreviewDialog.h"
#include "application/ComponentMovePreflight.h"
#include "geometry/BoardGeometry.h"
#include "ui/BoardRenderer.h"
#include <QAbstractListModel>
#include <QComboBox>
#include <QEvent>
#include <QFutureWatcher>
#include <QSemaphore>
#include <QSignalBlocker>
#include <QtConcurrent/QtConcurrentRun>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace pt {
namespace {
class InstanceList final : public QAbstractListModel {
public:
    InstanceList(std::shared_ptr<const BoardDocument> opening, QObject* parent)
        : QAbstractListModel(parent), m_opening(std::move(opening)) {}

    int rowCount(const QModelIndex& parent = {}) const override {
        return parent.isValid() ? 0 : int(m_opening->components.size());
    }
    QVariant data(const QModelIndex& index, int role) const override {
        if (!index.isValid() || index.row() < 0 || index.row() >= rowCount()) return {};
        const auto& c = m_opening->components.at(index.row());
        if (role == Qt::UserRole) return c.sourceLine;
        if (role != Qt::DisplayRole && role != Qt::ToolTipRole) return {};
        const auto line = c.sourceLine > 0 ? QStringLiteral(" · 第 %1 行").arg(c.sourceLine) : QString{};
        const auto mark = m_changed.contains(index.row()) ? QStringLiteral(" · 已调整") : QString{};
        const auto text = QStringLiteral("%1 · #%2%3%4 · %5")
            .arg(c.designator, QString::number(index.row() + 1), line, mark, c.footprint);
        return role == Qt::ToolTipRole ? text.toHtmlEscaped() : text;
    }
    QPointF openingOrigin(int row) const { return m_opening->components.at(row).origin; }
    void updateMark(int row, bool changed) {
        if (m_changed.contains(row) == changed) return;
        if (changed) m_changed.insert(row);
        else m_changed.remove(row);
        emit dataChanged(index(row), index(row));
    }
    void clearMarks() {
        if (m_changed.isEmpty()) return;
        m_changed.clear();
        emit dataChanged(index(0), index(rowCount() - 1));
    }
private:
    std::shared_ptr<const BoardDocument> m_opening;
    QSet<int> m_changed;
};

class OffsetView final : public QWidget {
public:
    OffsetView(std::shared_ptr<const BoardDocument> document, ComponentProjection projection, QWidget* parent)
        : QWidget(parent), m_document(std::move(document)), m_projection(std::move(projection)) {
        setObjectName(QStringLiteral("componentOffsetView"));
        setMinimumSize(360, 240);
        m_background.setDocument(m_document);
    }

    qsizetype memberCount() const { return m_projection.members.size(); }

    void setBase(std::shared_ptr<const BoardDocument> document, ComponentProjection projection) {
        if (m_document != document) {
            m_document = std::move(document);
            m_background.setDocument(m_document);
        }
        m_projection = std::move(projection);
    }

    QString preview(const QString& x, const QString& y, int turns, QLabel* limits) {
        bool xOk, yOk;
        const QPoint delta(x.toInt(&xOk), y.toInt(&yOk));
        const auto rotated = m_projection.rotated(turns);
        if (limits) {
            const auto low = rotated.minimumDelta(), high = rotated.maximumDelta();
            limits->setText(QStringLiteral("当前角度位移范围（含隐藏和空标签）：X [%1, %2]，Y [%3, %4] mil")
                .arg(int(low.x())).arg(int(high.x())).arg(int(low.y())).arg(int(high.y())));
        }
        m_target = xOk && yOk ? rotated.targetOrigin(delta) : std::nullopt;
        m_turns = m_target ? turns : 0;
        update();
        if (!xOk || !yOk) return QStringLiteral("请输入 X 和 Y 的整数位移。");
        if (!m_target) return QStringLiteral("坐标超出 ±1000000 mil（含标签、原点及成员），未显示目标。");
        return QStringLiteral("目标原点：(%1, %2) mil · 绕元件原点逆时针 %3°")
            .arg(int(m_target->x())).arg(int(m_target->y())).arg(90 * turns);
    }

    QString targetLabels(const Component& component) const {
        if (!m_target) return QStringLiteral("目标标签：坐标无效，未生成预览。");
        const auto rotation = m_projection.rotation(m_turns);
        const auto describe = [&](const ComponentLabel& label) {
            const auto position = rotation.map(label.position) + (*m_target - m_projection.origin);
            const auto direction = rotatedTextDirection(label.direction, label.mirrored, m_turns);
            const int mirrorBit = label.mirrored ? 16 : 0;
            return QStringLiteral("(%1, %2) %3%4→%5")
                .arg(int(position.x())).arg(int(position.y()))
                .arg(label.mirrored ? QStringLiteral("镜像 ") : QString())
                .arg(mirrorBit + label.direction).arg(mirrorBit + direction);
        };
        return QStringLiteral("目标标签（mil，方向码本步起点→目标）：标号 %1 · 备注 %2")
            .arg(describe(component.designatorLabel), describe(component.commentLabel));
    }

    std::optional<QPoint> delta() const {
        if (!m_target) return {};
        return (*m_target - m_projection.origin).toPoint();
    }

private:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(26, 30, 35));
        const auto origin = m_projection.origin;
        const auto offset = m_target.value_or(origin) - origin;
        const auto box = m_projection.bounds.united(QRectF(origin - QPointF(1, 1), QSizeF(2, 2)));
        const auto rotation = m_projection.rotation(m_turns);
        const auto area = box.united(rotation.mapRect(box).translated(offset));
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
        if (m_target && (m_turns || !offset.isNull())) {
            painter.translate(offset);
            painter.setWorldTransform(rotation, true);
            outline(QColor(255, 219, 89), Qt::SolidLine);
        }
    }

    int m_turns = 0;

    std::shared_ptr<const BoardDocument> m_document;
    ComponentProjection m_projection;
    BoardRenderIndex m_background;
    std::optional<QPointF> m_target;
};

class CopperCheck final : public QWidget {
    using Preview = ComponentMovePreflight::Preview;
    using Report = Preview::Report;
public:
    CopperCheck(std::shared_ptr<const BoardDocument> original, std::shared_ptr<const BoardDocument> board,
                qsizetype index, std::shared_ptr<const Netlist> network, QPushButton* advance, QWidget* parent)
        : QWidget(parent), m_advance(advance),
          m_start(std::make_shared<Preview>(original, board, network, board->components.at(index).sourceLine)),
          m_base(m_start) {
        m_advance->setEnabled(false);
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
            m_policy->setText(QStringLiteral("当前仅可预览位移与旋转。受限预检需要外部 NET。"));
            m_check->setEnabled(false);
            m_result->setText(QStringLiteral("无活动网表。请先载入 NET 或使用板内 NETDEF。"));
            return;
        }
        m_source = network->embedded ? QStringLiteral("板内 NETDEF") : QStringLiteral("外部 NET");
        m_check->setToolTip(QStringLiteral("%1 · 工作修订 %2\n网表 SHA-256：%3")
            .arg(m_source).arg(board->workingRevision).arg(network->sha256));
        connect(m_check, &QPushButton::clicked, this, [this] {
            if (m_pending || !canCompare()) return;
            clearNext();
            m_policy->clear();
            // 关闭对话框不会中断正在求交的任务，入队前限流，避免反复打开积压板图快照。
            static QSemaphore slot(1);
            if (!slot.tryAcquire()) {
                m_result->setToolTip({});
                m_result->setText(m_source + QStringLiteral("：上一项比较仍在结束，请稍后重试。"));
                return;
            }
            const auto delta = *m_delta;
            m_pending = true;
            m_stale = false;
            m_result->setToolTip({});
            m_result->setText(m_source + QStringLiteral("：正在比较原位与目标……"));
            m_check->setEnabled(false);
            m_watcher.setFuture(QtConcurrent::run([base = m_base, delta, turns = m_turns,
                                                   permit = QSemaphoreReleaser(slot)]() mutable {
                auto release = std::move(permit);
                return base->compare(delta, turns);
            }));
        });
        connect(&m_watcher, &QFutureWatcher<Report>::finished, this, [this] {
            m_pending = false;
            if (m_stale) setPose(m_delta, m_turns);
            else {
                const auto report = m_watcher.result();
                showImpact(report.impact);
                const auto action = m_turns ? QStringLiteral("旋转") : QStringLiteral("移动");
                if (report.next) {
                    m_next = report.next;
                    m_advance->setEnabled(true);
                    const auto hint = m_base->canRedo() ? QStringLiteral("继续将清除可重做的 %1 步").arg(m_base->redoSteps())
                                                       : QStringLiteral("可从目标继续预览");
                    m_policy->setText(QStringLiteral("符合受限%1模型。%2，不能提交或保存元件变换。").arg(action, hint));
                } else {
                    m_policy->setText(action + (report.restriction == report.impact.error
                        ? QStringLiteral("预检未通过，原因见上。")
                        : QStringLiteral("预检未通过。") + report.restriction));
                }
                m_check->setEnabled(true);
            }
        });
    }

    const Preview& base() const { return *m_base; }
    bool advance() { return changeBase(m_next); }
    bool reset() { return changeBase(m_start); }
    bool undo() { return changeBase(m_base->undo()); }
    bool redo() { return changeBase(m_base->redo()); }
    bool selectComponent(qsizetype line) { return changeBase(m_base->selectComponent(line)); }

    void setPose(std::optional<QPoint> delta, int turns) {
        if (m_source.isEmpty()) return;
        clearNext();
        m_delta = delta;
        m_turns = turns;
        m_stale = true;
        if (!canCompare()) m_policy->setText(QStringLiteral("当前仅可预览，目标有效且发生变换后可进行只读预检。"));
        else m_policy->setText(turns ? QStringLiteral("点击“比较铜连接”也会检查旋转及位移条件（只读）。")
                                     : QStringLiteral("点击“比较铜连接”也会检查平移条件（只读）。"));
        m_result->setToolTip({});
        m_result->setText(m_source + (!delta ? QStringLiteral("：目标无效，请检查整数位移和坐标范围。")
            : !canCompare() ? QStringLiteral("：请输入非零位移或选择转角。")
            : m_pending ? QStringLiteral("：输入已变，等待上次计算结束。") : QStringLiteral("：尚未比较当前目标。")));
        m_check->setEnabled(canCompare() && !m_pending);
    }

private:
    bool changeBase(std::shared_ptr<const Preview> base) {
        if (!base) return false;
        m_stale = true;
        clearNext();
        m_base = std::move(base);
        return true;
    }
    bool canCompare() const { return m_delta && (m_turns || !m_delta->isNull()); }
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

    void clearNext() {
        m_next.reset();
        m_advance->setEnabled(false);
    }
    QPushButton* m_advance;
    std::shared_ptr<const Preview> m_start, m_base, m_next;
    QFutureWatcher<Report> m_watcher;
    QPushButton* m_check;
    QLabel* m_result;
    QLabel* m_policy;
    QString m_source;
    std::optional<QPoint> m_delta;
    int m_turns = 0;
    bool m_pending = false, m_stale = false;
};
}

bool ComponentPreviewDialog::event(QEvent* event) {
    const bool handled = QDialog::event(event);
    // 顶层布局的默认最小高度不计入换行，窄窗口中画布可能覆盖下方的预检报告。
    if (layout() && (event->type() == QEvent::LayoutRequest || event->type() == QEvent::Resize)) {
        const auto minimum = layout()->totalHeightForWidth(width());
        if (minimum > 0 && minimum != minimumHeight()) setMinimumHeight(minimum);
    }
    return handled;
}

ComponentPreviewDialog::ComponentPreviewDialog(std::shared_ptr<const BoardDocument> original,
                                               std::shared_ptr<const BoardDocument> document,
                                               qsizetype index, std::shared_ptr<const Netlist> network,
                                               QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("componentPreviewDialog"));
    setWindowTitle(QStringLiteral("预览元件位移与旋转（只读）"));
    resize(680, 540);
    auto projection = componentProjection(*document, index);
    if (!projection) return;
    auto* layout = new QVBoxLayout(this);
    auto* chooser = new QHBoxLayout;
    layout->addLayout(chooser);
    auto* instance = new QComboBox(this);
    auto* instances = new InstanceList(document, instance);
    instance->setObjectName(QStringLiteral("componentInstance"));
    instance->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    instance->setMinimumContentsLength(16);
    instance->setModel(instances);
    m_selected = int(index);
    instance->setCurrentIndex(m_selected);
    instance->setEnabled(instance->count() > 1 && document->components.at(index).sourceLine > 0);
    instance->setToolTip(QStringLiteral("切换元件会清空本步输入，只保留已点“从目标继续预览”的试摆。"));
    auto* instanceLabel = new QLabel(QStringLiteral("试摆元件"), this);
    instanceLabel->setBuddy(instance);
    chooser->addWidget(instanceLabel);
    chooser->addWidget(instance, 1);
    auto* undo = new QPushButton(this);
    auto* redo = new QPushButton(this);
    undo->setObjectName(QStringLiteral("componentUndo"));
    redo->setObjectName(QStringLiteral("componentRedo"));
    for (auto* button : {undo, redo}) {
        button->setAutoDefault(false);
        button->setToolTip(QStringLiteral("按全板试摆顺序回放，切到该步元件并清空本步输入，不改变工作板历史。"));
        chooser->addWidget(button);
    }
    auto* origin = new QLabel(this);
    origin->setObjectName(QStringLiteral("componentBase"));
    origin->setWordWrap(true);
    layout->addWidget(origin);
    QLabel* limits = nullptr;
    QLabel* anchors = nullptr;
    if (document->components.at(index).sourceLine > 0) {
        anchors = new QLabel(this);
        anchors->setObjectName(QStringLiteral("componentAnchors"));
        anchors->setWordWrap(true);
        layout->addWidget(anchors);
        limits = new QLabel(this);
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
    auto* turns = new QComboBox(this);
    turns->setObjectName(QStringLiteral("componentRotation"));
    turns->addItems({QStringLiteral("0°"), QStringLiteral("90°"), QStringLiteral("180°"), QStringLiteral("270°")});
    auto* rotationLabel = new QLabel(QStringLiteral("逆时针转角"), this);
    rotationLabel->setBuddy(turns);
    row->addWidget(rotationLabel);
    row->addWidget(turns);
    auto* target = new QLabel(this);
    target->setObjectName(QStringLiteral("componentTarget"));
    layout->addWidget(target);
    auto* labels = new QLabel(this);
    labels->setObjectName(QStringLiteral("componentTargetLabels"));
    labels->setWordWrap(true);
    labels->setVisible(anchors != nullptr);
    labels->setToolTip(QStringLiteral("方向码 0–3 表示普通文字，16–19 表示镜像文字。仅按预览模型计算，不改原始记录。"));
    layout->addWidget(labels);
    auto* view = new OffsetView(document, std::move(*projection), this);
    layout->addWidget(view, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto* advance = buttons->addButton(QStringLiteral("从目标继续预览"), QDialogButtonBox::ActionRole);
    advance->setObjectName(QStringLiteral("componentAdvance"));
    advance->setAutoDefault(false);
    advance->setToolTip(QStringLiteral("本步预检通过后可把目标作为下一步起点，不修改工作板。"));
    auto* reset = buttons->addButton(QStringLiteral("重置预览"), QDialogButtonBox::ResetRole);
    reset->setObjectName(QStringLiteral("componentReset"));
    reset->setAutoDefault(false);
    auto* copper = new CopperCheck(std::move(original), std::move(document), index, std::move(network), advance, this);
    layout->addWidget(copper);
    auto* note = new QLabel(QStringLiteral("蓝虚线为本步起点，黄色为目标，十字为原点。显示所有图层，文字用近似框。自由走线不跟随。\n"
        "零变化不代表安全。不查移动路径或制造间距，不做 DRC。关闭即丢弃全部试摆，不修改板图。"), this);
    note->setWordWrap(true);
    layout->addWidget(note);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    auto showBase = [=] {
        const auto& base = copper->base();
        undo->setText(QStringLiteral("撤销试摆 (%1)").arg(base.steps()));
        redo->setText(QStringLiteral("重做试摆 (%1)").arg(base.redoSteps()));
        undo->setEnabled(base.canUndo());
        redo->setEnabled(base.canRedo());
        const auto& c = base.document()->components.at(m_selected);
        const auto offset = c.origin - instances->openingOrigin(m_selected);
        const auto angle = 90 * base.netQuarterTurns(m_selected);
        instances->updateMark(m_selected, !offset.isNull() || angle != 0);
        const auto prefix = base.steps()
            ? QStringLiteral("全板已试摆 %1 步 · 本件累计位移 (%2, %3) mil，逆时针 %4° · 本步")
                .arg(base.steps()).arg(int(offset.x())).arg(int(offset.y())).arg(angle)
            : QString{};
        origin->setText(prefix + QStringLiteral("原点：(%1, %2) mil  ·  %3 个模型图元  ·  X 向右，Y 向上")
            .arg(int(c.origin.x())).arg(int(c.origin.y())).arg(view->memberCount()));
        if (!anchors) return;
        auto label = [](const ComponentLabel& anchor, const QString& text) {
            const auto state = anchor.visible ? QStringLiteral("显示") : QStringLiteral("隐藏");
            return QStringLiteral("(%1, %2) %3%4").arg(int(anchor.position.x())).arg(int(anchor.position.y()))
                .arg(state, text.isEmpty() ? QStringLiteral("、空文本") : QString());
        };
        anchors->setText(QStringLiteral("原板第 %1 行 · 标号 %2 · 备注 %3")
            .arg(c.sourceLine).arg(label(c.designatorLabel, c.designator), label(c.commentLabel, c.comment)));
    };
    auto refresh = [=] {
        target->setText(view->preview(dx->text(), dy->text(), turns->currentIndex(), limits));
        labels->setText(view->targetLabels(copper->base().document()->components.at(m_selected)));
        copper->setPose(view->delta(), turns->currentIndex());
    };
    auto showSelection = [=] {
        const auto& board = copper->base().document();
        auto next = componentProjection(*board, m_selected);
        if (!next) { reject(); return; }
        view->setBase(board, std::move(*next));
        {
            const QSignalBlocker blockX(dx), blockY(dy), blockTurns(turns);
            dx->setText(QStringLiteral("0"));
            dy->setText(QStringLiteral("0"));
            turns->setCurrentIndex(0);
        }
        showBase();
        refresh();
    };
    connect(instance, &QComboBox::currentIndexChanged, this, [=](int row) {
        if (row < 0 || !copper->selectComponent(instance->itemData(row).toLongLong())) {
            const QSignalBlocker block(instance);
            instance->setCurrentIndex(m_selected);
            return;
        }
        m_selected = row;
        showSelection();
    });
    auto showStep = [=](int row) {
        if (row < 0) { reject(); return; }
        {
            const QSignalBlocker block(instance);
            m_selected = row;
            instance->setCurrentIndex(row);
        }
        showSelection();
        dx->selectAll();
        dx->setFocus();
    };
    connect(advance, &QPushButton::clicked, this, [=] {
        if (copper->advance()) showStep(m_selected);
    });
    connect(reset, &QPushButton::clicked, this, [=] {
        copper->reset();
        instances->clearMarks();
        showStep(int(index));
    });
    auto replay = [=](bool forward) {
        if (forward ? copper->redo() : copper->undo())
            showStep(instance->findData(copper->base().componentLine()));
    };
    connect(undo, &QPushButton::clicked, this, [replay] { replay(false); });
    connect(redo, &QPushButton::clicked, this, [replay] { replay(true); });
    showBase();
    connect(turns, &QComboBox::currentIndexChanged, this, refresh);
    connect(dx, &QLineEdit::textChanged, this, refresh);
    connect(dy, &QLineEdit::textChanged, this, refresh);
    refresh();
    dx->selectAll();
    dx->setFocus();
}
}
