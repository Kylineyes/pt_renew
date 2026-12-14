#pragma once

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

namespace {
struct FinishControl {
    FinishControl() : status(QStringLiteral("场景：P2 / 阶段：verified\nA.PCB 已修改，可撤销")) {
        const auto title = QStringLiteral("诊断宿主，非发行EXE");
        window.setObjectName(QStringLiteral("finishControl"));
        window.setWindowTitle(title);
        window.resize(500, 250);
        auto* layout = new QVBoxLayout(&window);
        layout->addWidget(new QLabel(title, &window));
        auto* state = new QLabel(status, &window);
        state->setTextFormat(Qt::PlainText);
        state->setWordWrap(true);
        layout->addWidget(state);
        proceed = new QPushButton(QStringLiteral("同步探测 B"), &window);
        proceed->setEnabled(false);
        layout->addWidget(proceed);
        finish = new QPushButton(QStringLiteral("正常收尾"), &window);
        layout->addWidget(finish);
    }

    bool initialShowsComplete() const { return shows == 1 && mainShows == 1; }

    QWidget window;
    const QString status;
    QPushButton* proceed = nullptr;
    QPushButton* finish = nullptr;
    int pressed = 0, released = 0, clicked = 0;
    int shows = 0, mainShows = 0, closeEvents = 0, windowCloseEvents = 0;
    qint64 readyAt = 0;
    bool driven = false, userStop = false, drained = false, closeInFlight = false;
};
} // namespace
