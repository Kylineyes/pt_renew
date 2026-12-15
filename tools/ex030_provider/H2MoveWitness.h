#pragma once
// H2 只观察产品发出的信号，不选择走线、不写字段、不主动触发移动。
namespace {
class MoveWitness final : public QObject {
    pt::MainWindow& w;
    pt::BoardCanvas& canvas;
    std::function<void(const char*,J)> record;
    std::function<void(bool,const char*)> check;
    QPointer<QDialog> move;
    QPointer<QLineEdit> x, y;
    QPointer<QPushButton> ok;
    int commands=0, shows=0, edits=0, presses=0, releases=0, accepted=0, clicks=0, destroyed=0;
    S id;

    bool selected() const {
        const auto& s=w.editSession();
        return s.revision()==2 && !s.dirty() && !s.canUndo() && !s.canRedo() &&
            canvas.selection()==pt::PrimitiveId{pt::PrimitiveKind::Track,1} && canvas.document()==s.document().get();
    }
    bool edited() const {
        const auto& s=w.editSession();
        return s.revision()==3 && s.dirty() && s.canUndo() && !s.canRedo() && !canvas.selection() &&
            canvas.document()==s.document().get();
    }
    bool active() const {
        if (!move || !move->isVisible() || !move->isActiveWindow() || QApplication::activeModalWidget()!=move ||
            !x || !y || !ok || !selected() || !ok->isEnabled()) return false;
        const auto h=reinterpret_cast<HWND>(move->internalWinId());
        return h && surface(move)==id && GetForegroundWindow()==h && GetFocus()==h &&
            GetWindow(h,GW_OWNER)==reinterpret_cast<HWND>(w.internalWinId());
    }
    void field(bool first,const S& value) {
        check(active() && !presses && edits==(first?0:1) && QApplication::focusWidget()==(first?x:y) &&
              value==(first?"20":"15") && x->text()=="20" && y->text()==(first?"0":"15"),"移动字段顺序、焦点或值不符");
        ++edits;
        record(first?"move-x":"move-y",{{"hwnd",id},{"value",value}});
    }
public:
    MoveWitness(pt::MainWindow& window,pt::BoardCanvas& board,
                std::function<void(const char*,J)> log,std::function<void(bool,const char*)> need)
        : w(window),canvas(board),record(std::move(log)),check(std::move(need)) {
        connect(&w,&pt::MainWindow::commandInvoked,this,[this](const S& command) {
            check(++commands==1 && command=="move.track" && selected(),"不是唯一的目标走线移动命令");
            record("move-command",{{"command",command}});
        });
    }
    void observe(QDialog* box) {
        check(++shows==1 && commands==1 && selected() && box->parentWidget()==&w &&
              box->objectName()=="moveTrackDialog" && box->windowTitle()=="移动所选自由走线","移动框身份或顺序不符");
        move=box;
        x=box->findChild<QLineEdit*>("moveDeltaX");
        y=box->findChild<QLineEdit*>("moveDeltaY");
        const auto groups=box->findChildren<QDialogButtonBox*>();
        check(groups.size()==1 && box->findChildren<QLineEdit*>().size()==2 && x && y && x!=y &&
              x->text()=="0" && y->text()=="0","移动框初值或字段集合不符");
        ok=groups.first()->button(QDialogButtonBox::Ok);
        check(ok && ok->text()=="移动" && groups.first()->buttons().size()==2,"移动按钮不唯一");
        id=surface(box);
        check(id!="0" && id!=surface(&w),"移动框无独立句柄");
        record("move-shown",{{"hwnd",id}});
        connect(x,&QLineEdit::textChanged,this,[this](const S& v){ field(true,v); });
        connect(y,&QLineEdit::textChanged,this,[this](const S& v){ field(false,v); });
        connect(ok,&QPushButton::pressed,this,[this] {
            check(++presses==1 && active() && edits==2 && ok->isDown() && x->text()=="20" && y->text()=="15",
                  "原框移动按下次序不符");
            record("move-pressed",{{"hwnd",id}});
        });
        connect(ok,&QPushButton::released,this,[this] {
            check(++releases==1 && presses==1 && active() && !ok->isDown(),"原框移动释放次序不符");
            record("move-released",{{"hwnd",id}});
        });
        connect(box,&QDialog::accepted,this,[this] {
            check(++accepted==1 && releases==1 && !clicks && edited(),"产品未按序接受移动");
            record("move-accepted",{{"hwnd",id}});
        });
        connect(ok,&QPushButton::clicked,this,[this] {
            check(++clicks==1 && accepted==1 && edited(),"移动点击无对应接受信号");
            record("move-clicked",{{"hwnd",id}});
        });
        connect(box,&QDialog::rejected,this,[this]{ check(false,"移动框被取消"); });
        connect(box,&QObject::destroyed,this,[this] {
            check(++destroyed==1 && clicks==1 && edited(),"原移动框未经提交即销毁");
            record("move-destroyed",{{"hwnd",id}});
        });
    }
    bool complete() const {
        return destroyed==1 && !move && !x && !y && !ok && edited() && !QApplication::activeModalWidget() &&
            !IsWindow(reinterpret_cast<HWND>(quintptr(id.toULongLong())));
    }
    const S& handleId() const { return id; }
};
} // namespace
