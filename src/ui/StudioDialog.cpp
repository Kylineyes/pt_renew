#include "ui/StudioDialog.h"
#include "application/BoardEditSession.h"
#include "ui/StudioViewport.h"
#include "geometry/BoardGeometry.h"
#include "ui/BoardRenderer.h"
#include "ui/NetlistBrowser.h"
#include "geometry/CopperConnectivity.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QSplitter>
#include <QWheelEvent>
#include "application/Version.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QPlainTextEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace pt {

class StudioCanvas final : public QWidget {
    Q_OBJECT
public:
    explicit StudioCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("studioCanvas"));
        setMinimumSize(520, 340);
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        m_blink.setInterval(500);
        connect(&m_blink,&QTimer::timeout,this,[this] {
            if (!canBlink()) { stopBlink(); return; }
            m_crossVisible=!m_crossVisible;
            update();
        });
        m_scroll.setInterval(30);
        connect(&m_scroll,&QTimer::timeout,this,[this] {
            const auto step = StudioViewport::edgePan(m_pointer,size());
            if (!m_autoPan || !hasFocus() || !isVisible() || m_panStart || step.isNull()
                || (!m_start && m_path.isEmpty() && m_corners.isEmpty())) {
                m_scroll.stop();
                return;
            }
            const auto previous = m_view.unproject(m_pointer);
            m_view.pan(step);
            if (previous == m_view.unproject(m_pointer)) m_scroll.stop();
            m_hover = boardPoint(m_pointer);
            update();
        });
    }
    bool questionDelete() const { return m_questionDelete; }
    ViaPolicy viaPolicy() const { return m_viaPolicy; }
    void settings(const QStringList& presets={}) {
        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("画布设置"));
        dialog.setObjectName(QStringLiteral("viewSettings"));
        auto* form = new QFormLayout(&dialog);
        auto* style = new QComboBox(&dialog);
        style->setObjectName(QStringLiteral("cursorStyle"));
        style->addItems({QStringLiteral("箭头"),QStringLiteral("小十字"),QStringLiteral("全屏十字")});
        style->setCurrentIndex(m_cursorStyle);
        auto* flash=new QCheckBox(QStringLiteral("闪烁吸附十字"),&dialog);
        flash->setObjectName(QStringLiteral("flashCursor"));
        flash->setChecked(m_flashCursor);
        flash->setEnabled(m_cursorStyle!=0);
        connect(style,&QComboBox::currentIndexChanged,flash,[flash](int i) { flash->setEnabled(i!=0); });
        auto* cursors=new QHBoxLayout;
        cursors->addWidget(style,1);
        cursors->addWidget(flash);
        form->addRow(QStringLiteral("光标"),cursors);
        auto* pan = new QCheckBox(QStringLiteral("取点时边缘自动平移"),&dialog);
        pan->setObjectName(QStringLiteral("autoPan"));
        pan->setChecked(m_autoPan);
        form->addRow(pan);
        auto* autoVia=new QCheckBox(QStringLiteral("连续布线换层时自动加孔（关闭后只复用已有贯穿孔）"),&dialog);
        autoVia->setObjectName(QStringLiteral("autoVia"));
        autoVia->setChecked(m_viaPolicy==ViaPolicy::AutoPlace);
        form->addRow(autoVia);
        auto* ask = new QCheckBox(QStringLiteral("删除单个对象前询问"), &dialog);
        ask->setObjectName(QStringLiteral("questionDelete"));
        ask->setChecked(m_questionDelete);
        form->addRow(ask);
        auto* snap = new QSpinBox(&dialog);
        snap->setObjectName(QStringLiteral("snapGridMil"));
        snap->setRange(1, 1000);
        snap->setValue(m_grid);
        form->addRow(QStringLiteral("吸附网格 (mil)"), snap);
        auto* spacing = new QSpinBox(&dialog);
        spacing->setObjectName(QStringLiteral("visibleGridMil"));
        spacing->setRange(0, 1000);
        spacing->setSpecialValueText(QStringLiteral("跟随吸附网格"));
        spacing->setValue(m_visibleGrid);
        form->addRow(QStringLiteral("显示网格 (mil)"), spacing);
        auto* show = new QCheckBox(QStringLiteral("显示网格线（间隔不足 5 像素时自动隐藏）"), &dialog);
        show->setObjectName(QStringLiteral("showGridLines"));
        show->setChecked(m_showGrid);
        form->addRow(show);
        auto* quality=new QHBoxLayout;
        QMap<PrimitiveKind,QCheckBox*> drafts;
        const auto addQuality=[&](PrimitiveKind kind, const QString& title, const char* name) {
            auto* box=new QCheckBox(title,&dialog);
            box->setObjectName(QString::fromLatin1(name));
            box->setChecked(m_draft.contains(kind));
            drafts.insert(kind,box);
            quality->addWidget(box);
        };
        addQuality(PrimitiveKind::Arc,QStringLiteral("弧"),"draftArc");
        addQuality(PrimitiveKind::Fill,QStringLiteral("填充"),"draftFill");
        addQuality(PrimitiveKind::Pad,QStringLiteral("焊盘"),"draftPad");
        addQuality(PrimitiveKind::Text,QStringLiteral("文字"),"draftText");
        addQuality(PrimitiveKind::Track,QStringLiteral("走线"),"draftTrack");
        addQuality(PrimitiveKind::Via,QStringLiteral("过孔"),"draftVia");
        form->addRow(QStringLiteral("草图重绘"),quality);
        form->addRow(new QLabel(QStringLiteral("勾选后只画中心线或外框，不改变板图、命中范围或输出。"),&dialog));
        const auto labelControl = [&](const QString& title, const QString& id, int value) {
            auto* size = new QSpinBox(&dialog);
            size->setObjectName(id);
            size->setRange(0, 1000);
            size->setSpecialValueText(QStringLiteral("隐藏"));
            size->setValue(value);
            form->addRow(title, size);
            return size;
        };
        auto* designator = labelControl(QStringLiteral("位号字高 (mil)"), "designatorHeight", m_designatorHeight);
        auto* comment = labelControl(QStringLiteral("备注字高 (mil)"), "commentHeight", m_commentHeight);
        auto* labelColor = new QComboBox(&dialog);
        labelColor->setObjectName(QStringLiteral("componentLabelColor"));
        labelColor->addItems({QStringLiteral("浅色"), QStringLiteral("同侧丝印色"), QStringLiteral("同侧铜色")});
        labelColor->setCurrentIndex(m_labelColor);
        form->addRow(QStringLiteral("元件标注"), labelColor);
        form->addRow(new QLabel(QStringLiteral("字高为 0 时隐藏。标注仅在画布显示，不生成丝印或铜。"), &dialog));
        auto colors = m_colors;
        auto* target = new QComboBox(&dialog);
        target->setObjectName(QStringLiteral("colorTarget"));
        for (int i : {1,2,3,4,5,6,7,8,11,12,13}) target->addItem(layerName(i),i);
        target->addItem(QStringLiteral("画板背景"),0);
        target->addItem(QStringLiteral("网格"),14);
        target->addItem(QStringLiteral("飞线"),15);
        target->addItem(QStringLiteral("网络高亮"),16);
        target->setCurrentIndex(target->findData(m_layer));
        form->addRow(QStringLiteral("配色对象"),target);
        auto* pick = new QPushButton(&dialog);
        pick->setObjectName(QStringLiteral("colorPick"));
        form->addRow(pick);
        auto* reset = new QPushButton(QStringLiteral("恢复全部默认配色"),&dialog);
        reset->setObjectName(QStringLiteral("colorsReset"));
        form->addRow(reset);
        const auto preview = [&] {
            const auto color = colors.value(target->currentData().toInt());
            QPixmap sample(30,16); sample.fill(color);
            pick->setIcon(QIcon(sample));
            pick->setText(QStringLiteral("选颜色 · ") + color.name());
        };
        connect(target,&QComboBox::currentIndexChanged,&dialog,preview);
        connect(reset,&QPushButton::clicked,&dialog,[&] { colors = defaults(); preview(); });
        connect(pick,&QPushButton::clicked,&dialog,[&] {
            const auto key = target->currentData().toInt();
            const auto color = QColorDialog::getColor(colors.value(key),&dialog,QStringLiteral("选择显示颜色"),QColorDialog::DontUseNativeDialog);
            if (color.isValid()) colors.insert(key,color);
            preview();
        });
        preview();
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,&dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("应用"));
        if (!presets.isEmpty()) {
            const QMap<QString,QCheckBox*> toggles{{"SOA",pan},{"SOV",autoVia},{"SOF",flash},{"SOQ",ask}};
            const QMap<QString,PrimitiveKind> qualityKeys{{"SRA",PrimitiveKind::Arc},{"SRF",PrimitiveKind::Fill},
                {"SRP",PrimitiveKind::Pad},{"SRS",PrimitiveKind::Text},{"SRT",PrimitiveKind::Track},{"SRV",PrimitiveKind::Via}};
            for (const auto& option : presets) {
                const auto field=option.left(3), value=option.mid(3);
                if (toggles.contains(field)) toggles.value(field)->setChecked(value=="ON");
                else if (qualityKeys.contains(field)) drafts.value(qualityKeys.value(field))->setChecked(value=="D");
                else if (field=="SOC") style->setCurrentIndex(value=="L" ? 2 : value=="S" ? 1 : 0);
                else if (field=="SCL") labelColor->setCurrentIndex(value=="C" ? 2 : 1);
                else if (field=="SSD" || field=="SSC") (field=="SSD" ? designator : comment)->setValue(value.toInt());
                else if (field=="SCD" || field=="SCC") {
                    auto* size=field=="SCD" ? designator : comment;
                    if (value=="H") size->setValue(0);
                    else if (!size->value()) size->setValue(60);
                } else return;
            }
            buttons->button(QDialogButtonBox::Ok)->setAutoDefault(false);
            buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
            dialog.setWindowTitle(QStringLiteral("画布设置 · 宏预填 %1 项，应用后生效").arg(presets.size()));
        }
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        form->addRow(buttons);
        if (dialog.exec()!=QDialog::Accepted) return;
        m_colors = colors;
        m_draft.clear();
        for (auto it=drafts.cbegin(); it!=drafts.cend(); ++it) if (it.value()->isChecked()) m_draft.insert(it.key());
        m_designatorHeight = designator->value();
        m_commentHeight = comment->value();
        m_labelColor = labelColor->currentIndex();
        m_viaPolicy=autoVia->isChecked() ? ViaPolicy::AutoPlace : ViaPolicy::ExistingOnly;
        m_autoPan = pan->isChecked();
        m_questionDelete = ask->isChecked();
        m_showGrid = show->isChecked();
        m_visibleGrid = spacing->value();
        if (snap->value() != m_grid) emit snapGridRequested(snap->value());
        m_cursorStyle = style->currentIndex();
        m_flashCursor=flash->isChecked();
        endPan();
        updateBlink();
        update();
    }
    void setDocument(const StudioDocument& document, int layer, quint64 revision, std::optional<QPoint> start = {}) {
        if (m_revision != revision) m_path.clear();
        if (m_revision != revision || m_layer != layer) {
            clearSelection();
            m_corners.clear();
        }
        m_revision = revision;
        if (document.width != m_document.width || document.height != m_document.height) resetOrigin();
        m_document = document;
        configureView();
        m_layer = layer;
        m_start = start;
        update();
    }
    void highlight(const std::shared_ptr<const BoardDocument>& board, const QList<qsizetype>& indices) {
        m_highlight.clear();
        if (board) {
            for (const auto i : indices) if (i >= 0 && i < board->pads.size()) m_highlight.append(board->pads.at(i));
        }
        update();
    }
    void setAirwires(QList<QLineF> wires) { m_airwires = std::move(wires); update(); }
    void centerOn(QPointF p) {
        m_view.centerOn(p);
        viewChanged();
    }
    qsizetype selectedRow() const { return m_hits.isEmpty() ? -1 : m_hits.first(); }
    std::optional<StudioHole> selectedPad() const {
        if (m_hits.isEmpty()) return {};
        const auto obj = m_document.item(m_hits.first());
        if (obj) if (const auto* h=std::get_if<StudioHole>(&*obj); h && !h->via) return *h;
        return {};
    }
    void setBlockTool(bool on) { m_blockTool = on; }
    void setOutlineTool(bool active) {
        m_outlineTool = active;
        m_corners.clear();
        update();
    }
    void setSelecting(bool enabled) {
        m_selecting = enabled;
        clearSelection();
    }
    void setBend(int radius, int width) { m_bend = radius; m_bendWidth = width; update(); }
    void setRouting(bool routing, int grid, bool continuous) {
        if (!continuous || grid != m_grid) m_path.clear();
        m_continuous = continuous;
        m_routing = routing || continuous;
        m_grid = grid;
        m_hover.reset();
        stopBlink();
        update();
    }
    QPoint boardPoint(QPoint point) const {
        const auto raw = m_view.unproject(point).toPoint();
        return m_document.snap(raw, m_layer, m_routing ? qBound(5, qRound(9 / m_view.scale()), 60) : -1, m_grid);
    }
    void resetOrigin() { m_view.setOrigin({}); m_view.setRelative(false); update(); }
    void macroGrid(int mil) { m_visibleGrid=mil; m_showGrid=true; update(); }
    void jumpOrigin() { centerOn(m_view.absolute({})); }
    void jump(NetlistBrowser* network, std::shared_ptr<const BoardDocument> board, const QString& preset={}) {
        const auto kind=preset.section(':',0,0);
        const auto query=preset.mid(2);
        const bool named=!kind.isEmpty() && kind!="L";
        QDialog dialog(this);
        dialog.setObjectName(QStringLiteral("studioJump"));
        const auto active = network->activeFor(board.get());
        connect(network, &NetlistBrowser::activeNetlistChanged, &dialog, &QDialog::reject);
        dialog.setWindowTitle(QStringLiteral("跳转 · mil"));
        auto* form = new QFormLayout(&dialog);
        auto* search = new QLineEdit(&dialog);
        search->setObjectName(QStringLiteral("jumpSearch"));
        search->setClearButtonEnabled(true);
        search->setPlaceholderText(QStringLiteral("按网络名、元件、引脚或文字筛选"));
        form->addRow(QStringLiteral("查找"), search);
        auto* targets = new QComboBox(&dialog);
        auto* source = new QStandardItemModel(&dialog);
        targets->setModel(source);
        targets->setObjectName(QStringLiteral("jumpTargets"));
        if (!named) {
            targets->addItem(QStringLiteral("输入坐标"));
            targets->addItem(QStringLiteral("板图原点"),QPoint());
        } else {
            search->setText(query);
            search->setReadOnly(true);
            search->setClearButtonEnabled(false);
        }
        const auto matches=[&](const QString& type,const QString& value) {
            return !named || (type==kind && query.compare(value,Qt::CaseInsensitive)==0);
        };
        const auto addPin=[&](const QString& name,QPoint position) {
            if (matches("P",name)) targets->addItem(name,position);
        };
        for (const auto& p : m_document.parts) {
            const auto ref = p.designator();
            if (matches("C",ref)) targets->addItem(ref,p.origin);
            if (p.definition) {
                const auto geometry = p.placed();
                for (const auto& pin : geometry.pads) addPin(ref + '-' + pin.name,pin.center.toPoint());
            } else {
                addPin(ref + "-1",p.origin);
                addPin(ref + "-2",p.second());
            }
        }
        for (const auto& h : m_document.holes) {
            if (named && (h.via || !matches("P",h.name))) continue;
            targets->addItem((h.via ? QStringLiteral("过孔") : QStringLiteral("焊盘 ")+h.name) +
                QStringLiteral(" (%1,%2)").arg(h.center.x()).arg(h.center.y()), h.center);
        }
        for (const auto& text : m_document.texts) if (matches("S",text.value))
            targets->addItem(QStringLiteral("文字 ") + text.value,text.position);
        if (active && board->workingRevision == m_revision) {
            for (const auto& net : network->mapping().nets) {
                if (!matches("N",net.name)) continue;
                for (const auto index : net.uniquePads) {
                    const auto& pad = board->pads.at(index);
                    if (pad.layer != 13 && pad.layer != m_layer) continue;
                    const auto ref = board->components.at(pad.source.component).designator;
                    targets->addItem(QStringLiteral("网络 %1 · %2-%3").arg(net.name, ref, pad.name), pad.center.toPoint());
                }
            }
            form->addRow(new QLabel(QStringLiteral("网络仅列当前铜层可见、归属唯一的引脚。"), &dialog));
        }
        auto* filter = new QSortFilterProxyModel(&dialog);
        filter->setSourceModel(source);
        filter->setFilterCaseSensitivity(Qt::CaseInsensitive);
        targets->setModel(filter);
        targets->setMinimumContentsLength(30);
        targets->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        form->addRow(QStringLiteral("目标"),targets);
        auto* relative = new QCheckBox(QStringLiteral("相对坐标 · 原点 (%1, %2)").arg(m_view.origin().x()).arg(m_view.origin().y()),&dialog);
        relative->setChecked(m_view.relative());
        form->addRow(relative);
        auto* x = new QSpinBox(&dialog);
        auto* y = new QSpinBox(&dialog);
        x->setObjectName(QStringLiteral("jumpX")); y->setObjectName(QStringLiteral("jumpY"));
        form->addRow(QStringLiteral("X"),x); form->addRow(QStringLiteral("Y"),y);
        const auto setCoordinates = [&](QPoint p) {
            const auto origin = relative->isChecked() ? m_view.origin() : QPoint();
            x->setRange(-origin.x(),m_document.width-origin.x());
            y->setRange(-origin.y(),m_document.height-origin.y());
            x->setValue(p.x()-origin.x()); y->setValue(p.y()-origin.y());
        };
        setCoordinates(m_hover.value_or(QPoint()));
        const auto syncTarget = [&] {
            const bool manual = targets->currentIndex() >= 0 && !targets->currentData().isValid();
            x->setEnabled(manual);
            y->setEnabled(manual);
            if (targets->currentData().isValid()) setCoordinates(targets->currentData().toPoint());
        };
        connect(targets, &QComboBox::currentIndexChanged, &dialog, syncTarget);
        connect(relative,&QCheckBox::toggled,&dialog,[&](bool on) {
            setCoordinates(QPoint(x->value(),y->value()) + (on ? QPoint() : m_view.origin()));
        });
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("居中"));
        connect(search, &QLineEdit::textChanged, &dialog, [&](const QString& term) {
            filter->setFilterFixedString(term.trimmed());
            targets->setCurrentIndex(targets->count() ? 0 : -1);
            buttons->button(QDialogButtonBox::Ok)->setEnabled(targets->count() > 0);
            syncTarget();
        });
        if (named) {
            targets->setCurrentIndex(targets->count() ? 0 : -1);
            syncTarget();
            buttons->button(QDialogButtonBox::Ok)->setEnabled(targets->count()>0);
            form->addRow(new QLabel(targets->count() ? QStringLiteral("请核对同类完整匹配目标后再居中。")
                : QStringLiteral("没有同类完整匹配目标，不能居中。"),&dialog));
        } else if (kind=="L") {
            const auto p=m_view.absolute({query.section(':',0,0).toInt(),query.section(':',1).toInt()});
            if (!QRectF(0,0,m_document.width,m_document.height).contains(p)) {
                buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
                form->addRow(new QLabel(QStringLiteral("宏坐标超出画板范围，请取消并修正宏。"),&dialog));
                targets->setCurrentIndex(-1);
                targets->setEnabled(false);
                search->setEnabled(false);
                relative->setEnabled(false);
                syncTarget();
            } else setCoordinates(p);
        }
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        form->addRow(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        const auto revision = m_revision;
        if (dialog.exec()!=QDialog::Accepted || revision!=m_revision || targets->currentIndex() < 0
            || active != network->activeFor(board.get())) return;
        m_view.setRelative(relative->isChecked());
        centerOn(m_view.absolute({x->value(),y->value()}));
    }
    void cancelOperation() {
        m_path.clear();
        m_corners.clear();
        clearSelection();
        emit cancelRequested();
    }
    void fit() { m_view.fit(); viewChanged(); }
    void zoom(qreal factor) { m_view.zoomBy(factor); viewChanged(); }
