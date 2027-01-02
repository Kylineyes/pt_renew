#include "../PadPairFixture.h"
#include "../FileDialogTestEnvironment.h"

#include <QGenericPlugin>
#include <QtTest/QTest>
#include <QtWidgets>
#include <cstdlib>

namespace {
void eventLine(const QString& text) {
    QFile file("events.txt");
    const auto bytes = text.toUtf8() + '\n';
    if (!file.open(QIODevice::Append) || file.write(bytes) != bytes.size() || !file.flush())
        std::exit(80);
}

#define CHECK(expr) do { if (!(expr)) { \
    eventLine(QStringLiteral("第 %1 行失败：%2").arg(__LINE__).arg(QString::fromUtf8(#expr))); \
    std::exit(81); } } while (false)

template<class T>
T* child(QObject* parent, const char* name = nullptr) {
    auto* item = name ? parent->findChild<T*>(name) : parent->findChild<T*>();
    CHECK(item);
    return item;
}

void snap(const QString& name, QWidget* widget) {
    QTest::qWait(30);
    CHECK(widget && widget->isVisible());
    const auto image = widget->grab();
    QFile file(name + ".png");
    CHECK(file.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    CHECK(!image.isNull() && image.save(&file, "PNG"));
    file.close();
    CHECK(QImage(file.fileName()).size() == image.size());
    eventLine(name);
}

void number(QWidget* dialog, const char* name, int value) {
    auto* box = child<QSpinBox>(dialog, name);
    CHECK(box->isVisible() && box->isEnabled());
    box->setValue(value);
    CHECK(box->value() == value);
}

// 模态框可能在触发调用的嵌套事件循环中打开；定时器的寿命不能超过本次调用。
template<class Trigger, class Inspect>
void dialog(const char* name, Trigger trigger, Inspect inspect) {
    auto* previous = qApp->activeModalWidget();
    bool done = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&] {
        auto* current = qobject_cast<QDialog*>(qApp->activeModalWidget());
        if (!current || current == previous) return;
        timer.stop();
        CHECK(name ? current->objectName() == name : qobject_cast<QFileDialog*>(current) != nullptr);
        QPointer<QDialog> guard(current);
        inspect(current);
        CHECK(!guard || !guard->isVisible());
        done = true;
    });
    timer.start(30);
    trigger();
    CHECK(QTest::qWaitFor([&] { return done; }, 5000));
}

class Workflow {
    QMainWindow* main;
    QWidget* canvas;

