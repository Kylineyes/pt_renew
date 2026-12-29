#include "ui/MainWindow.h"
#include "ui/BoardCanvas.h"
#include "ui/LibraryBrowser.h"
#include <QAbstractListModel>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPushButton>
#include <QVBoxLayout>

namespace pt {
namespace {
struct NamedTarget {
    QString name;
    QPointF position;
    int layer;
    PrimitiveSource source;
};

// 同一元件的引脚共用位号匹配进度，跨越连字符的查询也不必逐脚复制长位号。
class PinFilter {
public:
    explicit PinFilter(const QString& query) : m_query(query.toCaseFolded()),m_fallback(m_query.size(),0) {
        for (qsizetype i=1;i<m_query.size();++i)
            m_fallback[i]=advance(m_fallback.at(i-1),m_query.at(i));
    }
    bool matches(const BoardDocument& board,const Pad& pad) {
        if (m_query.isEmpty()) return true;
        const auto owner=pad.source.component;
        if (owner<0) return pad.name.contains(m_query,Qt::CaseInsensitive);
        if (owner!=m_owner) {
            m_owner=owner;
            m_prefix=scan(0,board.components.at(owner).designator);
            if (m_prefix<m_query.size()) m_prefix=advance(m_prefix,'-');
        }
        return m_prefix==m_query.size() || scan(m_prefix,pad.name)==m_query.size();
    }
private:
    qsizetype advance(qsizetype matched,QChar ch) const {
        while (matched && m_query.at(matched)!=ch) matched=m_fallback.at(matched-1);
        return matched+(m_query.at(matched)==ch);
    }
    qsizetype scan(qsizetype matched,const QString& value) const {
        for (const auto ch : value) {
            matched=advance(matched,ch.toCaseFolded());
            if (matched==m_query.size()) break;
        }
        return matched;
    }
    const QString m_query;
    QList<qsizetype> m_fallback;
    qsizetype m_owner=-1,m_prefix=0;
};

class NamedTargets final : public QAbstractListModel {
public:
    NamedTargets(const BoardDocument& board,const BoardCanvas& canvas,PrimitiveKind kind,const QString& exact,QObject* parent)
        : QAbstractListModel(parent),m_board(board),m_canvas(canvas),m_kind(kind),m_exact(exact) {}

