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
class TextTargets final : public QAbstractListModel {
public:
    TextTargets(const BoardDocument& board,const BoardCanvas& canvas,const QString& exact,QObject* parent)
        : QAbstractListModel(parent),m_board(board),m_canvas(canvas),m_exact(exact) {}

    void filter(const QString& query) {
        beginResetModel();
        m_rows.clear();
        for (qsizetype i=0;i<m_board.texts.size();++i) {
            const auto& t=m_board.texts.at(i);
            if (!m_canvas.layerVisible(t.layer) || t.value.trimmed().isEmpty()) continue;
            if (!m_exact.isEmpty()) {
                if (t.source.component>=0 || t.value.compare(m_exact,Qt::CaseInsensitive)!=0) continue;
            } else if (!t.value.contains(query,Qt::CaseInsensitive)) continue;
            m_rows.append(i);
        }
        endResetModel();
    }
    int rowCount(const QModelIndex& parent={}) const override {
        return parent.isValid() ? 0 : int(m_rows.size());
    }
    const BoardText* item(const QModelIndex& index) const {
        if (index.model()!=this || index.row()<0 || index.row()>=m_rows.size()) return nullptr;
        return &m_board.texts.at(m_rows.at(index.row()));
    }
    QVariant data(const QModelIndex& index,int role) const override {
        if (role!=Qt::DisplayRole) return {};
        const auto* t=item(index);
        if (!t) return {};
        const auto owner=t->source.component;
        const auto source=owner<0 ? QStringLiteral("自由文字")
            : QStringLiteral("元件 %1").arg(m_board.components.at(owner).designator.left(40));
        const auto snippet=t->value.size()>96 ? t->value.left(96)+QStringLiteral("…") : t->value;
        return QStringLiteral("第 %1 行 · %2 · (%3, %4) mil · %5 · %6")
            .arg(t->source.line).arg(layerName(t->layer)).arg(t->position.x()).arg(t->position.y()).arg(source,snippet);
    }
private:
    const BoardDocument& m_board;
    const BoardCanvas& m_canvas;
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

void MainWindow::jumpStringDialog(const QString& exact) {
    const auto state=fileState();
    if (!state.document || state.document->texts.isEmpty()) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("jumpStringDialog"));
    dialog.setWindowTitle(QStringLiteral("按文字跳转"));
    dialog.resize(650,410);
    auto* layout=new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(exact.isEmpty() ? QStringLiteral("在可见图层中查找自由文字和元件文字，不区分大小写。")
        : QStringLiteral("KEY 只匹配可见自由文字的完整正文，不区分大小写。"),&dialog));
    auto* search=new QLineEdit(&dialog);
    search->setObjectName(QStringLiteral("jumpStringSearch"));
    // 旧板一行可达 64 KiB，查询和正文都不能在 32767 字符处截断。
    search->setMaxLength(65536);
    search->setPlaceholderText(QStringLiteral("输入正文片段，留空列出全部"));
    search->setReadOnly(!exact.isEmpty());
    search->setClearButtonEnabled(exact.isEmpty());
    search->setText(exact);
    layout->addWidget(search);
    auto* list=new QListView(&dialog);
    list->setObjectName(QStringLiteral("jumpStringList"));
    list->setUniformItemSizes(true);
    auto* model=new TextTargets(*state.document,*m_canvas,exact,list);
    list->setModel(model);
    layout->addWidget(list);
    auto* note=new QLabel(&dialog);
    note->setObjectName(QStringLiteral("jumpStringNotice"));
    layout->addWidget(note);
    auto* body=new QLineEdit(&dialog);
    body->setObjectName(QStringLiteral("jumpStringBody"));
    body->setMaxLength(search->maxLength());
    body->setReadOnly(true);
    layout->addWidget(body);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(QStringLiteral("居中到文字基准点"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    layout->addWidget(buttons);
    const auto sync=[=] {
        const auto* t=model->item(list->currentIndex());
        body->setText(t ? t->value : QString());
        body->setCursorPosition(0);
        ok->setEnabled(t!=nullptr);
    };
    const auto refresh=[=] {
        model->filter(search->text());
        const auto count=model->rowCount();
        note->setText(count ? QStringLiteral("匹配 %1 项。请核对图层、坐标和下方正文后再居中。").arg(count)
                            : QStringLiteral("没有匹配的可见文字，请检查正文和图层显隐。"));
        list->setCurrentIndex(count==1 ? model->index(0,0) : QModelIndex());
        sync();
    };
    connect(list->selectionModel(),&QItemSelectionModel::currentChanged,&dialog,sync);
    connect(search,&QLineEdit::textChanged,&dialog,refresh);
    refresh();
    search->setFocus();
    confirmJump(state,dialog,buttons,[&]() -> std::optional<QPointF> {
        const auto* t=model->item(list->currentIndex());
        if (!t || !m_canvas->layerVisible(t->layer)) return {};
        return t->position;
    });
}
}