    QAction* action(const char* id) const { return child<QAction>(main, id); }
    void invoke(const char* id) const {
        auto* command = action(id);
        CHECK(command->isEnabled());
        command->trigger();
    }
    void focus() const {
        main->activateWindow();
        canvas->setFocus();
        CHECK(QTest::qWaitFor([&] { return canvas->hasFocus(); }));
    }
    void file(const QString& name, bool save) const {
        CHECK(QFileInfo::exists(name) != save);
        dialog(nullptr, [&] { invoke(save ? "file.save_as" : "file.open"); }, [&](QDialog* box) {
            auto* edit = child<QLineEdit>(box, "fileNameEdit");
            edit->setText(QDir::toNativeSeparators(QDir::current().absoluteFilePath(name)));
            QTest::keyClick(edit, Qt::Key_Return);
        });
        CHECK(QTest::qWaitFor([&] {
            return save ? QFileInfo(name).size() > 0 :
                main->windowTitle().contains(name) && action("file.save_as")->isEnabled();
        }, 5000));
    }
    void save(const QString& stage) const { file(stage + ".pcb", true); }
    void pick(int x, int y) const {
        dialog("jumpLocationDialog", [&] { invoke("jump.location"); }, [&](QDialog* box) {
            child<QLineEdit>(box, "jumpX")->setText(QString::number(x));
            child<QLineEdit>(box, "jumpY")->setText(QString::number(y));
            child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
        });
        focus();
        QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center());
    }
    void move(bool arc, bool cancel) const {
        focus();
        auto* text = action("move.string");
        CHECK(action("move.arc")->isEnabled() == arc && text->isEnabled() != arc);
        QTest::keyClick(canvas, Qt::Key_M);
        auto* menu = child<QMenu>(main, "menu.M");
        CHECK(QTest::qWaitFor([&] { return menu->isVisible(); }));
        if (cancel || arc) snap(arc ? "arc-menu" : "menu", menu);
        dialog("silkDialog", [&] {
            if (arc || cancel) QTest::keyClick(menu, arc ? Qt::Key_A : Qt::Key_S);
            else QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(text).center());
        }, [&](QDialog* box) {
            auto* apply = child<QPushButton>(box, "silkApply");
            CHECK(box->windowTitle().contains("移动自由丝印"));
            CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
            CHECK(child<QSpinBox>(box, "silkX")->hasFocus());
            CHECK(!child<QSpinBox>(box, "silkHeight")->isEnabled());
            CHECK(!child<QSpinBox>(box, "silkStroke")->isEnabled());
            if (arc) {
                auto* mask = child<QSpinBox>(box, "silkQuadrants");
                CHECK(mask->value() == 9 && !mask->isEnabled());
                number(box, "silkX", 850);
                snap("arc", box);
            } else {
                auto* value = child<QLineEdit>(box, "silkValue");
                auto* direction = child<QComboBox>(box, "silkDirection");
                CHECK(value->isReadOnly() && value->text() == "FA");
                CHECK(!direction->isEnabled() && direction->currentIndex() == 1);
                if (cancel) {
                    apply->click();
                    CHECK(box->isVisible() && child<QLabel>(box, "silkNotice")->text().contains("没有变化"));
                    snap("no-change", box);
                }
                number(box, "silkY", 350);
                snap(cancel ? "cancel" : "text", box);
            }
            if (cancel) QTest::keyClick(box->focusWidget(), Qt::Key_Return);
            else apply->click();
        });
    }
    void moves() const {
        CHECK(!action("move.string")->isEnabled() && !action("move.arc")->isEnabled());
        pick(1420, 580);
        snap("selected", main);
        move(false, true);
        CHECK(!action("edit.undo")->isEnabled());
        save("cancel");
        move(false, false);
        save("text");
        invoke("view.reset");
        snap("text-result", main);
        pick(590, 800);
        snap("arc-selected", main);
        move(true, false);
        invoke("view.reset");
        snap("result", main);
        save("both");
        invoke("edit.undo");
        snap("undo", main);
        save("undo");
        invoke("edit.undo");
        save("original");
        invoke("edit.redo");
        invoke("edit.redo");
    }
    void macros() const {
        dialog("boardKeyDialog", [&] { invoke("setup.keys"); }, [&](QDialog* box) {
            auto* list = child<QListWidget>(box, "boardKeyList");
            auto add = [&](const QString& trigger, const QString& body) {
                dialog("keyEditor", [&] { child<QPushButton>(box, "boardKeyNew")->click(); }, [&](QDialog* editor) {
                    child<QLineEdit>(editor, "legacyName")->setText(trigger);
                    child<QLineEdit>(editor, "legacyTrigger")->setText(trigger);
                    child<QPlainTextEdit>(editor, "legacyInput")->setPlainText(body);
                    child<QPushButton>(editor, "commitLegacy")->click();
                });
            };
            const QString start = "<ESC>\n<ESC>\n";
            const auto ps = start + "P\nS";
            const auto es = start + "E\nS\n<ENTER>\n";
            const auto ea = start + "E\nA\n<ENTER>\n";
            add("<F7>", ps + "\na\n+\n \n<\nF\n1\n>\n|\n:\n<ENTER>");
            add("<F8>", es + "T\nA\n:\n \nB\n<ENTER>");
            add("<F2>", es + "S\n8\n0\n<ENTER>");
            add("<F4>", es + "L\n9\n0\n<ENTER>");
            add("<SHIFT-F7>", ea + "R\n1\n2\n0\n<ENTER>");
            add("<SHIFT-F8>", ea + "W\n1\n2\n<ENTER>");
            add("<SHIFT-F2>", ea + "W");
            add("<SHIFT-F4>", ps);
            add("<ALT-F2>", "<PGUP>\n" + ps + "\na\n<ENTER>");
            CHECK(list->count() == 9);
            for (int i = 0; i < 9; ++i) CHECK(list->item(i)->text().contains(i < 8 ? "可绑定" : "仅保留"));
            snap("keys", box);
            if (hasWidthKey()) {
                add("<ALT-F7>", start + "E\nT\n<ENTER>\nW\n4\n5\n<ENTER>");
                CHECK(list->count() == 10 && list->item(9)->text().contains("参数须核对"));
            }
            if (hasCurrentLandKey()) {
                add("<ALT-F8>", start + "C\nP\nX\n9\n5\n<ENTER>");
                add("<ALT-F3>", start + "C\nV\n6\n0\n<ENTER>\n" + start + "C\nV\nH\n5\n1\n<ENTER>");
                CHECK(list->count() == 12);
                for (int i : {10, 11}) CHECK(list->item(i)->text().contains("参数须核对"));
            }
            if (hasSilkPlaceKey()) {
                const auto fill = start + "P\nF\n", arc = start + "P\nA\n";
                add("<SHIFT-F5>", start + "C\nA\n1\n6\n<ENTER>");
                add("<SHIFT-F6>", start + "C\nS\n6\n4\n<ENTER>");
                add("<SHIFT-F9>", fill + "X\n1\n2\n0\n<ENTER>\n" + fill + "Y\n4\n0\n<ENTER>");
                add("<SHIFT-F10>", arc + "R\n7\n0\n<ENTER>\n" + arc + "W\n1\n2\n<ENTER>\n" + arc + "Q\n9\n<ENTER>");
                CHECK(list->count() == 16);
                for (int i = 12; i < 16; ++i) {
                    CHECK(list->item(i)->text().contains("可绑定 · 1 步"));
                    CHECK(list->item(i)->text().contains("PT Renew 专用") == (i >= 14));
                }
            }
            if (QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 173)) {
                add("<SHIFT-F3>", start + "U\nE\n2\n<ENTER>");
                CHECK(list->count() == 17 && list->item(16)->text().contains("可绑定"));
            }
            child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
        });
    }
    enum Decision { Cancel, Apply, Invalid, Place };
    void key(Qt::Key trigger, bool shift, const char* field, const QString& value,
             const QString& shot, Decision decision) const {
        focus();
        dialog("silkDialog", [&] {
            QTest::keyClick(canvas, trigger, shift ? Qt::ShiftModifier : Qt::NoModifier);
        }, [&](QDialog* box) {
            CHECK(box->focusWidget() && box->focusWidget()->objectName() == field);
            CHECK(child<QLabel>(box, "silkKeyHint")->isVisible());
            CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
            if (auto* spin = box->findChild<QSpinBox*>(field)) CHECK(spin->value() == value.toInt());
            else CHECK(child<QLineEdit>(box, field)->text() == value);
            auto* apply = child<QPushButton>(box, "silkApply");
            if (decision == Invalid) {
                apply->click();
                CHECK(box->isVisible() && !child<QLabel>(box, "silkNotice")->text().isEmpty());
            }
            if (decision == Place) {
                number(box, "silkX", 1300);
                number(box, "silkY", 500);
            }
            snap(shot, box);
            if (decision == Apply || decision == Place) apply->click();
            else QTest::keyClick(box->focusWidget(), Qt::Key_Return);
        });
    }
    void keys() const {
        macros();
        key(Qt::Key_F7, false, "silkValue", "a+ <F1>|:", "cancel", Cancel);
        key(Qt::Key_F4, true, "silkValue", "", "blank", Cancel);
        CHECK(!action("edit.undo")->isEnabled());
        save("cancel");
        pick(110, 1120);
        CHECK(action("edit.string")->isEnabled());
        key(Qt::Key_F4, false, "silkStroke", "90", "invalid", Invalid);
        key(Qt::Key_F8, false, "silkValue", "A: B", "body", Apply);
        pick(110, 1120);
        key(Qt::Key_F2, false, "silkHeight", "80", "height", Apply);
        save("text");
        pick(590, 800);
        CHECK(action("edit.arc")->isEnabled());
        key(Qt::Key_F2, true, "silkStroke", "8", "focus", Cancel);
        key(Qt::Key_F7, true, "silkHeight", "120", "radius", Apply);
        pick(620, 800);
        key(Qt::Key_F8, true, "silkStroke", "12", "width", Apply);
        save("edited");
        invoke("view.reset");
        snap("before-place", main);
        key(Qt::Key_F7, false, "silkValue", "a+ <F1>|:", "place", Place);
        save("placed");
        snap("result", main);
        invoke("edit.undo");
        save("undo");
        invoke("edit.redo");
    }
    // 历史 0.165 候选仍只走原场景。新检查排在重开之后，不改变原截图和板图对照。
    bool hasWidthKey() const {
        return QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 167);
    }
    void widthKey() const {
        pick(500, 100);
        CHECK(action("edit.width")->isEnabled());
        dialog("freeWidthDialog", [&] { QTest::keyClick(canvas, Qt::Key_F7, Qt::AltModifier); }, [&](QDialog* box) {
            auto* width = child<QSpinBox>(box, "freeWidthValue");
            CHECK(QTest::qWaitFor([&] { return width->hasFocus(); }, 2000));
            CHECK(box->focusWidget() == width && width->value() == 45);
            CHECK(child<QLabel>(box, "freeWidthKeyHint")->text().contains("建议 45 mil"));
            CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
            QTest::keyClicks(width, "48");
            CHECK(width->value() == 48);
            child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
        });
        const auto inspectWidth = [&](int expected) {
            pick(500, 100);
            dialog("freeWidthDialog", [&] { invoke("edit.width"); }, [&](QDialog* box) {
                CHECK(!box->findChild<QLabel*>("freeWidthKeyHint"));
                CHECK(child<QSpinBox>(box, "freeWidthValue")->value() == expected);
                box->reject();
            });
        };
        inspectWidth(48);
        invoke("edit.undo");
        inspectWidth(12);
        CHECK(!action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled());
        eventLine("width-key:45->48->12");
    }
    bool hasCurrentLandKey() const {
        return QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 168);
    }
    void currentLandKey() const {
        for (bool via : {false, true}) {
            focus();
            dialog("boardLandDialog", [&] {
                QTest::keyClick(canvas, via ? Qt::Key_F3 : Qt::Key_F8, Qt::AltModifier);
            }, [&](QDialog* box) {
                auto* w = child<QSpinBox>(box, "landWidth");
                CHECK(QTest::qWaitFor([&] { return w->hasFocus(); }, 2000));
                CHECK(w->value() == (via ? 60 : 95) && child<QLabel>(box, "landKeyHint")->isVisible());
                CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
                auto* ok = child<QPushButton>(box, "landConfirm");
                if (via) {
                    CHECK(child<QSpinBox>(box, "landDrill")->value() == 51);
                    ok->click();
                    CHECK(box->isVisible() && child<QLabel>(box, "landNotice")->text().contains("5 mil"));
                    number(box, "landDrill", 50);
                } else QTest::keyClicks(w, "96");
                ok->click();
            });
            dialog("boardLandDialog", [&] { invoke(via ? "place.via" : "place.pad"); }, [&](QDialog* box) {
                CHECK(!box->findChild<QLabel*>("landKeyHint") && child<QSpinBox>(box, "landX")->isVisible());
                CHECK(child<QSpinBox>(box, "landWidth")->value() == (via ? 60 : 96));
                CHECK(child<QSpinBox>(box, via ? "landDrill" : "landHeight")->value() == (via ? 50 : 80));
                box->reject();
            });
            CHECK(!action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled() && !action("edit.repeat")->isEnabled());
        }
        eventLine("current-land:95->96x80,60/51->60/50");
    }
    bool hasSilkPlaceKey() const {
        return QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 169);
    }
    void silkPlaceKey() const {
        for (bool arc : {false, true}) {
            focus();
            dialog("silkDefaultDialog", [&] {
                QTest::keyClick(canvas, arc ? Qt::Key_F5 : Qt::Key_F6, Qt::ShiftModifier);
            }, [&](QDialog* box) {
                auto* field = child<QSpinBox>(box, arc ? "arcWidth" : "textHeight");
                CHECK(field->hasFocus() && field->value() == (arc ? 16 : 64));
                child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
            });
            CHECK(!action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled());
        }
        for (bool arc : {false, true}) {
            focus();
            dialog("silkDialog", [&] {
                QTest::keyClick(canvas, arc ? Qt::Key_F10 : Qt::Key_F9, Qt::ShiftModifier);
            }, [&](QDialog* box) {
                auto* size = child<QSpinBox>(box, "silkHeight");
                auto* width = child<QSpinBox>(box, "silkStroke");
                CHECK(QTest::qWaitFor([&] { return (arc ? size : width)->hasFocus(); }));
                CHECK(child<QLabel>(box, "silkKeyHint")->text().contains("本次建议"));
                CHECK(size->value() == (arc ? 70 : 40) && width->value() == (arc ? 12 : 120));
                CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
                if (arc) {
                    CHECK(child<QSpinBox>(box, "silkQuadrants")->value() == 9);
                    auto* layer = child<QComboBox>(box, "silkLayer");
                    layer->setCurrentIndex(layer->findData(8));
                } else QTest::keyClicks(width, "125");
                number(box, "silkX", arc ? 1200 : 700);
                number(box, "silkY", 950);
                child<QPushButton>(box, "silkApply")->click();
            });
        }
        invoke("edit.undo");
        CHECK(action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled());
        invoke("edit.redo");
        save("geometry");
        invoke("file.close");
        file("geometry.pcb", false);
        CHECK(!action("edit.undo")->isEnabled() && !action("edit.repeat")->isEnabled());
        for (bool arc : {false, true}) {
            dialog("silkDialog", [&] { invoke(arc ? "place.arc" : "place.string"); }, [&](QDialog* box) {
                CHECK(child<QSpinBox>(box, arc ? "silkStroke" : "silkHeight")->value() == (arc ? 16 : 64));
                if (arc) CHECK(child<QSpinBox>(box, "silkQuadrants")->value() == 15);
                box->reject();
            });
        }
        eventLine("silk-place:125x40,70/12/9,defaults=16/64");
    }
    void landPointer() const {
        for (bool via : {false, true}) {
            // 借助跳转让中心稳定落在非网格点，不依赖屏幕分辨率和字体度量。
            pick(via ? 1295 : 795, via ? 795 : 595);
            dialog("boardLandDialog", [&] {
                if (!via) QTest::keyClick(canvas, Qt::Key_F1);
                else {
                    QTest::keyClick(canvas, Qt::Key_P);
                    auto* menu = child<QMenu>(main, "menu.P");
                    CHECK(QTest::qWaitFor([&] { return menu->isVisible(); }));
                    QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(action("place.via")).center());
                }
            }, [&](QDialog* box) {
                CHECK(child<QSpinBox>(box, "landWidth")->value() == (via ? 60 : 96));
                CHECK(child<QSpinBox>(box, "landDrill")->value() == (via ? 50 : 30));
                QTest::mouseClick(child<QPushButton>(box, "landPointer"), Qt::LeftButton);
            });
            focus();
            CHECK(canvas->hasMouseTracking() && !action("place.pad")->isEnabled());
            const auto center = canvas->rect().center();
            QTest::mouseMove(canvas, center);
            QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, center);
            CHECK(canvas->hasMouseTracking() && !action("place.via")->isEnabled());
            QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, center);
            QTest::keyClick(canvas, Qt::Key_Escape);
            CHECK(!canvas->hasMouseTracking() && action("edit.repeat")->isEnabled());
        }
        invoke("edit.undo");
        CHECK(action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled());
        invoke("edit.redo");
        save("pointer");
        invoke("file.close");
        file("pointer.pcb", false);
        CHECK(!action("edit.undo")->isEnabled() && !action("edit.repeat")->isEnabled());
        pick(800, 600);
        CHECK(action("delete.pad")->isEnabled());
        pick(1300, 800);
        CHECK(action("delete.via")->isEnabled());
        eventLine("land-pointer:800,600+1300,800");
    }
    void silkPointer() const {
        // 复用已录入的 KEY 建议和 C S 字高。先拒绝贴边填充，再放置弧、填充和镜像文字。
        for (int step : {0, 1, 2, 3}) {
            const bool arc = step == 1, text = step == 3;
            pick(step == 0 ? 1895 : arc ? 445 : text ? 1495 : 895, text ? 795 : 395);
            dialog("silkDialog", [&] {
                QTest::keyClick(canvas, text ? Qt::Key_F7 : arc ? Qt::Key_F10 : Qt::Key_F9,
                                text ? Qt::NoModifier : Qt::ShiftModifier);
            }, [&](QDialog* box) {
                CHECK(child<QLabel>(box, "silkKeyHint")->isVisible());
                CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
                CHECK(child<QSpinBox>(box, "silkHeight")->value() == (arc ? 70 : text ? 64 : 40));
                CHECK(child<QSpinBox>(box, "silkStroke")->value() == (arc ? 12 : text ? 6 : 120));
                if (arc) CHECK(child<QSpinBox>(box, "silkQuadrants")->value() == 9);
                if (text) {
                    CHECK(child<QLineEdit>(box, "silkValue")->text() == "a+ <F1>|:");
                    child<QComboBox>(box, "silkDirection")->setCurrentIndex(3);
                    child<QCheckBox>(box, "silkMirror")->click();
                }
                auto* layer = child<QComboBox>(box, "silkLayer");
                layer->setCurrentIndex(layer->findData(arc || text ? 8 : 7));
                number(box, "silkX", 999999);
                QTest::mouseClick(child<QPushButton>(box, "silkPointer"), Qt::LeftButton);
            });
            focus();
            const auto center = canvas->rect().center();
            CHECK(canvas->hasMouseTracking() && !action("place.pad")->isEnabled());
            QTest::mouseMove(canvas, center + QPoint(35, 20));
            QTest::mouseMove(canvas, center);
            QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, center);
            CHECK(canvas->hasMouseTracking() && !action("place.arc")->isEnabled());
            if (arc) QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, center);
            QTest::keyClick(canvas, Qt::Key_Escape);
            CHECK(!canvas->hasMouseTracking() && action("edit.repeat")->isEnabled() == (step != 0));
            if (arc) invoke("edit.undo"); // 同点丝印不查重叠，两次点击是两笔，撤销后应还留一笔。
            CHECK(action("edit.undo")->isEnabled() == (step != 0));
        }
        invoke("edit.undo");
        save("silk-pointer-undo");
        invoke("edit.redo");
        save("silk-pointer");
        invoke("file.close");
        file("silk-pointer.pcb", false);
        CHECK(!action("edit.undo")->isEnabled() && !action("edit.repeat")->isEnabled());
        pick(520, 400);
        CHECK(action("delete.arc")->isEnabled());
        pick(950, 420);
        CHECK(action("delete.fill")->isEnabled());
        pick(1480, 770);
        CHECK(action("delete.string")->isEnabled());
        eventLine("silk-pointer:reject,450,400+900,400+1500,800/19");
    }
    void pointerMove() const {
        // 用真实菜单和鼠标移动现有对象。取点均在跳转后的视口中心，不从程序读回预期坐标。
        for (int step : {0, 1, 2}) {
            const bool line = step == 2;
            if (line) pick(500, 100);
            else if (step) pick(950, 420);
            else pick(905, 405);
            auto* command = action(line ? "move.track" : "move.fill");
            CHECK(command->isEnabled());
            QTest::keyClick(canvas, Qt::Key_M);
            auto* menu = child<QMenu>(main, "menu.M");
            CHECK(QTest::qWaitFor([&] { return menu->isVisible(); }));
            dialog(line ? "moveTrackDialog" : "silkDialog", [&] {
                if (line) QTest::mouseClick(menu, Qt::LeftButton, Qt::NoModifier, menu->actionGeometry(command).center());
                else QTest::keyClick(menu, Qt::Key_F);
            }, [&](QDialog* box) {
                if (line) child<QLineEdit>(box, "moveDeltaX")->setText("-800");
                else number(box, "silkX", 999999);
                QTest::mouseClick(child<QPushButton>(box, "movePointer"), Qt::LeftButton);
            });
            focus();
            CHECK(canvas->hasMouseTracking() && !command->isEnabled());
            const auto center = canvas->rect().center();
            QTest::mouseMove(canvas, center + QPoint(50, -20));
            QTest::mouseMove(canvas, center);
            CHECK(action("edit.undo")->isEnabled() == line);
            QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, center);
            CHECK(canvas->hasMouseTracking() == (step == 0));
            if (!step) QTest::keyClick(canvas, Qt::Key_Escape);
            CHECK(!canvas->hasMouseTracking() && action("edit.undo")->isEnabled() == (step != 0));
        }
        invoke("edit.undo");
        CHECK(action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled());
        save("moved-fill");
        invoke("edit.redo");
        save("moved-line");
        invoke("file.close");
        file("moved-line.pcb", false);
        CHECK(!action("edit.undo")->isEnabled() && !action("edit.repeat")->isEnabled());
        pick(1380, 100);
        CHECK(action("move.track")->isEnabled());
        pick(1050, 450);
        CHECK(action("move.fill")->isEnabled());
        eventLine("pointer-move:reject,fill=950,425+line=500,100,undo,redo,reopen");
    }
    void mixedRestore() const {
        const auto yes = [](QDialog* box) {
            auto* prompt = qobject_cast<QMessageBox*>(box);
            CHECK(prompt && prompt->defaultButton() == prompt->button(QMessageBox::Cancel));
            prompt->button(QMessageBox::Yes)->click();
        };
        pick(800, 600);
        dialog("deleteLandPrompt", [&] { invoke("delete.pad"); }, yes);
        pick(520, 400);
        dialog("deleteSilkPrompt", [&] { invoke("delete.arc"); }, yes);
        pick(1380, 100);
        CHECK(action("delete.track")->isEnabled());
        QTest::keyClick(canvas, Qt::Key_Delete);
        pick(1050, 450);
        dialog("silkDialog", [&] { invoke("move.fill"); }, [&](QDialog* box) {
            number(box, "silkX", 975);
            child<QPushButton>(box, "silkApply")->click();
        });
        dialog("boardLandDialog", [&] { invoke("place.via"); }, [&](QDialog* box) {
            number(box, "landX", 1650);
            number(box, "landY", 300);
            number(box, "landWidth", 60);
            number(box, "landDrill", 20);
            child<QPushButton>(box, "landConfirm")->click();
        });
        focus();
        QTest::keyClick(canvas, Qt::Key_U);
        auto* menu = child<QMenu>(main, "menu.U");
        CHECK(QTest::qWaitFor([&] { return menu->isVisible(); }));
        dialog("restoreTracksDialog", [&] { QTest::keyClick(menu, Qt::Key_U); }, [&](QDialog* box) {
            auto* count = child<QSpinBox>(box, "restoreTrackCount");
            CHECK(count->value() == 1 && count->maximum() == 3);
            CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
            QTest::keyClick(box, Qt::Key_Return);
        });
        save("restore-cancel");
        focus();
        dialog("restoreTracksDialog", [&] { QTest::keyClick(canvas, Qt::Key_F3, Qt::ShiftModifier); }, [&](QDialog* box) {
            CHECK(child<QLabel>(box, "restoreKeyHint")->isVisible());
            CHECK(child<QSpinBox>(box, "restoreTrackCount")->value() == 2);
            number(box, "restoreTrackCount", 3);
            auto* rows = child<QListWidget>(box, "restoreTrackRows");
            CHECK(rows->count() == 3 && rows->item(0)->text().contains("走线"));
            CHECK(rows->item(1)->text().contains("丝印弧") && rows->item(2)->text().contains("焊盘"));
            child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
        });
        CHECK(!action("edit.undelete")->isEnabled() && action("edit.repeat")->isEnabled());
        invoke("edit.undo");
        CHECK(action("edit.undelete")->isEnabled());
        save("restore-undo");
        invoke("edit.redo");
        save("restored");
        invoke("file.close");
        file("restored.pcb", false);
        CHECK(!action("edit.undelete")->isEnabled() && !action("edit.undo")->isEnabled());
        pick(800, 600);
        CHECK(action("delete.pad")->isEnabled());
        pick(1380, 100);
        CHECK(action("delete.track")->isEnabled());
        eventLine("mixed-restore:cancel,UE2->3,undo,redo,reopen");
    }
    void mixedBlock() const {
        // 重开后的整板含两面丝印、走线、盘孔。用实际视口拖框，不调用应用内部的选择接口。
        invoke("view.reset");
        focus();
        QTest::keyClick(canvas, Qt::Key_B);
        auto* menu = child<QMenu>(main, "menu.B");
        CHECK(QTest::qWaitFor([&] { return menu->isVisible(); }));
        QTest::keyClick(menu, Qt::Key_D);
        focus();
        const QPoint start(4, 4), end = canvas->rect().bottomRight() - start;
        // 单击无效，Esc 退出；再入框选后短拖也无效，直接拖出有效矩形，不重新发命令。
        auto* info = child<QPlainTextEdit>(main, "selectionText");
        QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, start);
        CHECK(canvas->cursor().shape() == Qt::CrossCursor && info->toPlainText().contains("按住左键拖框"));
        CHECK(!action("block.move")->isEnabled() && !action("edit.undo")->isEnabled());
        QTest::keyClick(canvas, Qt::Key_Escape);
        CHECK(canvas->cursor().shape() == Qt::ArrowCursor && !info->toPlainText().contains("按住左键拖框"));
        QTest::keyClick(canvas, Qt::Key_D, Qt::ControlModifier);
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, start + QPoint(1, 1));
        CHECK(canvas->cursor().shape() == Qt::CrossCursor && !action("block.move")->isEnabled());
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(canvas, end);
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, end);
        const auto summary = info->toPlainText();
        CHECK(canvas->cursor().shape() == Qt::ArrowCursor && !action("edit.undo")->isEnabled());
        CHECK(summary.contains("已框选 12 项") && summary.contains("走线 1") && summary.contains("文字 3"));
        CHECK(action("block.move")->isEnabled());
        CHECK(action("block.copy")->isEnabled() == (QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 175)));
        dialog("mixedBlockDialog", [&] { QTest::keyClick(canvas, Qt::Key_B, Qt::ControlModifier | Qt::ShiftModifier); }, [&](QDialog* box) {
            auto* buttons = child<QDialogButtonBox>(box);
            CHECK(buttons->button(QDialogButtonBox::Cancel)->isDefault());
            auto* y = child<QLineEdit>(box, "moveDeltaY");
            y->setText("-90");
            buttons->button(QDialogButtonBox::Ok)->click();
            CHECK(box->isVisible() && child<QLabel>(box, "moveError")->text().contains("板边"));
            y->setText("50");
            buttons->button(QDialogButtonBox::Ok)->click();
        });
        invoke("edit.undo");
        CHECK(!action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled());
        save("block-undo");
        invoke("edit.redo");
        save("block-moved");
        invoke("file.close");
        file("block-moved.pcb", false);
        CHECK(!action("edit.undo")->isEnabled() && !action("block.move")->isEnabled());
        pick(800, 650);
        CHECK(action("delete.pad")->isEnabled());
        pick(1300, 850);
        CHECK(action("delete.via")->isEnabled());
        eventLine("mixed-block:12,reject,dy=50,undo,redo,reopen");
    }
    void mixedCopy() const {
        // 在重开的上移板上居中，框入通孔焊盘与丝印填充。仅通过真实菜单、鼠标和对话框操作。
        invoke("view.reset");
        pick(920, 565);
        QTest::keyClick(canvas, Qt::Key_D, Qt::ControlModifier);
        const auto center = canvas->rect().center();
        const auto scale = qMin((canvas->width() - 80) / 2008., (canvas->height() - 80) / 1650.);
        const QPoint radius(qRound(214 * scale), qRound(155 * scale));
        QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, center - radius);
        QTest::mouseMove(canvas, center + radius);
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, center + radius);
        const auto summary = child<QPlainTextEdit>(main, "selectionText")->toPlainText();
        CHECK(summary.contains("已框选 2 项") && summary.contains("焊盘 1") && summary.contains("填充 1"));
        CHECK(action("block.copy")->isEnabled() && !action("edit.repeat")->isEnabled());
        focus();
        QTest::keyClick(canvas, Qt::Key_B);
        auto* block = child<QMenu>(main, "menu.B");
        CHECK(QTest::qWaitFor([&] { return block->isVisible(); }));
        dialog("mixedCopyDialog", [&] { QTest::keyClick(block, Qt::Key_C); }, [&](QDialog* box) {
            auto* buttons = child<QDialogButtonBox>(box);
            CHECK(buttons->button(QDialogButtonBox::Cancel)->isDefault());
            child<QLineEdit>(box, "copyCount")->setText("2");
            auto* x = child<QLineEdit>(box, "moveDeltaX");
            x->setText("-100");
            child<QLineEdit>(box, "moveDeltaY")->setText("0");
            buttons->button(QDialogButtonBox::Ok)->click();
            CHECK(box->isVisible() && child<QLabel>(box, "moveError")->text().contains("10 mil"));
            x->setText("-225");
            buttons->button(QDialogButtonBox::Ok)->click();
        });
        CHECK(action("edit.repeat")->isEnabled());
        focus();
        QTest::keyClick(canvas, Qt::Key_R);
        auto* repeat = child<QMenu>(main, "menu.R");
        CHECK(QTest::qWaitFor([&] { return repeat->isVisible(); }));
        dialog("mixedCopyDialog", [&] { QTest::keyClick(repeat, Qt::Key_R); }, [&](QDialog* box) {
            CHECK(child<QLineEdit>(box, "moveDeltaX")->text() == "-225");
            CHECK(child<QLineEdit>(box, "copyCount")->text() == "2");
            child<QLineEdit>(box, "copyCount")->setText("1");
            child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
        });
        invoke("edit.undo");
        save("copy-array");
        invoke("edit.undo");
        CHECK(!action("edit.repeat")->isEnabled() && !action("edit.undo")->isEnabled());
        invoke("edit.redo");
        invoke("edit.redo");
        save("copy-repeat");
        invoke("file.close");
        file("copy-repeat.pcb", false);
        CHECK(!action("edit.repeat")->isEnabled() && !action("edit.undo")->isEnabled());
        pick(125, 650);
        CHECK(action("delete.pad")->isEnabled());
        eventLine("mixed-copy:pad+fill,reject,2x-225,repeat1,undo,redo,reopen");
    }
    void identifyNetwork() const {
        pick(125,650);
        CHECK(action("netlist.identify")->isEnabled());
        focus();QTest::keyClick(canvas,Qt::Key_I,Qt::ControlModifier|Qt::AltModifier);
        auto* info=child<QPlainTextEdit>(main,"netIdentification");
        CHECK(QTest::qWaitFor([&] { return info->toPlainText().contains("铜模型覆盖不完整"); },15000));
        CHECK(info->isVisible() && info->toPlainText().contains("网络来源：无"));
        CHECK(info->toPlainText().contains("第七附加字段") && !child<QPushButton>(main,"netIdentifyLocate")->isEnabled());
        CHECK(!action("edit.undo")->isEnabled() && !action("file.save")->isEnabled());
        focus();QTest::keyClick(canvas,Qt::Key_Escape);
        CHECK(info->toPlainText().contains("请选择单条"));
        eventLine("net-identify:canvas-key,no-source,seven-field-unknown,clear,readonly");
    }
    void padPair() const {
        QTemporaryDir temp;
        CHECK(temp.isValid());
        const auto pcb=temp.filePath("pair177.pcb"),net=temp.filePath("pair177.net");
        const auto bytes=pt::test::padPairBoard(),network=pt::test::padPairNet();
        const auto write=[](const QString& path,const QByteArray& data) {
            QFile f(path);CHECK(f.open(QIODevice::NewOnly|QIODevice::WriteOnly));CHECK(f.write(data)==data.size());
        };
        write(pcb,bytes);write(net,network);
        invoke("file.close");
        qInfo("两盘回放：打开隔离 PCB");
        dialog(nullptr,[&] { invoke("file.open"); },[&](QDialog* box) {
            auto* edit=child<QLineEdit>(box,"fileNameEdit");edit->setText(QDir::toNativeSeparators(pcb));QTest::keyClick(edit,Qt::Key_Return);
        });
        CHECK(QTest::qWaitFor([&] { return main->windowTitle().contains("pair177.pcb") && action("file.save_as")->isEnabled(); }));
        qInfo("两盘回放：载入外部 NET");
        dialog(nullptr,[&] { invoke("netlist.load"); },[&](QDialog* box) {
            auto* edit=child<QLineEdit>(box,"fileNameEdit");edit->setText(QDir::toNativeSeparators(net));QTest::keyClick(edit,Qt::Key_Return);
        });
        CHECK(QTest::qWaitFor([&] { return action("netlist.pair")->isEnabled(); }));
        focus();QTest::keyClick(canvas,Qt::Key_N);
        auto* menu=child<QMenu>(main,"menu.N");CHECK(QTest::qWaitFor([&] { return menu->isVisible(); }));
        qInfo("两盘回放：菜单进入");
        dialog("padPairEntry",[&] { QTest::keyClick(menu,Qt::Key_W); },[](QDialog* box) {
            child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
        });
        CHECK(QTest::qWaitFor([&] { return canvas->property("padPairActive").toBool() && canvas->property("padPairFirst").isValid(); },15000));
        const auto position=[&](QPointF p) {
            const auto scale=qMin((canvas->width()-80)/2008.,(canvas->height()-80)/1408.);
            return (QPointF(canvas->rect().center())+QPointF((p.x()-1000)*scale,(700-p.y())*scale)).toPoint();
        };
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({300,500}));
        CHECK(canvas->property("padPairFirst").toInt()==0 && canvas->property("padPairTargets").toInt()==2);
        QTest::mouseMove(canvas,position({1200,700}));
        CHECK(canvas->property("padPairSecond").toInt()==-1);
        CHECK(QLineF(canvas->property("padPairEnd").toPointF(),QPointF(1200,700)).length()<6);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,1000}));
        CHECK(canvas->property("padPairRejected").toBool() && canvas->property("padPairSecond").toInt()==-1);
        QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,500}));
        CHECK(canvas->property("padPairSecond").toInt()==1 && canvas->property("padPairRemaining").toInt()==2);
        CHECK(!action("edit.undo")->isEnabled() && !action("file.save")->isEnabled());
        if (QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0,178)) {
            focus();
            QTest::keyClick(canvas,Qt::Key_Space);
            CHECK(canvas->property("routePreviewActive").toBool() && canvas->property("routePreviewCount").toInt()==1);
            CHECK(!child<QPushButton>(main,"routePreviewStart")->isEnabled());
            QTest::mouseMove(canvas,position({600,800}));
            CHECK(canvas->property("routePreviewLength").toDouble()>424);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({600,800}));
            CHECK(canvas->property("routePreviewCount").toInt()==2);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({450,650}));
            CHECK(canvas->property("routePreviewRejected").toBool() && canvas->property("routePreviewCount").toInt()==2);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,800}));
            CHECK(canvas->property("routePreviewCount").toInt()==3);
            QTest::keyClick(canvas,Qt::Key_Backspace);CHECK(canvas->property("routePreviewCount").toInt()==2);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,500}));
            CHECK(canvas->property("routePreviewCompleted").toBool());
            CHECK(canvas->property("padPairRemaining").toInt()==2);
            CHECK(child<QPlainTextEdit>(main,"padPairText")->toPlainText().contains("未写入"));
            CHECK(!action("edit.undo")->isEnabled() && !action("file.save")->isEnabled());
            eventLine("route-preview:space,axis+45,grid,target,zero-write,reverse-reject,back,exact-complete");
            if (QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0,179)) {
                CHECK(canvas->property("routeRulesPassed").toBool());
                CHECK(canvas->property("routeCommitAllowed").toBool()==(QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0,180)));
                QTest::keyClick(canvas,Qt::Key_Backspace);
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({1500,800}));
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({1500,500}));
                CHECK(!canvas->property("routeRulesPassed").toBool() && canvas->property("routeRuleViolations").toInt()>0);
                CHECK(child<QPlainTextEdit>(main,"padPairText")->toPlainText().contains("第三铜组"));
                CHECK(!canvas->property("routeCommitAllowed").toBool() && !action("file.save")->isEnabled());
                QTest::keyClick(canvas,Qt::Key_Backspace);QTest::keyClick(canvas,Qt::Key_Backspace);
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,500}));
                CHECK(canvas->property("routePreviewCompleted").toBool() && canvas->property("routeRulesPassed").toBool());
                CHECK(canvas->property("routeRuleViolations").toInt()==0 && canvas->property("routeRuleUnknown").toInt()==0);
                CHECK(canvas->property("routeCommitAllowed").toBool()==(QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0,180)));
                CHECK(!action("edit.undo")->isEnabled());
                eventLine("route-rules:12mil,full-segment,legal,third-group-reject,back-corrected,readonly");
            }
        }
        QTest::keyClick(canvas,Qt::Key_Escape);CHECK(!canvas->property("padPairActive").toBool());
        focus();
        qInfo("两盘回放：画布快捷键重入");
        dialog("padPairEntry",[&] { QTest::keyClick(canvas,Qt::Key_W,Qt::ControlModifier|Qt::AltModifier); },[](QDialog* box) {
            child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
        });
        CHECK(QTest::qWaitFor([&] { return canvas->property("padPairActive").toBool() && canvas->property("padPairFirst").toInt()==-1; },15000));
        main->activateWindow();CHECK(QTest::qWaitFor([&] { return main->isActiveWindow(); }));
        child<QPlainTextEdit>(main,"padPairText")->setFocus();
        CHECK(QTest::qWaitFor([&] { return !canvas->property("padPairActive").toBool(); }));
        QFile p(pcb),n(net);CHECK(p.open(QIODevice::ReadOnly) && n.open(QIODevice::ReadOnly));
        CHECK(p.readAll()==bytes && n.readAll()==network);
        eventLine("pad-pair:menu,key,follow,same-net-targets,reject-other,readonly,escape,focus,bytes");
        if (QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0,180)) {
            const auto begin=[&] {
                focus();dialog("padPairEntry",[&] { invoke("netlist.pair"); },[](QDialog* box) {
                    child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
                });
                CHECK(QTest::qWaitFor([&] { return canvas->property("padPairActive").toBool(); },15000));
                // 异步铜归属完成后方可点击，起点目标数只在ready后发布。
                CHECK(QTest::qWaitFor([&] { return child<QPlainTextEdit>(main,"padPairText")->toPlainText().contains("起点："); },15000));
                focus();
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({300,500}));
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,500}));
                QTest::keyClick(canvas,Qt::Key_Space);
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({300,250}));
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,250}));
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,500}));
                CHECK(canvas->property("routeCommitAllowed").toBool());
            };
            begin();
            dialog("manualRouteConfirm",[&] { QTest::keyClick(canvas,Qt::Key_Return); },[](QDialog* box) {
                CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
                QTest::keyClick(box,Qt::Key_Return);
            });
            CHECK(!action("edit.undo")->isEnabled());save("manual-cancel");
            begin();focus();QTest::keyClick(canvas,Qt::Key_N);
            CHECK(QTest::qWaitFor([&] { return menu->isVisible(); }));
            dialog("manualRouteConfirm",[&] { QTest::keyClick(menu,Qt::Key_Q); },[](QDialog* box) {
                child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
            });
            CHECK(action("edit.undo")->isEnabled());save("manual-committed");
            invoke("edit.undo");CHECK(!action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled());save("manual-undo");
            invoke("edit.redo");save("manual-redo");
            invoke("file.close");file("manual-redo.pcb",false);
            dialog(nullptr,[&] { invoke("netlist.load"); },[&](QDialog* box) {
                auto* edit=child<QLineEdit>(box,"fileNameEdit");edit->setText(QDir::toNativeSeparators(net));QTest::keyClick(edit,Qt::Key_Return);
            });
            CHECK(QTest::qWaitFor([&] { return action("netlist.pair")->isEnabled(); }));
            focus();dialog("padPairEntry",[&] { invoke("netlist.pair"); },[](QDialog* box) { child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click(); });
            CHECK(QTest::qWaitFor([&] { return child<QPlainTextEdit>(main,"padPairText")->toPlainText().contains("起点："); },15000));
            focus();QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({300,500}));
            CHECK(canvas->property("padPairRemaining").toInt()==1);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,500}));
            CHECK(canvas->property("padPairRejected").toBool() && canvas->property("padPairSecond").toInt()==-1);
            QTest::keyClick(canvas,Qt::Key_Escape);save("manual-reopened");
            eventLine("manual-route:default-cancel,menu-confirm,12mil,atomic,undo,redo,save,reopen,NET-reload,remaining-2-to-1,bytes");
            invoke("file.close");file("manual-cancel.pcb",false);
            const auto reloadNet=[&] {
                dialog(nullptr,[&] { invoke("netlist.load"); },[&](QDialog* box) {
                    auto* edit=child<QLineEdit>(box,"fileNameEdit");edit->setText(QDir::toNativeSeparators(net));QTest::keyClick(edit,Qt::Key_Return);
                });
                CHECK(QTest::qWaitFor([&] { return action("netlist.pair")->isEnabled(); }));
            };
            const auto enterPair=[&] {
                focus();dialog("padPairEntry",[&] { invoke("netlist.pair"); },[](QDialog* box) {
                    child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
                });
                CHECK(QTest::qWaitFor([&] { return child<QPlainTextEdit>(main,"padPairText")->toPlainText().contains("起点："); },15000));
                focus();
            };
            const auto drawStraight=[&](QPointF a,QPointF b,bool useMenu) {
                enterPair();QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position(a));
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position(b));QTest::keyClick(canvas,Qt::Key_Space);
                QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position(b));CHECK(canvas->property("routeCommitAllowed").toBool());
                if (useMenu) { QTest::keyClick(canvas,Qt::Key_N);CHECK(QTest::qWaitFor([&] { return menu->isVisible(); })); }
                dialog("manualRouteConfirm",[&] { if (useMenu) QTest::keyClick(menu,Qt::Key_Q);else QTest::keyClick(canvas,Qt::Key_Return); },[](QDialog* box) {
                    CHECK(child<QDialogButtonBox>(box)->button(QDialogButtonBox::Cancel)->isDefault());
                    child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click();
                });
            };
            reloadNet();drawStraight({300,500},{900,500},false);
            // 两笔之间不另存、不重开，第二笔只能按当前布局及NET重新核对。
            CHECK(action("netlist.pair")->isEnabled());drawStraight({900,1000},{1500,1000},true);save("sequence-two");
            invoke("edit.undo");save("sequence-undo-one");invoke("edit.undo");save("sequence-undo-all");
            CHECK(!action("edit.undo")->isEnabled() && action("edit.redo")->isEnabled());
            invoke("edit.redo");save("sequence-redo-one");invoke("edit.redo");save("sequence-redo-two");
            CHECK(!action("edit.redo")->isEnabled());invoke("file.close");file("sequence-redo-two.pcb",false);reloadNet();
            enterPair();QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({300,500}));
            CHECK(canvas->property("padPairRemaining").toInt()==1);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,500}));CHECK(canvas->property("padPairRejected").toBool());QTest::keyClick(canvas,Qt::Key_Escape);
            enterPair();QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({900,1000}));
            CHECK(canvas->property("padPairRemaining").toInt()==0);
            QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position({1500,1000}));CHECK(canvas->property("padPairRejected").toBool());QTest::keyClick(canvas,Qt::Key_Escape);
            save("sequence-reopened");
            eventLine("manual-sequence:Enter,NQ,no-reopen-between,A+B,undo2,redo2,save,reopen,NET-reload,bytes");
            if (QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0,181)) {
                const auto input=temp.filePath("continue181.pcb");write(input,pt::test::trackContinueBoard());
                invoke("file.close");
                dialog(nullptr,[&] { invoke("file.open"); },[&](QDialog* box) {
                    auto* edit=child<QLineEdit>(box,"fileNameEdit");edit->setText(QDir::toNativeSeparators(input));QTest::keyClick(edit,Qt::Key_Return);
                });
                CHECK(QTest::qWaitFor([&] { return main->windowTitle().contains("continue181.pcb") && action("file.save_as")->isEnabled(); }));
                reloadNet();
                const auto click=[&](QPointF point) { QTest::mouseClick(canvas,Qt::LeftButton,Qt::NoModifier,position(point)); };
                const auto route=[&](bool reverse,bool reject) {
                    enterPair();click({450,500});CHECK(canvas->property("padPairRejected").toBool());
                    CHECK(canvas->property("padPairFirst").toInt()==-1);
                    if (reverse) click({900,500});click({600,500});if (!reverse) click({900,500});
                    CHECK(child<QPlainTextEdit>(main,"padPairText")->toPlainText().contains("自由线端"));
                    QTest::keyClick(canvas,Qt::Key_Space);
                    if (reverse) { click({900,250});click({600,250});QTest::keyClick(canvas,Qt::Key_Backspace);click({600,250}); }
                    if (reject) click({450,500});
                    click(reverse ? QPointF(601,501) : QPointF(901,501));
                    CHECK(canvas->property("routeCommitAllowed").toBool()!=reject);
                };
                route(false,true);QTest::keyClick(canvas,Qt::Key_Escape);save("continue-reject");
                route(false,false);
                dialog("manualRouteConfirm",[&] { QTest::keyClick(canvas,Qt::Key_Return); },[](QDialog* box) { QTest::keyClick(box,Qt::Key_Return); });
                CHECK(!action("edit.undo")->isEnabled());save("continue-cancel");
                route(false,false);
                dialog("manualRouteConfirm",[&] { QTest::keyClick(canvas,Qt::Key_Return); },[](QDialog* box) { child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click(); });
                // 不另存即继续第二笔，拒绝旧索引／旧快照；失败不截断重做历史。
                drawStraight({900,1000},{1500,1000},true);save("continue-two");
                invoke("edit.undo");save("continue-undo-one");invoke("edit.undo");save("continue-undo-all");
                route(false,true);QTest::keyClick(canvas,Qt::Key_Escape);CHECK(action("edit.redo")->isEnabled());
                invoke("edit.redo");save("continue-redo-one");invoke("edit.redo");save("continue-redo-two");
                invoke("file.close");file("continue-redo-two.pcb",false);reloadNet();
                enterPair();click({300,500});CHECK(canvas->property("padPairRemaining").toInt()==1);click({900,500});CHECK(canvas->property("padPairRejected").toBool());QTest::keyClick(canvas,Qt::Key_Escape);save("continue-reopened");
                invoke("file.close");file("continue-cancel.pcb",false);reloadNet();route(true,false);
                dialog("manualRouteConfirm",[&] { QTest::keyClick(canvas,Qt::Key_Return); },[](QDialog* box) { child<QDialogButtonBox>(box)->button(QDialogButtonBox::Ok)->click(); });
                save("continue-reverse-turn");
                eventLine("track-continue:unique-end,pad-reverse,NW,12mil,same-layer,joint-only,reject-middle+back,default-cancel,back,snap,history2,undo2,redo2,reopen,NET-reload,bytes");
            }
        }
    }