signals:
    void jumpRequested();
    void snapGridRequested(int mil);
    void zoomChanged(qreal percent);
    void polylineRequested(QList<StudioVertex> path);
    void outlineRequested(QList<QPoint> points);
    void pointPicked(QPoint point);
    void moveRequested(qsizetype row, quint64 revision, QPoint delta);
    void editRequested(qsizetype row, quint64 revision);
    void deleteRequested(qsizetype row, quint64 revision);
    void cancelRequested();
protected:
    void keyPressEvent(QKeyEvent* event) override {
        if (m_continuous && !m_path.isEmpty()) {
            if (event->key() == Qt::Key_Backspace) { m_path.removeLast(); update(); return; }
            if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
                emit polylineRequested(m_path);
                return;
            }
        }
        if (m_outlineTool && !m_corners.isEmpty()) {
            if (event->key() == Qt::Key_Backspace) { m_corners.removeLast(); update(); return; }
            if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
                emit outlineRequested(m_corners);
                return;
            }
        }
        if (event->key() == Qt::Key_Escape) {
            cancelOperation();
            event->accept();
            return;
        }
        if (m_dragStart) return;
        if (!m_hits.isEmpty() && event->key() == Qt::Key_Tab && event->modifiers() == Qt::ControlModifier) {
            m_hits.append(m_hits.takeFirst());
            update();
            return;
        }
        if (!m_hits.isEmpty() && event->key() == Qt::Key_E && !event->modifiers()) {
            if (!event->isAutoRepeat()) emit editRequested(m_hits.first(), m_revision);
            return;
        }
        if (!m_hits.isEmpty() && event->key() == Qt::Key_Delete && !event->modifiers()) {
            if (!event->isAutoRepeat()) emit deleteRequested(m_hits.first(), m_revision);
            return;
        }
        if (event->matches(QKeySequence::ZoomIn) || event->key() == Qt::Key_F6) { zoom(1.25); return; }
        if (event->matches(QKeySequence::ZoomOut) || event->key() == Qt::Key_F5) { zoom(0.8); return; }
        if (event->key() == Qt::Key_0 && event->modifiers() == Qt::ControlModifier) { fit(); return; }
        if (!event->modifiers()) {
            switch (event->key()) {
            case Qt::Key_O:
                if (m_hover && QRectF(0,0,m_document.width,m_document.height).contains(*m_hover)) m_view.setOrigin(*m_hover);
                update(); return;
            case Qt::Key_A: m_view.setRelative(!m_view.relative()); update(); return;
            case Qt::Key_J: emit jumpRequested(); return;
            case Qt::Key_Home: centerOn(m_view.absolute({})); return;
            case Qt::Key_Left: m_view.pan({48, 0}); break;
            case Qt::Key_Right: m_view.pan({-48, 0}); break;
            case Qt::Key_Up: m_view.pan({0, 48}); break;
            case Qt::Key_Down: m_view.pan({0, -48}); break;
            default: QWidget::keyPressEvent(event); return;
            }
            viewChanged();
            return;
        }
        QWidget::keyPressEvent(event);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), palette().base());
        painter.setRenderHint(QPainter::Antialiasing);
        const auto scale = m_view.scale();
        const auto board = m_view.boardRect();
        QPainterPath perimeter;
        const auto corners = m_document.perimeter();
        perimeter.moveTo(m_view.project(corners.first()));
        for (qsizetype i = 1; i < corners.size(); ++i) perimeter.lineTo(m_view.project(corners.at(i)));
        perimeter.closeSubpath();
        painter.fillPath(perimeter, layerColor(0));
        painter.setPen(QPen(layerColor(11), 1.4));
        painter.drawPath(perimeter);
        painter.save();
        painter.setClipPath(perimeter);
        painter.setPen(QPen(layerColor(14), 1));
        const int spacing = m_visibleGrid ? m_visibleGrid : m_grid;
        const bool drawGrid = m_showGrid && scale * spacing >= 5;
        if (drawGrid) {
            const auto low = m_view.unproject(rect().bottomLeft());
            const auto high = m_view.unproject(rect().topRight());
            const int firstX = qMax(0, qFloor(low.x() / spacing) * spacing);
            const int firstY = qMax(0, qFloor(low.y() / spacing) * spacing);
            for (int x = firstX; x <= m_document.width && x <= high.x() + spacing; x += spacing) {
                const auto px = board.left() + x * scale;
                painter.drawLine(QPointF(px, board.top()), QPointF(px, board.bottom()));
            }
            for (int y = firstY; y <= m_document.height && y <= high.y() + spacing; y += spacing) {
                const auto py = board.bottom() - y * scale;
                painter.drawLine(QPointF(board.left(), py), QPointF(board.right(), py));
            }
        }
        const auto map = [&](QPoint p) { return QPointF(board.left() + p.x() * scale, board.bottom() - p.y() * scale); };
        for (const auto& z : m_document.zones) {
            if (z.layer == 12) {
                painter.save();
                painter.setPen(QPen(layerColor(12), 2, Qt::DashLine));
                painter.setBrush(QBrush(layerColor(12), Qt::BDiagPattern));
                painter.drawRect(QRectF(map(z.low), map(z.high)).normalized());
                painter.restore();
                continue;
            }
            if (!visibleArtwork(z.layer,m_layer)) continue;
            auto color = layerColor(z.layer);
            color.setAlpha(175);
            const auto box=QRectF(map(z.low),map(z.high)).normalized();
            if (m_draft.contains(PrimitiveKind::Fill)) {
                painter.setPen(QPen(color,0));
                painter.drawRect(box);
            } else painter.fillRect(box,color);
        }
        for (const auto& track : m_document.tracks) {
            if (!visibleArtwork(track.layer,m_layer)) continue;
            painter.setPen(QPen(layerColor(track.layer),m_draft.contains(PrimitiveKind::Track) ? 0 : qMax<qreal>(2,track.width*scale)));
            painter.drawLine(map(track.start), map(track.end));
        }
        auto ring = [&](QPoint p, int diameter, int drill, QColor color) {
            if (m_draft.contains(PrimitiveKind::Pad)) {
                painter.setPen(QPen(color,0)); painter.setBrush(Qt::NoBrush);
            } else {
                painter.setPen(Qt::NoPen); painter.setBrush(color);
            }
            painter.drawEllipse(map(p), diameter * scale / 2, diameter * scale / 2);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(17, 21, 28));
            painter.drawEllipse(map(p), drill * scale / 2, drill * scale / 2);
            painter.setBrush(Qt::NoBrush);
        };
        QTransform boardTransform;
        boardTransform.translate(board.left(), board.bottom());
        boardTransform.scale(scale, -scale);
        for (const auto& h : m_document.holes) {
            if (!h.visibleOn(m_layer)) continue;
            const QColor color = layerColor(h.layer);
            const auto outline=boardTransform.map(padOutline(h.pad()));
            if (m_draft.contains(h.via ? PrimitiveKind::Via : PrimitiveKind::Pad)) painter.strokePath(outline,QPen(color,0));
            else painter.fillPath(outline,color);
            if (h.drill) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(17, 21, 28));
                painter.drawEllipse(map(h.center), h.drill * scale / 2, h.drill * scale / 2);
                painter.setBrush(Qt::NoBrush);
            }
            if (!h.via && h.name != QStringLiteral("P")) {
                painter.setPen(color);
                painter.drawText(map(h.center) + QPointF(h.diameter * scale / 2 + 3, 0), h.name);
            }
        }
        for (const auto& part : m_document.parts) {
            if (part.definition) {
                const auto geometry = part.placed();
                painter.save();
                painter.setWorldTransform(boardTransform);
                drawBoard(painter, geometry, {m_layer, overlayFor(m_layer), 13},m_colors,m_draft);
                painter.restore();
                continue;
            }
            const auto a = map(part.origin), b = map(part.second());
            if (m_layer == 1) {
                painter.setPen(QPen(QColor(202, 207, 223), 2));
                painter.drawLine(a, b);
            }
            ring(part.origin, 80, 30, layerColor(13));
            ring(part.second(), 80, 30, layerColor(13));
        }
        for (const auto& a : m_document.arcs) {
            if (a.layer != 13 && !visibleArtwork(a.layer,m_layer)) continue;
            const auto color = layerColor(a.layer);
            painter.setPen(QPen(color, m_draft.contains(PrimitiveKind::Arc) ? 0 : qMax(2.0, a.width * scale), Qt::SolidLine, Qt::RoundCap));
            painter.drawPath(boardTransform.map(arcCenterline(a.arc())));
        }
        for (const auto& text : m_document.texts) {
            if (!text.visibleOn(m_layer)) continue;
            if (m_draft.contains(PrimitiveKind::Text)) {
                painter.setPen(QPen(layerColor(text.layer),0));
                painter.drawRect(boardTransform.mapRect(text.bounds()));
                continue;
            }
            QPainterPath glyphs;
            glyphs.addText(QPointF(), boardTextFont(), text.value);
            const auto ink = glyphs.boundingRect();
            if (ink.isEmpty()) continue;
            painter.save();
            painter.translate(map(text.position));
            painter.scale(text.mirrored ? -scale : scale, -scale);
            painter.rotate(text.direction * 90);
            QTransform normalize;
            normalize.scale(text.advance() / ink.width(), -text.height / ink.height());
            normalize.translate(-ink.left(), -ink.bottom());
            const auto color = layerColor(text.layer);
            painter.setPen(QPen(color, text.stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(color);
            painter.drawPath(normalize.map(glyphs));
            painter.restore();
        }
        if (overlayFor(m_layer) && (m_designatorHeight || m_commentHeight)) {
            painter.save();
            painter.setPen(m_labelColor == 0 ? QColor(220,225,232) : layerColor(m_labelColor == 1 ? overlayFor(m_layer) : m_layer));
            auto font = painter.font();
            const auto label = [&](const QString& value, int mil, QPointF anchor, bool below) {
                if (!mil || value.isEmpty()) return;
                font.setPixelSize(qBound(8, qRound(scale * mil), 120));
                painter.setFont(font);
                const auto metrics = painter.fontMetrics();
                painter.drawText(anchor + QPointF(6, below ? metrics.ascent()+5 : -metrics.descent()-5), value);
            };
            for (const auto& part : m_document.parts) {
                if (m_layer != (part.flipped ? 6 : 1)) continue;
                const auto anchor = part.definition ? map(part.origin) : (map(part.origin)+map(part.second()))/2;
                label(part.designator(), m_designatorHeight, anchor, false);
                label(part.definition ? part.comment : QStringLiteral("R"), m_commentHeight, anchor, true);
            }
            painter.restore();
        }
        if (!m_airwires.isEmpty()) {
            painter.save();
            painter.setPen(QPen(layerColor(15), 1.5, Qt::DashLine));
            for (const auto& wire : m_airwires)
                painter.drawLine(m_view.project(wire.p1()), m_view.project(wire.p2()));
            painter.restore();
        }
        if (!m_highlight.isEmpty()) {
            painter.save();
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(layerColor(16), 2));
            for (const auto& pin : m_highlight) {
                if (pin.layer != m_layer && pin.layer != 13) continue;
                painter.drawEllipse(m_view.project(pin.center), 4 + pin.width * scale / 2, 4 + pin.height * scale / 2);
            }
            painter.restore();
        }
        if (!m_path.isEmpty()) {
            painter.save();
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(255,220,77),2));
            painter.drawEllipse(map(m_path.first().point),4,4);
            for (qsizetype i = 1; i < m_path.size(); ++i) {
                const auto& a = m_path.at(i-1);
                const auto& b = m_path.at(i);
                painter.setPen(QPen(layerColor(b.layer),3,Qt::DashLine));
                painter.drawLine(map(a.point),map(b.point));
                if (a.layer != b.layer) {
                    painter.setPen(QPen(QColor(93,209,180),2));
                    painter.drawEllipse(map(a.point),7,7);
                }
            }
            if (m_hover) {
                painter.setPen(QPen(QColor(255,220,77),2,Qt::DotLine));
                painter.drawLine(map(m_path.last().point),map(*m_hover));
            }
            painter.restore();
        }
        if (m_start) {
            painter.setPen(QPen(QColor(255, 220, 77), 2, Qt::DashLine));
            painter.drawEllipse(map(*m_start), 5, 5);
            if (m_blockTool && m_hover) painter.drawRect(QRectF(map(*m_start), map(*m_hover)).normalized());
            if (m_routing && m_hover) {
                const auto arc = roundedBend(*m_start,*m_hover,m_bend,m_bendWidth,m_layer);
                if (arc) {
                    painter.drawLine(map(*m_start), map({arc->center.x(),m_start->y()}));
                    painter.drawPath(boardTransform.map(arcCenterline(arc->arc())));
                    painter.drawLine(map({m_hover->x(),arc->center.y()}),map(*m_hover));
                } else {
                    if (m_bend && m_start->x() != m_hover->x() && m_start->y() != m_hover->y())
                        painter.setPen(QPen(Qt::red,2,Qt::DashLine));
                    const auto corner = map({m_hover->x(), m_start->y()});
                    painter.drawLine(map(*m_start), corner);
                    painter.drawLine(corner, map(*m_hover));
                }
            }
        }
        painter.restore();
        if (!m_hits.isEmpty()) {
            const auto bounds = m_document.itemBounds(m_hits.first()).translated(m_delta);
            const auto pixels = QRectF(m_view.project(bounds.topLeft()), m_view.project(bounds.bottomRight())).normalized();
            const auto valid = QRectF(0,0,m_document.width,m_document.height).contains(bounds);
            painter.setPen(QPen(valid ? QColor(255, 219, 93) : QColor(255, 85, 85), 2, Qt::DashLine));
            painter.drawRect(pixels.adjusted(-4,-4,4,4));
        }
        if (!m_corners.isEmpty()) {
            painter.setPen(QPen(QColor(252, 187, 40), 2, Qt::DashLine));
            QPolygonF draft;
            for (auto p : m_corners) {
                draft.append(map(p));
                painter.drawEllipse(map(p), 4, 4);
            }
            if (m_hover) draft.append(map(*m_hover));
            painter.drawPolyline(draft);
        }
        if (m_cursorStyle && m_crossVisible && m_hover && !m_panStart) {
            painter.setPen(QPen(QColor(68,211,218,185),1,Qt::DashLine));
            const auto p = m_view.project(*m_hover);
            const double length = m_cursorStyle == 1 ? 12.0 : qMax(width(),height());
            painter.drawLine(p-QPointF(length,0),p+QPointF(length,0));
            painter.drawLine(p-QPointF(0,length),p+QPointF(0,length));
        }
        painter.fillRect(QRect(0, 0, width(), 28), palette().base());
        painter.setPen(palette().text().color());
        QString caption = QStringLiteral("吸附 %1 mil · %2 · Y 向上").arg(m_grid).arg(drawGrid
            ? QStringLiteral("显示 %1 mil").arg(spacing)
            : m_showGrid ? QStringLiteral("网格过密隐藏") : QStringLiteral("网格已关"));
        if (m_continuous) caption+=m_viaPolicy==ViaPolicy::AutoPlace ? QStringLiteral(" · 换层自动加孔") : QStringLiteral(" · 换层只用已有孔");
        if (!m_draft.isEmpty()) caption+=QStringLiteral(" · 草图 %1 类").arg(m_draft.size());
        if (!m_path.isEmpty()) caption += QStringLiteral(" · 预览 %1 段（Enter 提交）").arg(m_path.size()-1);
        if (m_view.relative()) {
            const auto origin = m_view.project(m_view.origin());
            painter.setPen(QPen(QColor(255,192,74),2));
            painter.drawLine(origin-QPointF(9,0),origin+QPointF(9,0));
            painter.drawLine(origin-QPointF(0,9),origin+QPointF(0,9));
            painter.setPen(palette().text().color());
            caption += QStringLiteral(" · 相对原点 (%1, %2)").arg(m_view.origin().x()).arg(m_view.origin().y());
        } else caption += QStringLiteral(" · 绝对");
        if (m_hover) {
            const auto position = m_view.coordinates(*m_hover);
            caption += QStringLiteral(" · (%1, %2)").arg(position.x()).arg(position.y());
        }
        if (!m_hits.isEmpty()) caption += QStringLiteral(" · 清单第 %1 项 · 命中 %2 项 · 位移 (%3, %4)")
            .arg(m_hits.first()+1).arg(m_hits.size()).arg(m_delta.x()).arg(m_delta.y());
        painter.drawText(QRect(8, 2, width()-16, 26), Qt::AlignLeft | Qt::AlignVCenter, caption);
    }
    void resizeEvent(QResizeEvent*) override { configureView(); }
    void wheelEvent(QWheelEvent* event) override {
        if (m_panStart || !event->angleDelta().y()) return;
        m_view.zoomAt(m_view.zoom() * (event->angleDelta().y() > 0 ? 1.25 : 0.8), event->position());
        viewChanged();
        event->accept();
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (m_panStart) {
            m_view.pan(event->position() - *m_panStart);
            m_panStart = event->position();
            viewChanged();
            return;
        }
        if (m_dragStart) m_delta = dragDelta(event->position());
        m_pointer = event->position().toPoint();
        if (m_autoPan && hasFocus() && (m_start || !m_path.isEmpty() || !m_corners.isEmpty())
            && !StudioViewport::edgePan(m_pointer,size()).isNull()) {
            if (!m_scroll.isActive()) m_scroll.start();
        } else m_scroll.stop();
        m_hover = boardPoint(m_pointer);
        updateBlink();
        update();
    }
    void leaveEvent(QEvent* event) override {
        m_scroll.stop();
        m_hover.reset();
        stopBlink();
        update();
        QWidget::leaveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::MiddleButton) { endPan(); updateBlink(); update(); }
        if (event->button() != Qt::LeftButton || !m_dragStart) return;
        const auto delta = dragDelta(event->position());
        cancelDrag();
        if (!delta.isNull() && event->position().y() >= 28 && rect().contains(event->pos()))
            emit moveRequested(m_hits.first(), m_revision, delta);
    }
    void focusInEvent(QFocusEvent* event) override {
        QWidget::focusInEvent(event);
        updateBlink();
    }
    void focusOutEvent(QFocusEvent* event) override {
        stopBlink();
        cancelDrag();
        endPan();
        QWidget::focusOutEvent(event);
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (!m_selecting) { QWidget::mouseDoubleClickEvent(event); return; }
        mousePressEvent(event);
        if (m_dragStart && event->button() == Qt::LeftButton) {
            cancelDrag();
            emit editRequested(m_hits.first(), m_revision);
        }
    }
    void mousePressEvent(QMouseEvent* event) override {
        if (m_dragStart) return;
        if (event->button() == Qt::MiddleButton) {
            m_panStart = event->position();
            stopBlink();
            setCursor(Qt::ClosedHandCursor);
            return;
        }
        if (m_panStart || event->button() != Qt::LeftButton || event->position().y() < 28) return;
        if (m_continuous) {
            if (!m_view.boardRect().contains(event->position())) return;
            const auto p = boardPoint(event->position().toPoint());
            if (m_path.size() < 513 && (m_path.isEmpty() || m_path.last().point != p)) m_path.append({p,m_layer});
            update();
            return;
        }
        if (m_outlineTool) {
            const auto p = boardPoint(event->position().toPoint());
            if (p.x() < 0 || p.y() < 0 || p.x() > m_document.width || p.y() > m_document.height) return;
            if (m_corners.size() >= 3 && p == m_corners.first()) emit outlineRequested(m_corners);
            else if (m_corners.size() < 128 && (m_corners.isEmpty() || p != m_corners.last())) m_corners.append(p);
            update();
            return;
        }
        if (m_selecting) {
            auto matches = m_document.hits(m_view.unproject(event->position()), m_layer, 6 / m_view.scale());
            if (!m_hits.isEmpty() && matches.removeOne(m_hits.first())) matches.prepend(m_hits.first());
            m_hits = std::move(matches);
            if (!m_hits.isEmpty()) m_dragStart = event->position();
            update();
            return;
        }
        if (m_view.boardRect().contains(event->position())) emit pointPicked(boardPoint(event->position().toPoint()));
    }