    void filter(const QString& query) {
        beginResetModel();
        m_rows.clear();
        if (m_kind==PrimitiveKind::Pad) {
            PinFilter filter(query);
            for (qsizetype i=0;i<m_board.pads.size();++i) {
                const auto& pad=m_board.pads.at(i);
                if (!m_canvas.layerVisible(pad.layer)) continue;
                if (m_exact.isEmpty() ? filter.matches(m_board,pad) : matchesExactPad(pad)) m_rows.append(i);
            }
        } else {
            for (qsizetype i=0;i<m_board.texts.size();++i) {
                const auto& t=m_board.texts.at(i);
                if (!m_canvas.layerVisible(t.layer) || t.value.trimmed().isEmpty()) continue;
                if (!m_exact.isEmpty()) {
                    if (t.source.component>=0 || t.value.compare(m_exact,Qt::CaseInsensitive)!=0) continue;
                } else if (!t.value.contains(query,Qt::CaseInsensitive)) continue;
                m_rows.append(i);
            }
        }
        endResetModel();
    }
    int rowCount(const QModelIndex& parent={}) const override {
        return parent.isValid() ? 0 : int(m_rows.size());
    }
    std::optional<NamedTarget> item(const QModelIndex& index,bool preview=false) const {
        if (index.model()!=this || index.row()<0 || index.row()>=m_rows.size()) return {};
        const auto row=m_rows.at(index.row());
        if (m_kind==PrimitiveKind::Pad) {
            const auto& p=m_board.pads.at(row);
            const auto label=[preview](const QString& name,const QString& missing) {
                if (name.trimmed().isEmpty()) return missing;
                return preview ? name.left(97) : name;
            };
            QString name;
            if (p.source.component<0) name=label(p.name,QStringLiteral("（无名焊盘）"));
            else {
                const auto& ref=m_board.components.at(p.source.component).designator;
                name=label(ref,QStringLiteral("（无位号）"))+'-'+label(p.name,QStringLiteral("（无名引脚）"));
            }
            return NamedTarget{name,p.center,p.layer,p.source};
        }
        const auto& t=m_board.texts.at(row);
        return NamedTarget{t.value,t.position,t.layer,t.source};
    }
    QVariant data(const QModelIndex& index,int role) const override {
        if (role!=Qt::DisplayRole) return {};
        const auto t=item(index,true);
        if (!t) return {};
        const auto owner=t->source.component;
        const auto source=m_kind==PrimitiveKind::Pad
            ? (owner<0 ? QStringLiteral("自由焊盘") : QStringLiteral("元件引脚"))
            : (owner<0 ? QStringLiteral("自由文字") : QStringLiteral("元件 %1").arg(m_board.components.at(owner).designator.left(40)));
        const auto snippet=t->name.size()>96 ? t->name.left(96)+QStringLiteral("…") : t->name;
        return QStringLiteral("第 %1 行 · %2 · (%3, %4) mil · %5 · %6")
            .arg(t->source.line).arg(layerName(t->layer)).arg(t->position.x()).arg(t->position.y()).arg(source,snippet);
    }
private:
    bool matchesExactPad(const Pad& pad) const {
        if (pad.source.component<0) return pad.name.compare(m_exact,Qt::CaseInsensitive)==0;
        const auto& ref=m_board.components.at(pad.source.component).designator;
        // 位号和脚名本身均可含连字符，不按分隔符反推所属元件。
        return ref.size()+1+pad.name.size()==m_exact.size() && !ref.trimmed().isEmpty() && !pad.name.trimmed().isEmpty()
            && (ref+'-'+pad.name).compare(m_exact,Qt::CaseInsensitive)==0;
    }
    const BoardDocument& m_board;
    const BoardCanvas& m_canvas;
    const PrimitiveKind m_kind;
    const QString m_exact;
    QList<qsizetype> m_rows;
};
}

void MainWindow::confirmJump(const FileState& state,QDialog& dialog,QDialogButtonBox* buttons,
                             const std::function<std::optional<QPointF>()>& target) {
    const auto current=[&] {
        return state.document && isCurrent(state) && m_canvas->document()==state.document.get()
            && !m_loading && !m_confirmingDiscard && !m_libraryBrowser->isActiveWindow()
            && trackPlacement().state()==TrackPlacementState::Idle && !m_canvas->measurementMode() && !m_canvas->definingBlock();
    };
    if (!current()) return;
    QObject guard;
    const auto cancel=[&dialog] { if (dialog.isVisible()) dialog.reject(); };
    connect(this,&MainWindow::editingContextRefreshed,&guard,[&] {
        if (!current()) cancel();
    });
    connect(m_canvas,&BoardCanvas::selectionChanged,&guard,cancel);
    connect(m_canvas,&BoardCanvas::trackPlacementContextChanged,&guard,cancel);
    connect(buttons,&QDialogButtonBox::rejected,&guard,cancel);
    connect(buttons,&QDialogButtonBox::accepted,&guard,[&] {
        if (QApplication::activeModalWidget()!=&dialog || !current()) { cancel(); return; }
        const auto point=target();
        if (!point) return;
        m_canvas->centerOn(*point);
        if (dialog.isVisible() && current()) dialog.accept();
    });
    if (dialog.exec()==QDialog::Accepted && current()) m_canvas->setFocus(Qt::ShortcutFocusReason);
}

void MainWindow::jumpNamedDialog(PrimitiveKind kind,const QString& exact) {
    const auto state=fileState();
    const bool pads=kind==PrimitiveKind::Pad;
    if (!state.document || (pads ? state.document->pads.isEmpty() : state.document->texts.isEmpty())) return;
    const auto prefix=pads ? QStringLiteral("jumpPad") : QStringLiteral("jumpString");
    QDialog dialog(this);
    dialog.setObjectName(prefix+"Dialog");
    dialog.setWindowTitle(pads ? QStringLiteral("按引脚或焊盘跳转") : QStringLiteral("按文字跳转"));
    dialog.resize(650,410);
    auto* layout=new QVBoxLayout(&dialog);
    const auto hint=pads
        ? (exact.isEmpty() ? QStringLiteral("按位号-脚名或自由焊盘名查找可见焊盘，不含过孔，不区分大小写。")
                           : QStringLiteral("KEY 完整匹配可见的位号-脚名或自由焊盘名，不区分大小写。"))
        : (exact.isEmpty() ? QStringLiteral("在可见图层中查找自由文字和元件文字，不区分大小写。")
                           : QStringLiteral("KEY 只匹配可见自由文字的完整正文，不区分大小写。"));
    layout->addWidget(new QLabel(hint,&dialog));
    auto* search=new QLineEdit(&dialog);
    search->setObjectName(prefix+"Search");
    // 旧板一行可达 64 KiB，完整引脚名可以由两行和一个连字符组成。
    search->setMaxLength(pads ? 2*65536+1 : 65536);
    search->setPlaceholderText(pads ? QStringLiteral("输入名称片段，如 U1-2，留空列出全部")
                                    : QStringLiteral("输入正文片段，留空列出全部"));
    search->setReadOnly(!exact.isEmpty());
    search->setClearButtonEnabled(exact.isEmpty());
    search->setText(exact);
    layout->addWidget(search);
    auto* list=new QListView(&dialog);
    list->setObjectName(prefix+"List");
    list->setUniformItemSizes(true);
    auto* model=new NamedTargets(*state.document,*m_canvas,kind,exact,list);
    list->setModel(model);
    layout->addWidget(list);
    auto* note=new QLabel(&dialog);
    note->setObjectName(prefix+"Notice");
    layout->addWidget(note);
    auto* body=new QLineEdit(&dialog);
    body->setObjectName(prefix+"Body");
    body->setMaxLength(search->maxLength());
    body->setReadOnly(true);
    layout->addWidget(body);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(pads ? QStringLiteral("居中到焊盘中心") : QStringLiteral("居中到文字基准点"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    layout->addWidget(buttons);
    const auto sync=[=] {
        const auto t=model->item(list->currentIndex());
        body->setText(t ? t->name : QString());
        body->setCursorPosition(0);
        ok->setEnabled(t.has_value());
    };
    const auto refresh=[=] {
        model->filter(search->text());
        const auto count=model->rowCount();
        const auto found=pads ? QStringLiteral("匹配 %1 项。请核对名称和坐标。仅定位，不判定网络归属。")
                              : QStringLiteral("匹配 %1 项。请核对图层、坐标和下方正文后再居中。");
        const auto missing=pads ? QStringLiteral("没有匹配的可见焊盘，请检查名称和图层显隐。")
                                : QStringLiteral("没有匹配的可见文字，请检查正文和图层显隐。");
        note->setText(count ? found.arg(count) : missing);
        list->setCurrentIndex(count==1 ? model->index(0,0) : QModelIndex());
        sync();
    };
    connect(list->selectionModel(),&QItemSelectionModel::currentChanged,&dialog,sync);
    connect(search,&QLineEdit::textChanged,&dialog,refresh);
    refresh();
    search->setFocus();
    confirmJump(state,dialog,buttons,[&]() -> std::optional<QPointF> {
        const auto t=model->item(list->currentIndex());
        if (!t || !m_canvas->layerVisible(t->layer)) return {};
        return t->position;
    });
}
}
