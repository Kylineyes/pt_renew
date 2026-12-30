#pragma once

#include <QDialog>

namespace pt {

// 每个命令只执行一次 exec()。关闭时的焦点通知可在窗口仍可见时同步使同一命令失效。
class BoardCommandDialog final : public QDialog {
public:
    using QDialog::QDialog;

    void done(int result) override {
        if (m_finishing) return;
        m_finishing = true;
        QDialog::done(result);
    }

private:
    bool m_finishing = false;
};

}