private:
    QPoint dragDelta(QPointF pixel) const {
        if ((pixel - *m_dragStart).manhattanLength() < 4) return {};
        const auto d = (m_view.unproject(pixel) - m_view.unproject(*m_dragStart)) / m_grid;
        return d.toPoint() * m_grid;
    }
    void cancelDrag() { m_dragStart.reset(); m_delta = {}; update(); }
    void clearSelection() { m_hits.clear(); cancelDrag(); }
    int m_bend = 0, m_bendWidth = 0;
    bool m_continuous = false;
    QList<StudioVertex> m_path;
    bool m_blockTool = false;
    bool m_outlineTool = false;
    QList<QPoint> m_corners;
    bool m_selecting = false;
    quint64 m_revision = 0;
    QList<qsizetype> m_hits;
    std::optional<QPointF> m_dragStart;
    QPoint m_delta;
    static QHash<int,QColor> defaults() {
        QHash<int,QColor> result{{0,QColor(33,38,44)}, {14,QColor(74,80,88)},
                                  {15,QColor(88,232,239)}, {16,QColor(142,253,141)}};
        for (int i=1; i<=13; ++i) result.insert(i,pt::layerColor(i));
        result.insert(11,QColor(235,215,120));
        result.insert(13,QColor(246,187,91));
        return result;
    }
    QHash<int,QColor> m_colors = defaults();
    QColor layerColor(int layer) const { return m_colors.value(layer); }
    QTimer m_scroll;
    QPoint m_pointer;
    ViaPolicy m_viaPolicy=ViaPolicy::AutoPlace;
    bool m_autoPan = false;
    QSet<PrimitiveKind> m_draft;
    int m_designatorHeight = 60, m_commentHeight = 0, m_labelColor = 0;
    bool m_questionDelete = false;
    int m_cursorStyle = 0;
    QTimer m_blink;
    bool m_flashCursor=false, m_crossVisible=true;
    bool canBlink() const {
        return m_flashCursor && m_cursorStyle && m_hover && !m_panStart && isVisible() && hasFocus();
    }
    void stopBlink() {
        m_blink.stop();
        if (!m_crossVisible) { m_crossVisible=true; update(); }
    }
    void updateBlink() {
        if (!canBlink()) stopBlink();
        else if (!m_blink.isActive()) m_blink.start();
    }
    void endPan() {
        m_scroll.stop();
        m_panStart.reset();
        setCursor(m_cursorStyle ? Qt::CrossCursor : Qt::ArrowCursor);
    }
    void configureView() {
        m_view.configure(QRectF(rect()).adjusted(24, 30, -24, -24), {m_document.width, m_document.height});
        viewChanged();
    }
    void viewChanged() {
        cancelDrag();
        m_hover.reset();
        stopBlink();
        emit zoomChanged(100 * m_view.zoom());
        update();
    }
    StudioViewport m_view;
    std::optional<QPointF> m_panStart;
    QList<QLineF> m_airwires;
    QList<Pad> m_highlight;
    StudioDocument m_document;
    int m_layer = 1, m_grid = 100;
    int m_visibleGrid = 0;
    bool m_showGrid = true;
    bool m_routing = false;
    std::optional<QPoint> m_start, m_hover;
};