public:
    explicit Workflow(QMainWindow* window) : main(window), canvas(child<QWidget>(window, "boardCanvas")) {}
    void run(const QString& scenario) const {
        CHECK(qApp->applicationVersion() == QStringLiteral(PT_QA_VERSION));
        eventLine(qApp->applicationVersion());
        eventLine(scenario);
        CHECK(child<QListWidget>(main, "layerList")->count() == 13);
        file("silk.pcb", false);
        CHECK(!action("edit.repeat")->isEnabled());
        snap("input", main);
        if (scenario == "move") moves();
        else if (scenario == "keys") keys();
        else CHECK(false);
        save("project");
        invoke("file.close");
        file("project.pcb", false);
        CHECK(!action("edit.repeat")->isEnabled() && !action("edit.undo")->isEnabled());
        snap("reopened", main);
        if (scenario == "keys" && hasWidthKey()) widthKey();
        if (scenario == "keys" && hasCurrentLandKey()) currentLandKey();
        if (scenario == "keys" && hasSilkPlaceKey()) silkPlaceKey();
        if (scenario == "keys" && QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 170)) landPointer();
        if (scenario == "keys" && QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 171)) silkPointer();
        if (scenario == "keys" && QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 172)) pointerMove();
        if (scenario == "keys" && QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 173)) mixedRestore();
        if (scenario == "keys" && QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 174)) mixedBlock();
        if (scenario == "keys" && QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 175)) mixedCopy();
        if (scenario == "keys" && QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 176)) identifyNetwork();
        if (scenario == "keys" && QVersionNumber::fromString(QStringLiteral(PT_QA_VERSION)) >= QVersionNumber(0, 177)) padPair();
        CHECK(main->close());
        eventLine("PASS");
    }
};
}

class Driver final : public QGenericPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "keys.json")
public:
    QObject* create(const QString&, const QString&) override {
        const auto scenario = qEnvironmentVariable("PT_QA_SCENARIO");
        if (!qApp || qApp->platformName() != "offscreen" || (scenario != "move" && scenario != "keys")
            || QDir::currentPath() != qEnvironmentVariable("PT_QA_ROOT")) return nullptr;
        static pt::test::TestRegistry registry;
        CHECK(registry.initialize());
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        auto* owner = new QObject;
        QTimer::singleShot(45000, owner, [] { std::exit(82); });
        QTimer::singleShot(0, owner, [scenario] {
            const int font = QFontDatabase::addApplicationFont("C:/Windows/Fonts/msyh.ttc");
            CHECK(font >= 0);
            qApp->setFont(QFont(QFontDatabase::applicationFontFamilies(font).first(), 10));
            for (auto* widget : qApp->topLevelWidgets()) {
                if (widget->objectName() != "mainWindow") continue;
                auto* main = qobject_cast<QMainWindow*>(widget);
                CHECK(main && main->isVisible());
                Workflow(main).run(scenario);
                return;
            }
            CHECK(false);
        });
        return owner;
    }
};

#include "Driver.moc"