StudioDialog::StudioDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("studioDialog"));
    setWindowTitle(QStringLiteral("独立画板项目（v%1）").arg(QString::fromLatin1(ApplicationVersion)));
    setModal(true);
    resize(920, 720);
    auto* layout = new QVBoxLayout(this);
    auto* header = new QHBoxLayout;
    auto* identity = new QLabel(QStringLiteral("独立项目 · PCB FILE 4"), this);
    identity->setObjectName(QStringLiteral("studioIdentity"));
    header->addWidget(identity);
    auto* sizeLabel = new QLabel(QStringLiteral("画板尺寸 (mil)"), this);
    header->addWidget(sizeLabel);
    m_width = new QSpinBox(this);
    m_width->setObjectName(QStringLiteral("studioBoardWidth"));
    m_width->setRange(200, 50000);
    m_width->setValue(3000);
    header->addWidget(m_width);
    m_height = new QSpinBox(this);
    m_height->setObjectName(QStringLiteral("studioBoardHeight"));
    m_height->setRange(200, 50000);
    m_height->setValue(2000);
    header->addWidget(m_height);
    auto* resize = new QPushButton(QStringLiteral("应用尺寸"), this);
    resize->setObjectName(QStringLiteral("studioResizeBoard"));
    header->addWidget(resize);
    auto* newProject = new QPushButton(QStringLiteral("新项目"), this);
    newProject->setObjectName(QStringLiteral("studioNew"));
    header->addWidget(newProject);
    auto* inspect = new QPushButton(QStringLiteral("项目检查"), this);
    inspect->setObjectName(QStringLiteral("studioInspect"));
    header->addWidget(inspect);
    connect(inspect, &QPushButton::clicked, this, &StudioDialog::inspectProject);
    connect(newProject, &QPushButton::clicked, this, [this] {
        if (!confirmDiscard()) return;
        m_start.reset();
        m_session.load(StudioDocument{}.encode());
        syncNetwork(true);
        m_canvas->fit();
        refresh();
    });
    auto* dragPins = new QCheckBox(QStringLiteral("引脚拖线"),this);
    dragPins->setObjectName(QStringLiteral("studioDragPins"));
    dragPins->setToolTip(QStringLiteral("移动或旋转元件时，仅让恰好位于同层引脚中心的走线端点跟随。不重新布线。"));
    connect(dragPins,&QCheckBox::toggled,this,[this](bool checked) { m_session.setDragPins(checked); });
    header->addWidget(dragPins);
    header->addStretch(1);
    layout->addLayout(header);
    auto* tools = new QHBoxLayout;
    auto* modeLabel = new QLabel(QStringLiteral("工具"), this);
    tools->addWidget(modeLabel);
    auto* tool = new QComboBox(this);
    tool->setObjectName(QStringLiteral("studioTool"));
    tool->addItems({QStringLiteral("自由走线"), QStringLiteral("通孔焊盘"), QStringLiteral("过孔")});
    tools->addWidget(tool);
    auto* params = new QHBoxLayout;
    params->addWidget(new QLabel(QStringLiteral("通孔外径 / 孔径 (mil)"), this));
    auto* diameter = new QSpinBox(this);
    diameter->setObjectName(QStringLiteral("studioOuter"));
    diameter->setRange(2, 400);
    diameter->setValue(80);
    params->addWidget(diameter);
    auto* drill = new QSpinBox(this);
    drill->setObjectName(QStringLiteral("studioHole"));
    drill->setRange(1, 399);
    drill->setValue(30);
    params->addWidget(drill);
    tool->addItems({QStringLiteral("双脚电阻"), QStringLiteral("移动元件")});
    m_parts = new QComboBox(this);
    m_parts->setObjectName(QStringLiteral("studioParts"));
    params->addWidget(m_parts);
    auto* lock = new QCheckBox(QStringLiteral("锁定"), this);
    lock->setObjectName(QStringLiteral("studioLockPart"));
    lock->setToolTip(QStringLiteral("锁定当前位号，阻止移动、修改、删除及影响该元件的撤销重做。仅本项目会话有效，不写入 PCB。"));
    params->addWidget(lock);
    auto* rotate = new QPushButton(QStringLiteral("旋转 90°"), this);
    auto* remove = new QPushButton(QStringLiteral("删除元件"), this);
    rotate->setObjectName(QStringLiteral("studioRotate"));
    remove->setObjectName(QStringLiteral("studioRemove"));
    params->addWidget(rotate);
    params->addWidget(remove);
    auto* replace = new QPushButton(QStringLiteral("替换封装…"), this);
    replace->setObjectName(QStringLiteral("studioReplacePart"));
    params->addWidget(replace);
    connect(replace, &QPushButton::clicked, this, [this] {
        const auto number = m_parts->currentData().toInt();
        if (number > 0) placeLibraryPart({}, number);
    });
    auto* explode = new QPushButton(QStringLiteral("拆散"),this);
    explode->setObjectName(QStringLiteral("studioExplode"));
    params->addWidget(explode);
    const auto updateLock = [=] {
        const bool present = m_parts->currentIndex() >= 0;
        const bool locked = present && m_session.partLocked(m_parts->currentData().toInt());
        lock->setEnabled(present);
        lock->setChecked(locked);
        for (auto* button : {rotate, remove, replace, explode}) button->setEnabled(present && !locked);
    };
    connect(m_parts, &QComboBox::currentIndexChanged, this, updateLock);
    connect(lock, &QCheckBox::clicked, this, [this](bool checked) {
        m_session.setPartLocked(m_parts->currentData().toInt(), checked);
        refresh();
    });
    updateLock();
    connect(explode,&QPushButton::clicked,this,[this] {
        const auto revision=m_session.revision();
        const int number=m_parts->currentData().toInt();
        if (m_network->netlist()) { m_status->setText(QStringLiteral("请先移除项目网表，再拆散元件。")); return; }
        QMessageBox confirm(QMessageBox::Warning,QStringLiteral("拆散元件"),QStringLiteral("将 %1 拆成自由图元，移除位号和备注，保留引脚与轮廓层。")
            .arg(m_parts->currentText()),QMessageBox::Yes|QMessageBox::Cancel,this);
        confirm.button(QMessageBox::Yes)->setText(QStringLiteral("拆散"));
        confirm.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
        confirm.setDefaultButton(QMessageBox::Cancel);
        if (confirm.exec()!=QMessageBox::Yes || revision!=m_session.revision() || m_network->netlist()) return;
        QString error;
        if (m_session.explodePart(number,&error)) { m_start.reset(); refresh(); }
        else m_status->setText(error);
    });
    connect(rotate, &QPushButton::clicked, this, [this] {
        m_start.reset();
        QString error;
        m_session.editPart(m_parts->currentData().toInt(), PartAction::Rotate, {}, &error);
        refresh();
        if (!error.isEmpty()) m_status->setText(error);
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const auto& doc = m_session.document();
        const int index = m_parts->currentIndex();
        if (index < 0 || index >= doc.parts.size() || doc.parts.at(index).number != m_parts->currentData().toInt()) return;
        deleteItem(doc.tracks.size() + doc.holes.size() + index, m_session.revision());
    });
    tool->addItem(QStringLiteral("直角布线"));
    tool->addItem(QStringLiteral("矩形铜区"));
    auto* grid = new QComboBox(this);
    grid->setObjectName(QStringLiteral("studioGrid"));
    for (const int g : {100, 50, 25}) grid->addItem(QStringLiteral("网格 %1 mil").arg(g), g);
    params->addWidget(grid);
    params->addStretch();
    layout->addLayout(params);
    auto* layerLabel = new QLabel(QStringLiteral("铜层"), this);
    tools->addWidget(layerLabel);
    m_layer = new QComboBox(this);
    m_layer->setObjectName(QStringLiteral("studioLayer"));
    for (int layer = 1; layer <= 6; ++layer) m_layer->addItem(layerName(layer), layer);
    tools->addWidget(m_layer);
    auto* widthLabel = new QLabel(QStringLiteral("线宽 (mil)"), this);
    tools->addWidget(widthLabel);
    m_trackWidth = new QSpinBox(this);
    m_trackWidth->setObjectName(QStringLiteral("studioWidth"));
    m_trackWidth->setRange(1, 200);
    m_trackWidth->setValue(12);
    tools->addWidget(m_trackWidth);
    auto* undo = new QPushButton(QStringLiteral("撤销"), this);
    undo->setObjectName(QStringLiteral("studioUndo"));
    tools->addWidget(undo);
    auto* redo = new QPushButton(QStringLiteral("重做"), this);
    redo->setObjectName(QStringLiteral("studioRedo"));
    tools->addWidget(redo);
    auto* repeat = new QPushButton(QStringLiteral("重复放置"),this);
    repeat->setObjectName(QStringLiteral("studioRepeat"));
    connect(repeat,&QPushButton::clicked,this,[this] { repeatPlacement(); });
    tools->addWidget(repeat);
    tools->addStretch(1);
    auto* saveCurrent = new QPushButton(QStringLiteral("保存"),this);
    saveCurrent->setObjectName(QStringLiteral("studioSaveCurrent"));
    saveCurrent->setShortcut(QKeySequence::Save);
    saveCurrent->setToolTip(QStringLiteral("Ctrl+S：仅更新本窗口另存的文件；其他项目须另存新文件。"));
    connect(saveCurrent,&QPushButton::clicked,this,&StudioDialog::saveCurrent);
    tools->addWidget(saveCurrent);
    auto* backup = new QPushButton(QStringLiteral("备份…"),this);
    backup->setObjectName(QStringLiteral("studioBackup"));
    tools->addWidget(backup);
    m_backupTimer = new QTimer(this);
    m_backupTimer->setObjectName(QStringLiteral("backupTimer"));
    m_backupTimer->setInterval(5*60000);
    connect(m_backupTimer,&QTimer::timeout,this,&StudioDialog::backupNow);
    connect(backup,&QPushButton::clicked,this,&StudioDialog::setupBackup);
    auto* save = new QPushButton(QStringLiteral("另存新 PCB…"), this);
    save->setObjectName(QStringLiteral("studioSave"));
    tools->addWidget(save);
    auto* open = new QPushButton(QStringLiteral("打开独立板图…"), this);
    open->setObjectName(QStringLiteral("studioOpen"));
    tools->addWidget(open);
    layout->addLayout(tools);
    m_canvas = new StudioCanvas(this);
    auto* zoomOut = new QPushButton(QStringLiteral("缩小"), this);
    auto* zoomIn = new QPushButton(QStringLiteral("放大"), this);
    auto* fit = new QPushButton(QStringLiteral("全板"), this);
    auto* zoom = new QLabel(QStringLiteral("100%"), this);
    zoomOut->setObjectName(QStringLiteral("studioZoomOut"));
    zoomIn->setObjectName(QStringLiteral("studioZoomIn"));
    fit->setObjectName(QStringLiteral("studioFit"));
    zoom->setObjectName(QStringLiteral("studioZoom"));
    zoom->setMinimumWidth(zoom->fontMetrics().horizontalAdvance(QStringLiteral("6400%")));
    params->addWidget(zoomOut);
    params->addWidget(zoom);
    params->addWidget(zoomIn);
    params->addWidget(fit);
    connect(zoomIn, &QPushButton::clicked, this, [this] { m_canvas->zoom(1.25); });
    connect(zoomOut, &QPushButton::clicked, this, [this] { m_canvas->zoom(0.8); });
    connect(fit, &QPushButton::clicked, m_canvas, &StudioCanvas::fit);
    connect(m_canvas, &StudioCanvas::zoomChanged, zoom, [zoom](qreal value) {
        zoom->setText(QString::number(value, 'f', value < 20 ? 1 : 0) + '%');
    });
    auto* showNet = new QPushButton(QStringLiteral("项目网表"), this);
    showNet->setObjectName(QStringLiteral("studioNet"));
    showNet->setCheckable(true);
    auto* jump = new QPushButton(QStringLiteral("跳转"),this);
    jump->setObjectName(QStringLiteral("studioJumpButton"));
    jump->setToolTip(QStringLiteral("J 跳转，O 设浮动原点，A 切换绝对／相对坐标，Home 返回原点。"));
    const auto jumpToTarget = [this] { m_canvas->jump(m_network, m_netBoard); };
    connect(jump, &QPushButton::clicked, this, jumpToTarget);
    connect(m_canvas, &StudioCanvas::jumpRequested, this, jumpToTarget);
    auto* settings = new QPushButton(QStringLiteral("画布设置"),this);
    settings->setObjectName(QStringLiteral("studioViewSettings"));
    connect(m_canvas, &StudioCanvas::snapGridRequested, this, &StudioDialog::selectSnapGrid);
    connect(settings,&QPushButton::clicked,m_canvas,[this] { m_canvas->settings(); });
    auto* defaults = new QPushButton(QStringLiteral("放置默认值…"), this);
    defaults->setObjectName(QStringLiteral("studioDefaults"));
    connect(defaults, &QPushButton::clicked, this, &StudioDialog::placementDefaults);
    header->addWidget(defaults);
    auto* layers = new QPushButton(QStringLiteral("图层复核…"), this);
    layers->setObjectName(QStringLiteral("studioLayers"));
    connect(layers, &QPushButton::clicked, this, &StudioDialog::reviewLayers);
    header->addWidget(layers);
    header->addWidget(settings);
    header->addWidget(jump);
    header->addWidget(showNet);
    auto* split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(m_canvas);
    m_network = new NetlistBrowser(split);
    m_network->setObjectName(QStringLiteral("studioNetwork"));
    m_network->setFeatures(QDockWidget::NoDockWidgetFeatures);
    m_network->setTitleBarWidget(new QWidget(m_network));
    split->addWidget(m_network);
    split->setChildrenCollapsible(false);
    split->setSizes({850,330});
    m_network->hide();
    layout->addWidget(split, 1);
    connect(showNet, &QPushButton::toggled, this, [this](bool on) {
        m_network->setVisible(on);
        if (on) syncNetwork();
    });
    auto* wireBar = new QWidget(this);
    auto* wireRows = new QVBoxLayout(wireBar);
    wireRows->setContentsMargins(0,0,0,0);
    auto* wireLayout = new QHBoxLayout;
    auto* display = new QHBoxLayout;
    wireRows->addLayout(wireLayout);
    wireRows->addLayout(display);
    m_wireMode = new QComboBox(wireBar);
    m_wireMode->setObjectName(QStringLiteral("wireMode"));
    m_wireMode->addItems({QStringLiteral("全部飞线"),QStringLiteral("当前网络"),QStringLiteral("当前元件相关网络"),QStringLiteral("隐藏飞线")});
    m_wireBias = new QComboBox(wireBar);
    m_wireBias->setObjectName(QStringLiteral("wireBias"));
    m_wireBias->addItems({QStringLiteral("最短距离"),QStringLiteral("偏水平"),QStringLiteral("偏垂直")});
    m_wireStatus = new QLabel(QStringLiteral("未载入项目网表"),wireBar);
    m_wireStatus->setObjectName(QStringLiteral("wireStatus"));
    m_wireStatus->setWordWrap(true);
    auto* populate = new QPushButton(QStringLiteral("按网表排件…"),wireBar);
    populate->setObjectName(QStringLiteral("studioPopulate"));
    auto* generate = new QPushButton(QStringLiteral("从铜生成 NET…"), wireBar);
    generate->setObjectName(QStringLiteral("studioDeriveNet"));
    wireLayout->addWidget(generate);
    connect(generate, &QPushButton::clicked, this, &StudioDialog::generateNetlist);
    wireLayout->addWidget(populate);
    auto* improve = new QPushButton(QStringLiteral("优化排件…"), wireBar);
    improve->setObjectName(QStringLiteral("studioImprovePlacement"));
    connect(improve,&QPushButton::clicked,this,&StudioDialog::improvePlacement);
    wireLayout->addWidget(improve);
    auto* route = new QPushButton(QStringLiteral("自动布线…"),wireBar);
    route->setObjectName(QStringLiteral("studioRouter"));
    wireLayout->addWidget(route);
    connect(route,&QPushButton::clicked,this,[this] { autoRoute(); });
    auto* reroute = new QPushButton(QStringLiteral("拆线重布…"),wireBar);
    reroute->setObjectName(QStringLiteral("studioReroute"));
    wireLayout->addWidget(reroute);
    connect(reroute,&QPushButton::clicked,this,[this] { autoRoute(true); });
    connect(populate, &QPushButton::clicked, this, &StudioDialog::populateFromNet);
    auto* cleanup = new QPushButton(QStringLiteral("整理走线…"), wireBar);
    cleanup->setObjectName(QStringLiteral("studioCleanRoutes"));
    wireLayout->addWidget(cleanup);
    connect(cleanup, &QPushButton::clicked, this, &StudioDialog::cleanRoutes);
    auto* finish=new QPushButton(QStringLiteral("分轮优化…"),wireBar);
    finish->setObjectName(QStringLiteral("studioFinishRoutes"));
    connect(finish,&QPushButton::clicked,this,&StudioDialog::optimizeRoutes);
    wireLayout->addWidget(finish);
    auto* prune = new QPushButton(QStringLiteral("网络整理…"),wireBar);
    prune->setObjectName(QStringLiteral("studioPruneNet"));
    connect(prune,&QPushButton::clicked,this,&StudioDialog::pruneNetwork);
    auto* stack = new QPushButton(QStringLiteral("电源／地层…"),wireBar);
    stack->setObjectName(QStringLiteral("studioPlanes"));
    connect(stack,&QPushButton::clicked,this,&StudioDialog::planeStack);
    auto* highlighted = new QPushButton(QStringLiteral("高亮引脚…"),wireBar);
    highlighted->setObjectName(QStringLiteral("studioHighlighted"));
    connect(highlighted,&QPushButton::clicked,this,[this] { inspectHighlight(false); });
    display->addWidget(highlighted);
    display->addWidget(stack);
    display->addWidget(prune);
    display->addWidget(m_wireMode);
    display->addWidget(m_wireBias);
    auto* lengths = new QPushButton(QStringLiteral("网络长度…"), wireBar);
    lengths->setObjectName(QStringLiteral("studioNetLengths"));
    wireLayout->addWidget(lengths);
    connect(lengths, &QPushButton::clicked, this, [this] {
        const auto net = m_network->activeFor(m_netBoard.get());
        if (!net || !m_wires || !m_netBoard || m_session.revision() != m_netBoard->workingRevision) {
            m_status->setText(QStringLiteral("请载入项目网表并等待飞线计算完成。"));
            return;
        }
        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("网络长度 · 修订 %1 · %2").arg(m_session.revision()).arg(m_wireBias->currentText()));
        dialog.setObjectName(QStringLiteral("networkLengths"));
        dialog.resize(720, 420);
        auto* rows = new QVBoxLayout(&dialog);
        auto* text = new QPlainTextEdit(&dialog);
        text->setObjectName(QStringLiteral("networkLengthsText"));
        text->setReadOnly(true);
        text->setPlainText(networkLengthsText(*net, *m_wires));
        rows->addWidget(text);
        auto* back = new QPushButton(QStringLiteral("返回画板"), &dialog);
        connect(back, &QPushButton::clicked, &dialog, &QDialog::reject);
        rows->addWidget(back);
        dialog.exec();
    });
    wireLayout->addStretch(1);
    display->addWidget(m_wireStatus,1);
    layout->addWidget(wireBar);
    wireBar->hide();
    connect(showNet, &QPushButton::toggled, wireBar, &QWidget::setVisible);
    connect(m_network, &NetlistBrowser::activeNetlistChanged, this, &StudioDialog::updateAirwires);
    connect(m_wireBias, &QComboBox::currentIndexChanged, this, &StudioDialog::updateAirwires);
    connect(m_wireMode, &QComboBox::currentIndexChanged, this, &StudioDialog::displayAirwires);
    connect(m_parts, &QComboBox::currentIndexChanged, this, &StudioDialog::displayAirwires);
    connect(m_network->findChild<QListWidget*>(QStringLiteral("netlistNets")), &QListWidget::currentRowChanged,
            this, &StudioDialog::displayAirwires);
    connect(m_network, &NetlistBrowser::padsHighlighted, this, [this](const QList<qsizetype>& indices) {
        m_canvas->highlight(m_netBoard, indices);
    });
    connect(m_network, &NetlistBrowser::padActivated, this, [this](qsizetype index) {
        if (!m_netBoard || index < 0 || index >= m_netBoard->pads.size()) return;
        const auto& pin = m_netBoard->pads.at(index);
        if (pin.layer != 13 && pin.layer != m_layer->currentData().toInt()) {
            m_status->setText(QStringLiteral("该引脚不在当前铜层，请先切到") + layerName(pin.layer));
            return;
        }
        m_canvas->centerOn(pin.center);
    });
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("studioStatus"));
    m_status->setTextFormat(Qt::PlainText);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    auto* footer = new QHBoxLayout;
    tool->addItem(QStringLiteral("选择 / 移动"));
    tool->addItem(QStringLiteral("贴片焊盘"));
    tool->addItem(QStringLiteral("圆弧"));
    tool->addItem(QStringLiteral("文字"));
    tool->addItem(QStringLiteral("库元件"));
    tool->addItem(QStringLiteral("自由板框"));
    tool->addItem(QStringLiteral("禁布区"));
    tool->addItem(QStringLiteral("连续布线"));
    tool->addItem(QStringLiteral("圆角布线"));
    tool->addItem(QStringLiteral("块操作"));
    tool->addItem(QStringLiteral("插入块"));
    tool->addItem(QStringLiteral("模板焊盘"));
    tool->addItem(QStringLiteral("外部平面（网格铺铜）"));
    auto* profiles = new QPushButton(QStringLiteral("焊盘模板"),this);
    profiles->setObjectName(QStringLiteral("studioProfiles"));
    footer->addWidget(profiles);
    connect(profiles,&QPushButton::clicked,this,[this,tool] {
        if (!managePads(m_canvas->selectedPad())) return;
        const auto pin = m_profiles.entries().value(m_profileName);
        if (pin.layer!=13) m_layer->setCurrentIndex(m_layer->findData(pin.layer));
        tool->setCurrentIndex(18);
        m_status->setText(QStringLiteral("当前模板：") + m_profileName);
    });
    auto* splitTrack = new QPushButton(QStringLiteral("打断走线…"),this);
    splitTrack->setObjectName(QStringLiteral("studioSplitTrack"));
    splitTrack->setToolTip(QStringLiteral("选中信号层直线后按 Ctrl+B，在精确的共线整数点打断。"));
    splitTrack->hide();
    tools->insertWidget(6,splitTrack);
    connect(tool,&QComboBox::currentIndexChanged,this,[splitTrack](int index) { splitTrack->setVisible(index == 7); });
    connect(splitTrack,&QPushButton::clicked,this,&StudioDialog::splitSelectedTrack);
    auto* splitKey = new QShortcut(QKeySequence(QStringLiteral("Ctrl+B")),m_canvas);
    splitKey->setContext(Qt::WidgetShortcut);
    splitKey->setAutoRepeat(false);
    connect(splitKey,&QShortcut::activated,this,&StudioDialog::splitSelectedTrack);
    auto* radius = new QSpinBox(this);
    radius->setObjectName(QStringLiteral("routeRadius"));
    radius->setPrefix(QStringLiteral("半径 "));
    radius->setRange(1,50000);
    radius->setValue(100);
    tools->insertWidget(6,radius);
    radius->hide();
    const auto syncBend = [=] {
        const bool active = tool->currentIndex() == 15;
        radius->setVisible(active);
        m_canvas->setBend(active ? radius->value() : 0, m_trackWidth->value());
    };
    connect(tool, &QComboBox::currentIndexChanged, this, syncBend);
    connect(radius, &QSpinBox::valueChanged, this, syncBend);
    connect(m_trackWidth, &QSpinBox::valueChanged, this, syncBend);
    connect(m_canvas, &StudioCanvas::polylineRequested, this, [=](const QList<StudioVertex>& path) {
        QString error;
        if (m_session.addPolyline(path,m_trackWidth->value(),diameter->value(),drill->value(),&error,m_canvas->viaPolicy())) refresh();
        else m_status->setText(error);
    });
    connect(m_canvas, &StudioCanvas::outlineRequested, this, [this](const QList<QPoint>& points) {
        QString error;
        if (m_session.setOutline(points, &error)) { refresh(); m_canvas->fit(); }
        else m_status->setText(error);
    });
    auto* help = new QLabel(this);
    help->setWordWrap(true);
    const auto updateHelp = [tool, help] {
        const QStringList hints{QStringLiteral("依次点击起点和终点。"), QStringLiteral("单击放置通孔焊盘。"),
            QStringLiteral("单击放置过孔。"), QStringLiteral("单击放置第一脚，第二脚位于右侧 300 mil。"),
            QStringLiteral("选择位号，再单击新的锚点位置。"), QStringLiteral("点击起点，预览先水平后垂直的路径，再点终点。不避障。"),
            QStringLiteral("点击两个对角放置实心铜区，不自动避让。"),
            QStringLiteral("拖动移动，E 或双击编辑，Ctrl+Tab 轮选，Delete 删除。"),
            QStringLiteral("单击放置当前层矩形贴片。切到选择工具后双击修改形状、编号和尺寸。"),
            QStringLiteral("依次点击圆心和圆周。用选择工具双击弧线设置象限。"),
            QStringLiteral("点击锚点，填写文字并选择丝印或铜层。系统字体仅近似显示。"),
            QStringLiteral("点击落点后选择 LIB 文件、目录槽、锚点引脚和位号。"),
            QStringLiteral("点选 3–128 个顶点，Enter 或点击首点闭合，Backspace 退点。"),
            QStringLiteral("点击对角两点放置全信号层禁布矩形。"),
            QStringLiteral("水平、垂直或 45°；换层加孔方式见画布设置。Backspace 退点，Enter 提交。"),
            QStringLiteral("选择圆角半径，依次点击起点和终点。红色折线表示半径不可用。"),
            QStringLiteral("选择两个对角，操作完整在框内或框外的图元。"),
            QStringLiteral("点击插入原点，选择 .ptblock 或 PCB FILE 4 图元块。"),
            QStringLiteral("单击放置当前焊盘模板。先点“焊盘模板”收录或载入。"),
            QStringLiteral("单击两对角指定网格铺铜范围，再选择网络、间距和线宽。仅限当前信号层。")};
        help->setText(hints.value(tool->currentIndex()) + QStringLiteral("  Esc 取消取点。独立项目不继承主窗口的板图或网表。"));
    };
    connect(tool, &QComboBox::currentIndexChanged, this, updateHelp);
    updateHelp();
    footer->addWidget(help, 1);
    auto* close = new QPushButton(QStringLiteral("关闭独立项目"), this);
    close->setObjectName(QStringLiteral("studioClose"));
    auto* spacing = new QPushButton(QStringLiteral("铜间距…"), this);
    spacing->setObjectName(QStringLiteral("studioSpacing"));
    connect(spacing,&QPushButton::clicked,this,&StudioDialog::inspectSpacingRules);
    auto* report = new QPushButton(QStringLiteral("设计报告…"), this);
    report->setObjectName(QStringLiteral("studioReport"));
    connect(report,&QPushButton::clicked,this,&StudioDialog::designReport);
    auto* restore = new QPushButton(QStringLiteral("恢复删除…"),this);
    restore->setObjectName(QStringLiteral("studioRestore"));
    connect(restore,&QPushButton::clicked,this,[this] { restoreDeleted(1); });
    auto* output = new QPushButton(QStringLiteral("工程输出…"),this);
    output->setObjectName(QStringLiteral("studioExport"));
    connect(output,&QPushButton::clicked,this,&StudioDialog::exportProject);
    auto* manage = new QPushButton(QStringLiteral("库维护…"),this);
    manage->setObjectName(QStringLiteral("studioCatalog"));
    connect(manage,&QPushButton::clicked,this,&StudioDialog::manageLibrary);
    auto* macros = new QPushButton(QStringLiteral("宏…"),this);
    macros->setObjectName(QStringLiteral("studioMacros"));
    footer->addWidget(macros);
    installMacros(m_canvas,macros);
    footer->addWidget(manage);
    footer->addWidget(output);
    footer->addWidget(restore);
    footer->addWidget(spacing);
    footer->addWidget(report);
    footer->addWidget(close);
    layout->addLayout(footer);
    connect(m_canvas, &StudioCanvas::cancelRequested, this, [this] {
        m_start.reset();
        refresh();
    });
    connect(m_canvas, &StudioCanvas::pointPicked, this, [=](QPoint point) {
        QString error;
        if (tool->currentIndex() == 19) {
            if (!m_start) { m_start = point; refresh(); return; }
            const auto area = QRectF(*m_start,point).normalized();
            m_start.reset();
            refresh();
            externalPlane(area);
            return;
        }
        if (tool->currentIndex() == 18) {
            if (!m_profiles.entries().contains(m_profileName)) { m_status->setText(QStringLiteral("请先选择焊盘模板。")); return; }
            auto pad=m_profiles.entries().value(m_profileName);
            if (!pad.visibleOn(m_layer->currentData().toInt())) { m_status->setText(QStringLiteral("该贴片模板不属于当前铜层。")); return; }
            pad.center=point;
            if (m_session.addPad(pad,&error)) refresh();
            else m_status->setText(error);
            return;
        }
        if (tool->currentIndex() == 17) { insertBlockFile(point); return; }
        if (tool->currentIndex() == 16) {
            if (!m_start) { m_start = point; refresh(); return; }
            const QRectF area(*m_start,point);
            m_start.reset();
            editBlock(area);
            return;
        }
        if (tool->currentIndex() == 11) { placeLibraryPart(point); return; }
        if (tool->currentIndex() == 10) {
            const int layer = m_layer->currentData().toInt();
            const auto overlay = overlayFor(layer);
            showProperties(-1, m_session.revision(), StudioText{point, {}, m_textHeight, 0, m_textStroke, overlay ? overlay : layer, layer == 6});
            return;
        }
        if (tool->currentIndex() == 15) {
            if (!m_start) { m_start = point; refresh(); return; }
            m_session.addRoundedRoute(*m_start, point, radius->value(), m_trackWidth->value(), m_layer->currentData().toInt(), &error);
        } else if (tool->currentIndex() == 9) {
            if (!m_start) { m_start = point; refresh(); return; }
            const int arcRadius = qRound(QLineF(*m_start, point).length());
            const int arcWidth = m_arcWidth ? m_arcWidth : m_trackWidth->value();
            m_session.addArc({*m_start, arcRadius, 15, arcWidth, m_layer->currentData().toInt()}, &error);
        } else if (tool->currentIndex() == 0 || tool->currentIndex() == 5 || tool->currentIndex() == 6 || tool->currentIndex() == 13) {
            if (!m_start) { m_start = point; refresh(); return; }
            const auto layer = m_layer->currentData().toInt();
            if (tool->currentIndex() == 13) m_session.addZone(*m_start, point, 12, &error);
            else if (tool->currentIndex() == 6) m_session.addZone(*m_start, point, layer, &error);
            else if (tool->currentIndex() == 5) m_session.addRoute(*m_start, point, m_trackWidth->value(), layer, &error);
            else m_session.addTrack(*m_start, point, m_trackWidth->value(), layer, &error);
        } else if (tool->currentIndex() == 3) {
            m_session.addPart(point, &error);
        } else if (tool->currentIndex() == 4) {
            m_session.editPart(m_parts->currentData().toInt(), PartAction::Move, point, &error);
        } else if (tool->currentIndex() == 8) {
            m_session.addPad({point, diameter->value(), 0, false, 0, diameter->value(), 2, m_layer->currentData().toInt()}, &error);
        } else {
            m_session.addHole(point, diameter->value(), drill->value(), tool->currentIndex() == 2, &error);
        }
        m_start.reset();
        refresh();
        if (!error.isEmpty()) m_status->setText(error);
    });
    connect(m_canvas, &StudioCanvas::editRequested, this, &StudioDialog::editItem);
    connect(m_canvas, &StudioCanvas::moveRequested, this, [this](qsizetype row, quint64 revision, QPoint delta) {
        QString error;
        if (m_session.moveItem(row, revision, delta, &error)) refresh();
        else if (!error.isEmpty()) m_status->setText(error);
    });
    connect(m_canvas, &StudioCanvas::deleteRequested, this, [this](qsizetype row,quint64 revision) {
        deleteItem(row,revision);
    });
    const auto changeTool = [=] {
        m_start.reset();
        m_canvas->setBlockTool(tool->currentIndex() == 16 || tool->currentIndex() == 19);
        m_canvas->setOutlineTool(tool->currentIndex() == 12);
        m_canvas->setSelecting(tool->currentIndex() == 7);
        m_canvas->setRouting(tool->currentIndex() == 5 || tool->currentIndex() == 15, grid->currentData().toInt(), tool->currentIndex() == 14);
        refresh();
    };
    for (auto* choice : {tool, grid, m_layer}) connect(choice, &QComboBox::currentIndexChanged, this, changeTool);
    connect(m_trackWidth, &QSpinBox::valueChanged, this, [this] { refresh(); });
    connect(resize, &QPushButton::clicked, this, &StudioDialog::updateBoardSize);
    connect(undo, &QPushButton::clicked, this, [this] { m_start.reset(); m_session.undo(); refresh(); });
    connect(redo, &QPushButton::clicked, this, [this] { m_start.reset(); m_session.redo(); refresh(); });
    connect(save, &QPushButton::clicked, this, &StudioDialog::saveAs);
    connect(open, &QPushButton::clicked, this, &StudioDialog::openProject);
    connect(close, &QPushButton::clicked, this, &StudioDialog::reject);
    refresh();
}

void StudioDialog::dispatchSelected(const QString& command) {
    const auto action=command.section(':',0,0);
    auto preset=command.section(':',1);
    const auto row = m_canvas->selectedRow();
    const auto item = m_session.document().item(row);
    const auto* pad = item ? std::get_if<StudioHole>(&*item) : nullptr;
    const auto* part = item ? std::get_if<StudioPart>(&*item) : nullptr;
    const bool match = item && ((action.endsWith("Pad") && pad && !pad->via)
        || (action.endsWith("Via") && pad && pad->via)
        || (action.endsWith("Part") && part)
        || (action.endsWith("Track") && std::holds_alternative<StudioItem>(*item))
        || (action.endsWith("Text") && std::holds_alternative<StudioText>(*item))
        || (action.endsWith("Arc") && std::holds_alternative<StudioArc>(*item))
        || (action.endsWith("Fill") && std::holds_alternative<StudioZone>(*item)));
    if (!match) { m_status->setText(QStringLiteral("请先选中与宏命令对应的图元。")); return; }
    if (part && m_session.partLocked(part->number)) { m_status->setText(QStringLiteral("元件已锁定。")); return; }
    if (action.startsWith("delete")) { deleteItem(row,m_session.revision(),true); return; }
    static const QMap<QString,QString> fields{
        {"moveText","firstX"}, {"namePad","padName"}, {"widthPad","itemDiameter"}, {"heightPad","padHeight"},
        {"drillPad","itemDrill"}, {"sizeVia","itemDiameter"}, {"drillVia","itemDrill"}, {"radiusArc","arcRadius"},
        {"widthArc","itemWidth"}, {"valueText","textValue"}, {"heightText","textHeight"}, {"strokeText","itemWidth"},
        {"layerTrack","itemLayer"}, {"widthTrack","itemWidth"}
    };
    auto focus=fields.value(action);
    if (action == "namePart") {
        focus=part->definition ? QStringLiteral("itemReference") : QStringLiteral("itemNumber");
        if (!part->definition && !preset.isEmpty()) {
            if (preset.startsWith('R',Qt::CaseInsensitive)) preset.remove(0,1);
            if (preset.isEmpty() || preset!=QString::number(preset.toInt())) {
                m_status->setText(QStringLiteral("内置电阻位号须为 R 加正整数或仅编号。"));
                return;
            }
        }
    }
    if (action == "commentPart") {
        if (!part->definition) { m_status->setText(QStringLiteral("内置电阻不支持修改固定备注。")); return; }
        focus = QStringLiteral("itemComment");
    }
    showProperties(row,m_session.revision(),*item,focus,preset);
}

void StudioDialog::splitSelectedTrack() {
    const auto row = m_canvas->selectedRow();
    const auto revision = m_session.revision();
    const auto& doc = m_session.document();
    if (row < 0 || row >= doc.tracks.size() || !signalLayer(doc.tracks.at(row).layer)) {
        m_status->setText(QStringLiteral("请先在选择工具中点选一条信号层自由走线。"));
        return;
    }
    const auto& t = doc.tracks.at(row);
    const Track line{t.start,t.end,t.width,t.layer};
    const auto suggestion = BoardEditSession::suggestedSplitPoint(line);
    if (!suggestion) { m_status->setText(QStringLiteral("该段内部没有整数分点。")); return; }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("studioSplitDialog"));
    dialog.setWindowTitle(QStringLiteral("打断走线 · 绝对坐标 mil"));
    auto* form = new QFormLayout(&dialog);
    form->addRow(new QLabel(QStringLiteral("(%1, %2) 至 (%3, %4) · %5 · 宽 %6 mil")
        .arg(t.start.x()).arg(t.start.y()).arg(t.end.x()).arg(t.end.y()).arg(layerName(t.layer)).arg(t.width),&dialog));
    auto* x = new QSpinBox(&dialog);
    auto* y = new QSpinBox(&dialog);
    x->setObjectName(QStringLiteral("splitX"));
    y->setObjectName(QStringLiteral("splitY"));
    x->setRange(0,doc.width); y->setRange(0,doc.height);
    x->setValue(suggestion->toPoint().x()); y->setValue(suggestion->toPoint().y());
    form->addRow(QStringLiteral("分点 X"),x);
    form->addRow(QStringLiteral("分点 Y"),y);
    auto* note = new QLabel(&dialog);
    form->addRow(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,&dialog);
    auto* ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText(QStringLiteral("打断为两段"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);
    const auto check = [&] {
        const bool valid = BoardEditSession::isSplitPoint(line,QPoint(x->value(),y->value()));
        ok->setEnabled(valid);
        note->setText(valid ? QStringLiteral("将保留原层、线宽和方向，整笔可撤销。") : QStringLiteral("分点须在中心线上且严格位于两端之间。"));
    };
    for (auto* field : {x,y}) connect(field,&QSpinBox::valueChanged,&dialog,check);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    check();
    if (dialog.exec() != QDialog::Accepted || m_canvas->selectedRow() != row) return;
    QString error;
    if (m_session.splitTrack(row,revision,{x->value(),y->value()},&error)) refresh();
    else m_status->setText(error);
}

void StudioDialog::setMacroGrid(int mil) { m_canvas->macroGrid(mil); }
void StudioDialog::jumpToMacroOrigin() { m_canvas->jumpOrigin(); }
void StudioDialog::setupFromMacro(const QString& options) { m_canvas->settings(options.split(';')); }
void StudioDialog::jumpFromMacro(const QString& target) { m_canvas->jump(m_network,m_netBoard,target); }
void StudioDialog::cancelCanvasPoints() { m_canvas->cancelOperation(); }

void StudioDialog::selectSnapGrid(int mil) {
    if (mil < 1 || mil > 1000) return;
    auto* grid = findChild<QComboBox*>(QStringLiteral("studioGrid"));
    int index = grid->findData(mil);
    if (index < 0) {
        index = grid->count();
        grid->addItem(QStringLiteral("网格 %1 mil").arg(mil), mil);
    }
    grid->setCurrentIndex(index);
}

void StudioDialog::syncNetwork(bool newProject) {
    if (newProject) {
        m_canvas->resetOrigin();
        m_stackProfile.clear();
        m_backupTimer->stop();
        m_backupDirectory.clear();
        m_backupRevision.reset();
    }
    if (!newProject && !m_netBoard && m_network->isHidden()) return;
    if (!newProject && m_netBoard && m_netBoard->workingRevision == m_session.revision()) return;
    m_netBoard = newProject && m_network->isHidden() ? nullptr : m_session.snapshot();
    m_wires.reset();
    m_canvas->setAirwires({});
    m_network->setBoard(m_netBoard, !newProject);
    updateAirwires();
}

void StudioDialog::updateAirwires() {
    const auto generation = ++m_wireGeneration;
    m_wires.reset();
    m_canvas->setAirwires({});
    const auto board = m_netBoard;
    const auto net = m_network->activeFor(board.get());
    if (!net) { m_wireStatus->setText(QStringLiteral("未载入项目网表")); return; }
    m_wireStatus->setText(QStringLiteral("正在重算飞线…"));
    if (m_wireBusy) return;
    m_wireBusy = true;
    const auto bias = static_cast<WireBias>(m_wireBias->currentIndex());
    auto* watcher = new QFutureWatcher<AirwirePlan>(this);
    connect(watcher,&QFutureWatcher<AirwirePlan>::finished,this,[this,watcher,generation,board,net] {
        watcher->deleteLater();
        m_wireBusy = false;
        if (generation != m_wireGeneration || board != m_netBoard || m_network->activeFor(board.get()) != net) {
            updateAirwires();
            return;
        }
        m_wires = std::make_shared<AirwirePlan>(watcher->result());
        displayAirwires();
    });
    watcher->setFuture(QtConcurrent::run([board,net,bias] { return planAirwires(*board,*net,bias); }));
}

void StudioDialog::displayAirwires() {
    if (!m_wires || !m_netBoard) return;
    if (!m_wires->error.isEmpty()) { m_wireStatus->setText(m_wires->error); return; }
    const int mode = m_wireMode->currentIndex();
    const int selected = m_network->findChild<QListWidget*>(QStringLiteral("netlistNets"))->currentRow();
    QSet<qsizetype> related;
    if (mode == 2) {
        const auto& nets = m_network->mapping().nets;
        for (qsizetype i = 0; i < nets.size(); ++i) {
            for (auto pad : nets.at(i).uniquePads) {
                const auto owner = m_netBoard->pads.at(pad).source.component;
                if (owner >= 0 && m_netBoard->components.at(owner).designator == m_parts->currentText()) {
                    related.insert(i);
                    break;
                }
            }
        }
    }
    QList<QLineF> wires;
    qreal length = 0;
    for (const auto& edge : m_wires->edges) {
        if (mode == 3 || (mode == 1 && edge.net != selected) || (mode == 2 && !related.contains(edge.net))) continue;
        QLineF line(m_netBoard->pads.at(edge.a).center, m_netBoard->pads.at(edge.b).center);
        wires.append(line);
        length += line.length();
    }
    m_wireStatus->setText(QStringLiteral("飞线 %1 / %2 条 · 可见合计 %3 mil · 跳过 %4 个网络（不代表 DRC 通过）")
        .arg(wires.size()).arg(m_wires->edges.size()).arg(length,0,'f',1).arg(m_wires->skipped));
    m_canvas->setAirwires(std::move(wires));
}

void StudioDialog::refresh() {
    syncNetwork();
    const auto previous = m_parts->currentData();
    const bool added = m_session.document().parts.size() > m_parts->count();
    m_parts->clear();
    for (const auto& p : m_session.document().parts)
        m_parts->addItem(p.designator(), p.number);
    if (added) m_parts->setCurrentIndex(m_parts->count() - 1);
    else if (previous.isValid()) m_parts->setCurrentIndex(qMax(0, m_parts->findData(previous)));
    m_width->setValue(m_session.document().width);
    m_height->setValue(m_session.document().height);
    m_canvas->setDocument(m_session.document(), m_layer->currentData().toInt(), m_session.revision(), m_start);
    m_status->setText(QStringLiteral("独立画板 · %1 × %2 mil · %3 条自由走线 · 修订 %4 · %5")
        .arg(m_session.document().width).arg(m_session.document().height).arg(m_session.document().tracks.size())
        .arg(m_session.revision()).arg(m_session.dirty() ? QStringLiteral("未保存") : QStringLiteral("无未保存修改")));
    const auto& zones = m_session.document().zones;
    const auto keepouts = std::count_if(zones.cbegin(), zones.cend(), [](const StudioZone& z) { return z.layer == 12; });
    m_status->setText(m_status->text() + QStringLiteral(" · 焊盘与过孔 %1 · 铜区 %2 · 禁布 %3")
        .arg(m_session.document().holes.size()).arg(zones.size()-keepouts).arg(keepouts));
    m_status->setText(m_status->text() + QStringLiteral(" · 圆弧 %1 · 文字 %2")
        .arg(m_session.document().arcs.size()).arg(m_session.document().texts.size()));
    const auto count = m_session.document().outline.size();
    findChild<QPushButton*>(QStringLiteral("studioResizeBoard"))->setText(count ? QStringLiteral("恢复矩形") : QStringLiteral("应用尺寸"));
    if (count) m_status->setText(m_status->text() + QStringLiteral(" · 板框 %1 顶点").arg(count));
    findChild<QPushButton*>(QStringLiteral("studioUndo"))->setEnabled(m_session.canUndo());
    findChild<QPushButton*>(QStringLiteral("studioRestore"))->setEnabled(m_session.deletedCount() > 0);
    findChild<QPushButton*>(QStringLiteral("studioRepeat"))->setEnabled(m_session.lastPlacement().has_value());
    findChild<QPushButton*>(QStringLiteral("studioRedo"))->setEnabled(m_session.canRedo());
}

void StudioDialog::inspectSpacingRules() {
    const auto board = m_session.snapshot();
    if (!board) { m_status->setText(QStringLiteral("当前项目无法生成检查快照。")); return; }
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("studioRules"));
    dialog.setWindowTitle(QStringLiteral("铜间距 · 修订 %1").arg(board->workingRevision));
    dialog.resize(820,520);
    auto* layout = new QVBoxLayout(&dialog);
    auto* explanation = new QLabel(QStringLiteral("最小净间距 (mil)，孔指过孔外缘，盘指焊盘外缘。铜区、弧及铜字按走线类。\n"
        "零间距单列，未按网络豁免；八角和圆角轮廓、铜字和圆弧结果仅作提示。规则在本窗口内保留，不写入 PCB。"),&dialog);
    explanation->setWordWrap(true);
    layout->addWidget(explanation);
    auto* fields = new QHBoxLayout;
    layout->addLayout(fields);
    auto* report = new QPlainTextEdit(&dialog);
    report->setObjectName(QStringLiteral("spacingReport"));
    report->setReadOnly(true);
    layout->addWidget(report,1);
    auto candidate = m_spacing;
    const auto labels = SpacingRules::labels();
    for (int i=0; i<int(candidate.gaps.size()); ++i) {
        auto* field = new QSpinBox(&dialog);
        field->setObjectName(QStringLiteral("spacing%1").arg(i));
        field->setRange(1,500);
        field->setValue(candidate.gaps[i]);
        fields->addWidget(new QLabel(labels.at(i),&dialog));
        fields->addWidget(field);
        connect(field,&QSpinBox::valueChanged,&dialog,[&,i](int value) {
            candidate.gaps[i]=value;
            report->setPlainText(QStringLiteral("规则已改动，请重新检查。"));
        });
    }
    auto* buttons = new QHBoxLayout;
    auto* run = new QPushButton(QStringLiteral("应用规则并检查"), &dialog);
    run->setObjectName(QStringLiteral("runSpacing"));
    buttons->addWidget(run);
    auto* back = new QPushButton(QStringLiteral("返回画板"),&dialog);
    buttons->addStretch();
    buttons->addWidget(back);
    layout->addLayout(buttons);
    connect(back,&QPushButton::clicked,&dialog,&QDialog::reject);
    const auto check = [&] {
        if (board->workingRevision != m_session.revision()) { dialog.reject(); return; }
        m_spacing = candidate;
        report->setPlainText(inspectSpacing(*board,m_spacing).text());
    };
    connect(run,&QPushButton::clicked,&dialog,check);
    check();
    dialog.exec();
}

void StudioDialog::inspectProject() {
    const auto revision = m_session.revision();
    const auto& doc = m_session.document();
    const auto report = doc.inspect();
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("studioInspection"));
    dialog.setWindowTitle(QStringLiteral("项目检查 · 基本几何 DRC"));
    dialog.resize(800, 560);
    auto* layout = new QVBoxLayout(&dialog);
    auto* summary = new QLabel(&dialog);
    summary->setTextFormat(Qt::PlainText);
    summary->setWordWrap(true);
    summary->setText(QStringLiteral("%1 · 修订 %2 · %3 × %4 mil · %5 个对象")
        .arg(m_session.path().isEmpty() ? QStringLiteral("未命名") : m_session.path())
        .arg(revision).arg(doc.width).arg(doc.height).arg(report.items.size()));
    layout->addWidget(summary);
    auto* items = new QListWidget(&dialog);
    items->setObjectName(QStringLiteral("studioItems"));
    items->addItems(report.items);
    layout->addWidget(items, 2);
    auto* rules = new QLabel(QStringLiteral("下限 (mil)：线宽 8，孔径 12，单边孔环 5，铜到板边 10，孔壁间距 10。\n"
        "“铜间距”另查铜间距，此处未检查网络、断短路及制造约束。只检查已提交对象，不作为生产依据。"), &dialog);
    rules->setWordWrap(true);
    layout->addWidget(rules);
    auto* results = new QPlainTextEdit(&dialog);
    results->setObjectName(QStringLiteral("studioFindings"));
    results->setReadOnly(true);
    results->setPlainText(QStringLiteral("几何告警 %1 项（显示 %2 项）\n").arg(report.violations)
        .arg(report.findings.size()) + report.findings.join(QLatin1Char('\n')));
    layout->addWidget(results, 1);
    auto* actions = new QHBoxLayout;
    auto* remove = new QPushButton(QStringLiteral("删除选中对象并返回"), &dialog);
    remove->setObjectName(QStringLiteral("studioRemoveItem"));
    remove->setEnabled(false);
    remove->setAutoDefault(false);
    connect(items, &QListWidget::currentRowChanged, remove, [remove](int row) { remove->setEnabled(row >= 0); });
    connect(remove, &QPushButton::clicked, &dialog, &QDialog::accept);
    actions->addWidget(remove);
    actions->addStretch();
    auto* back = new QPushButton(QStringLiteral("返回画板"), &dialog);
    back->setDefault(true);
    connect(back, &QPushButton::clicked, &dialog, &QDialog::reject);
    actions->addWidget(back);
    layout->addLayout(actions);
    if (dialog.exec() == QDialog::Accepted) deleteItem(items->currentRow(), revision);
}

void StudioDialog::restoreDeleted(int requested) {
    const auto revision=m_session.revision();
    const int available=int(m_session.deletedCount());
    if (!available) { m_status->setText(QStringLiteral("当前没有可恢复的删除记录。")); return; }
    QInputDialog dialog(this);
    dialog.setObjectName(QStringLiteral("restoreCount"));
    dialog.setWindowTitle(QStringLiteral("恢复删除"));
    dialog.setLabelText(requested>available
        ? QStringLiteral("宏请求 %1 项，仅有 %2 项可用。请确认实际恢复数量。").arg(requested).arg(available)
        : QStringLiteral("取回最近删除的对象数（可恢复 %1 项）").arg(available));
    dialog.setInputMode(QInputDialog::IntInput);
    dialog.setIntRange(1,available);
    dialog.setIntValue(qMin(requested,available));
    dialog.setOkButtonText(QStringLiteral("恢复"));
    dialog.setCancelButtonText(QStringLiteral("取消"));
    if (dialog.exec()!=QDialog::Accepted || revision!=m_session.revision()) return;
    QString error;
    if (m_session.undelete(dialog.intValue(),&error)) { m_start.reset(); refresh(); }
    else m_status->setText(error);
}

void StudioDialog::deleteItem(qsizetype row, quint64 revision, bool forcePrompt) {
    if (revision != m_session.revision()) return;
    const auto object = m_session.document().item(row);
    if (!object) return;
    if (const auto* part = std::get_if<StudioPart>(&*object); part && m_session.partLocked(part->number)) {
        m_status->setText(part->designator() + QStringLiteral(" 已锁定，请先解除锁定。"));
        return;
    }
    if (forcePrompt || m_canvas->questionDelete()) {
        QString target;
        if (const auto* part = std::get_if<StudioPart>(&*object)) target = QStringLiteral("元件 ") + part->designator();
        else if (const auto* pad = std::get_if<StudioHole>(&*object)) target = pad->via ? QStringLiteral("过孔") : QStringLiteral("焊盘 ") + pad->name;
        else if (const auto* zone = std::get_if<StudioZone>(&*object)) target = zone->layer == 12 ? QStringLiteral("禁布区") : QStringLiteral("矩形填充");
        else if (const auto* text = std::get_if<StudioText>(&*object)) target = QStringLiteral("文字 ") + text->value;
        else target = std::holds_alternative<StudioArc>(*object) ? QStringLiteral("圆弧") : QStringLiteral("线段");
        const auto center = m_session.document().itemBounds(row).center();
        QMessageBox confirm(QMessageBox::Question, QStringLiteral("确认删除"),
            QStringLiteral("删除清单第 %1 项：%2？").arg(row + 1).arg(target), QMessageBox::Yes | QMessageBox::Cancel, this);
        confirm.setObjectName(QStringLiteral("studioDeleteConfirm"));
        confirm.setTextFormat(Qt::PlainText);
        confirm.setInformativeText(QStringLiteral("外框中心 (%1, %2) mil，可撤销。").arg(center.x()).arg(center.y()));
        confirm.button(QMessageBox::Yes)->setText(QStringLiteral("删除"));
        confirm.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
        confirm.setDefaultButton(QMessageBox::Cancel);
        if (confirm.exec() != QMessageBox::Yes || (forcePrompt && m_canvas->selectedRow() != row)) return;
    }
    if (!m_session.removeItem(row, revision)) {
        m_status->setText(QStringLiteral("无法删除该对象，请重新选择。"));
        return;
    }
    m_start.reset();
    refresh();
}

void StudioDialog::updateBoardSize() {
    QString error;
    m_start.reset();
    m_session.resizeBoard(m_width->value(), m_height->value(), &error);
    refresh();
    if (!error.isEmpty()) m_status->setText(error);
}

void StudioDialog::saveCurrent() {
    if (!m_session.ownsOutput()) { saveAs(); return; }
    if (!m_session.dirty()) { refresh(); return; }
    if (const auto error = m_session.outputConflict(); !error.isEmpty()) { m_status->setText(error); return; }
    const auto revision=m_session.revision();
    const auto path=m_session.path();
    QMessageBox box(QMessageBox::Question,QStringLiteral("确认更新独立画板"),{},QMessageBox::Yes|QMessageBox::Cancel,this);
    box.setObjectName(QStringLiteral("confirmOwnedSave"));
    box.setTextFormat(Qt::PlainText);
    box.setText(QStringLiteral("先在同目录另存旧版备份，再更新本窗口创建的文件：\n")+path);
    box.button(QMessageBox::Yes)->setText(QStringLiteral("备份并更新"));
    box.button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
    box.setDefaultButton(QMessageBox::Cancel);
    if (box.exec()!=QMessageBox::Yes) return;
    QString backup;
    const auto reason=m_session.saveOwned(revision,path,&backup);
    refresh();
    if (!reason.isEmpty()) m_status->setText(reason);
    else m_status->setText(m_status->text()+QStringLiteral(" · 旧版备份：")+QFileInfo(backup).fileName());
}

void StudioDialog::saveAs() {
    QFileDialog dialog(this, QStringLiteral("另存独立画板为新 PCB"), {}, QStringLiteral("PCB FILE 4 (*.pcb)"));
    dialog.setObjectName(QStringLiteral("studioSaveDialog"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return;
    QString path = dialog.selectedFiles().first();
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".pcb");
    const auto error = m_session.saveAs(path);
    refresh();
    m_status->setText(error.isEmpty() ? m_status->text() + QStringLiteral(" · 已另存：") + QFileInfo(path).fileName() : error);
}

void StudioDialog::openProject() {
    if (m_session.dirty()) {
        m_status->setText(QStringLiteral("独立项目有未保存修改；请先另存，未保存内容保留在当前窗口。"));
        return;
    }
    QFileDialog dialog(this, QStringLiteral("打开独立画板 PCB"), {}, QStringLiteral("PCB FILE 4 (*.pcb)"));
    dialog.setObjectName(QStringLiteral("studioOpenDialog"));
    dialog.setAcceptMode(QFileDialog::AcceptOpen);
    dialog.setFileMode(QFileDialog::ExistingFile);
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return;
    QString error;
    if (!m_session.loadFile(dialog.selectedFiles().first(), &error)) {
        m_status->setText(QStringLiteral("独立板图打开失败：") + error);
        return;
    }
    syncNetwork(true);
    m_canvas->fit();
    m_start.reset();
    refresh();
    m_status->setText(m_status->text() + QStringLiteral(" · 已重开：") + QFileInfo(m_session.path()).fileName());
}

bool StudioDialog::confirmDiscard() {
    if (!m_session.dirty()) return true;
    QMessageBox prompt(QMessageBox::Warning, QStringLiteral("独立画板有未保存修改"),
        QStringLiteral("关闭将放弃独立画板的未保存内容。主窗口当前工作副本不受影响。"), QMessageBox::Cancel, this);
    auto* discard = prompt.addButton(QStringLiteral("放弃独立项目并关闭"), QMessageBox::DestructiveRole);
    prompt.setDefaultButton(QMessageBox::Cancel);
    prompt.exec();
    return prompt.clickedButton() == discard;
}

void StudioDialog::reject() {
    if (!m_confirmedClose && !confirmDiscard()) return;
    m_confirmedClose = false;
    QDialog::reject();
}

void StudioDialog::closeEvent(QCloseEvent* event) {
    if (m_session.dirty() && !confirmDiscard()) {
        event->ignore();
        return;
    }
    m_confirmedClose = true;
    QDialog::closeEvent(event);
    m_confirmedClose = false;
}

}
#include "StudioDialog.moc"
