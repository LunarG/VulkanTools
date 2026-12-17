/*
 * Copyright (c) 2026 Valve Corporation
 * Copyright (c) 2026 LunarG, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

// Test driver for vkconfig-gui on macOS and Linux, loaded into a locally built vkconfig-gui with DYLD_INSERT_LIBRARIES on
// macOS and LD_PRELOAD on Linux. On Linux, this file is compiled as C++ (build_driver_linux.sh).
//
// It answers one JSON request per line on the local socket named by VKC_DRIVER_SOCKET. Everything happens inside the
// vkconfig-gui process, on the GUI thread, so neither the Accessibility nor the Screen Recording permission is needed.
#include <QtCore>
#include <QtGui>
#include <QtNetwork>
#include <QtWidgets>

#include <cstdlib>

#ifdef __APPLE__
#import <AppKit/AppKit.h>
#endif

static QHash<int, QPointer<QWidget>> widgets_by_id;
static int next_id = 1;

static int WidgetId(QWidget* widget) {
    for (auto it = widgets_by_id.begin(); it != widgets_by_id.end(); ++it) {
        if (it.value() == widget) return it.key();
    }
    widgets_by_id.insert(next_id, widget);
    return next_id++;
}

static QJsonObject Describe(QWidget* widget) {
    QJsonObject result;
    result["id"] = WidgetId(widget);
    result["class"] = widget->metaObject()->className();
    result["name"] = widget->objectName();
    result["visible"] = widget->isVisible();
    result["enabled"] = widget->isEnabled();
    const QPoint origin = widget->mapTo(widget->window(), QPoint(0, 0));
    result["rect"] = QJsonArray{origin.x(), origin.y(), widget->width(), widget->height()};

    if (auto* button = qobject_cast<QAbstractButton*>(widget)) {
        result["text"] = button->text();
        if (button->isCheckable()) result["checked"] = button->isChecked();
    } else if (auto* group = qobject_cast<QGroupBox*>(widget)) {
        result["text"] = group->title();
        if (group->isCheckable()) result["checked"] = group->isChecked();
    } else if (auto* combo = qobject_cast<QComboBox*>(widget)) {
        result["text"] = combo->currentText();
        result["index"] = combo->currentIndex();
        QJsonArray items;
        for (int i = 0; i < combo->count(); ++i) items.append(combo->itemText(i));
        result["items"] = items;
    } else if (auto* edit = qobject_cast<QLineEdit*>(widget)) {
        result["text"] = edit->text();
    } else if (auto* plain = qobject_cast<QPlainTextEdit*>(widget)) {
        result["text"] = plain->toPlainText();
    } else if (auto* rich = qobject_cast<QTextEdit*>(widget)) {
        result["text"] = rich->toPlainText();
    } else if (auto* label = qobject_cast<QLabel*>(widget)) {
        result["text"] = label->text();
    } else if (auto* spin = qobject_cast<QSpinBox*>(widget)) {
        result["text"] = spin->text();
    } else if (auto* tabs = qobject_cast<QTabWidget*>(widget)) {
        result["index"] = tabs->currentIndex();
        QJsonArray items;
        for (int i = 0; i < tabs->count(); ++i) items.append(tabs->tabText(i));
        result["items"] = items;
    } else if (auto* list = qobject_cast<QListWidget*>(widget)) {
        result["index"] = list->currentRow();
        QJsonArray items;
        for (int i = 0; i < list->count(); ++i) {
            QWidget* cell = list->itemWidget(list->item(i));
            QString text = list->item(i)->text();
            if (cell != nullptr) {
                if (auto* cell_label = qobject_cast<QLabel*>(cell)) text += cell_label->text() + " ";
                for (QWidget* child : cell->findChildren<QWidget*>()) {
                    if (auto* child_label = qobject_cast<QLabel*>(child)) text += child_label->text() + " ";
                    if (auto* child_button = qobject_cast<QAbstractButton*>(child)) text += child_button->text() + " ";
                }
            }
            items.append(text.trimmed());
        }
        result["items"] = items;
    } else if (auto* box = qobject_cast<QMessageBox*>(widget)) {
        result["text"] = box->text();
        result["informative"] = box->informativeText();
        QJsonArray buttons;
        for (QAbstractButton* button : box->buttons()) buttons.append(button->text());
        result["buttons"] = buttons;
        if (box->checkBox() != nullptr) result["checkbox"] = box->checkBox()->text();
    } else if (auto* menu = qobject_cast<QMenu*>(widget)) {
        QJsonArray items;
        for (QAction* action : menu->actions()) items.append(action->text());
        result["items"] = items;
    }

    if (widget->isWindow()) result["title"] = widget->windowTitle();
    return result;
}

static QWidget* MainWindow() {
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (widget->inherits("QMainWindow")) return widget;
    }
    return nullptr;
}

static QWidget* Find(const QJsonObject& request) {
    if (request.contains("id")) return widgets_by_id.value(request["id"].toInt());
    const QString name = request["name"].toString();
    QWidget* main_window = MainWindow();
    if (main_window == nullptr || name.isEmpty()) return main_window;
    return main_window->findChild<QWidget*>(name);
}

static void Walk(QWidget* widget, int depth, QJsonArray& out) {
    for (QObject* child : widget->children()) {
        auto* child_widget = qobject_cast<QWidget*>(child);
        if (child_widget == nullptr || child_widget->isWindow()) continue;
        QJsonObject description = Describe(child_widget);
        description["depth"] = depth;
        out.append(description);
        Walk(child_widget, depth + 1, out);
    }
}

#ifdef __APPLE__
// Qt shows message boxes as native NSAlert on macOS: the alert has its own buttons, and it overwrites the state of the Qt
// check box when it closes. Click the native control when there is one.
static bool ClickNativeButton(NSView* view, NSString* title) {
    if ([view isKindOfClass:[NSButton class]] && [[(NSButton*)view title] isEqualToString:title]) {
        [(NSButton*)view performClick:nil];
        return true;
    }
    for (NSView* child in [view subviews]) {
        if (ClickNativeButton(child, title)) return true;
    }
    return false;
}

static bool ClickNativeButton(const QString& title) {
    for (NSWindow* window in [NSApp windows]) {
        if ([window isVisible] && ClickNativeButton([window contentView], title.toNSString())) return true;
    }
    return false;
}
#else
// Message boxes are Qt widgets on Linux
static bool ClickNativeButton(const QString&) { return false; }
#endif

// Rows of the layer settings tree, with the widgets that edit each setting
static void WalkTree(QTreeWidget* tree, QTreeWidgetItem* parent, const QString& path, QJsonArray& out) {
    for (int i = 0; i < parent->childCount(); ++i) {
        QTreeWidgetItem* item = parent->child(i);
        QWidget* cell = tree->itemWidget(item, 0);
        QString label = item->text(0);
        QJsonArray fields;
        if (cell != nullptr) {
            // A file path setting uses the line edit itself as the cell
            for (QWidget* child : QWidgetList{cell} + cell->findChildren<QWidget*>()) {
                const bool is_field = qobject_cast<QAbstractButton*>(child) || qobject_cast<QLineEdit*>(child) ||
                                      (qobject_cast<QComboBox*>(child));
                if (is_field && !qobject_cast<QAbstractItemView*>(child->parentWidget())) fields.append(Describe(child));
                if (label.isEmpty() && qobject_cast<QCheckBox*>(child)) label = qobject_cast<QCheckBox*>(child)->text();
            }
        }
        const QString item_path = path.isEmpty() ? label : path + " > " + label;
        out.append(QJsonObject{{"path", item_path},
                               {"hidden", item->isHidden()},
                               {"disabled", item->isDisabled()},
                               {"class", cell ? cell->metaObject()->className() : ""},
                               {"fields", fields}});
        WalkTree(tree, item, item_path, out);
    }
}

static void SendMouse(QWidget* widget, QPoint position, Qt::MouseButton button) {
    const QPointF global = widget->mapToGlobal(position);
    QPointer<QWidget> guard(widget);
    QMouseEvent press(QEvent::MouseButtonPress, position, global, button, button, Qt::NoModifier);
    QApplication::sendEvent(widget, &press);
    if (guard == nullptr) return;
    QMouseEvent release(QEvent::MouseButtonRelease, position, global, button, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &release);
}

static void SendText(QWidget* widget, const QString& text) {
    for (const QChar& character : text) {
        const int key = character == '\r' ? static_cast<int>(Qt::Key_Return) : 0;
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, QString(character));
        QApplication::sendEvent(widget, &press);
        QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, QString(character));
        QApplication::sendEvent(widget, &release);
    }
}

// Actions are posted to the event loop: an action that opens a modal dialog must not block the reply.
static void Later(std::function<void()> function) { QTimer::singleShot(0, qApp, function); }

// Chooses an item of the next menu shown, as a user would with the keyboard, then removes itself
class MenuPicker : public QObject {
   public:
    explicit MenuPicker(const QString& text) : text(text) {}
    static QString last_result;

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        auto* menu = qobject_cast<QMenu*>(watched);
        if (menu == nullptr || event->type() != QEvent::Show) return false;
        last_result = "menu item not found or disabled";
        for (QAction* action : menu->actions()) {
            if (action->isSeparator() || !action->text().contains(this->text)) continue;
            if (!action->isEnabled()) break;
            last_result = action->text();
            QTimer::singleShot(0, menu, [menu, action] {
                menu->setActiveAction(action);
                QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QApplication::sendEvent(menu, &press);
            });
            break;
        }
        if (!last_result.contains(this->text)) QTimer::singleShot(0, menu, &QMenu::close);
        qApp->removeEventFilter(this);
        deleteLater();
        return false;
    }

   private:
    QString text;
};
QString MenuPicker::last_result;

static QJsonObject HandleRequest(const QJsonObject& request) {
    const QString command = request["cmd"].toString();
    QJsonObject reply{{"ok", true}};

    if (command == "windows") {
        QJsonArray windows;
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            if (widget->isVisible()) windows.append(Describe(widget));
        }
        reply["windows"] = windows;
        return reply;
    }

    // Every QWindow, including those without a widget: Qt quits on the last window closed only when none of them is visible
    if (command == "qwindows") {
        QJsonArray windows;
        for (QWindow* window : QGuiApplication::topLevelWindows()) {
            windows.append(QJsonObject{{"class", window->metaObject()->className()},
                                       {"name", window->objectName()},
                                       {"title", window->title()},
                                       {"visible", window->isVisible()},
                                       {"type", static_cast<int>(window->type())}});
        }
        reply["windows"] = windows;
        reply["quit_on_last_window_closed"] = QGuiApplication::quitOnLastWindowClosed();
        reply["quit_lock_enabled"] = QCoreApplication::isQuitLockEnabled();
        return reply;
    }

    // Item chosen in the last menu by "context" with "action", or why none was
    if (command == "menu_result") {
        reply["result"] = MenuPicker::last_result;
        MenuPicker::last_result.clear();
        return reply;
    }

    if (command == "tray") {
        QSystemTrayIcon* tray = nullptr;
        if (QWidget* main_window = MainWindow()) tray = main_window->findChild<QSystemTrayIcon*>();
        if (tray == nullptr || tray->contextMenu() == nullptr) return {{"ok", false}, {"error", "no tray menu"}};
        QJsonArray items;
        const QString text = request["text"].toString();
        for (QAction* action : tray->contextMenu()->actions()) {
            if (action->isSeparator()) continue;
            items.append(QJsonObject{{"text", action->text()},
                                     {"enabled", action->isEnabled()},
                                     {"checkable", action->isCheckable()},
                                     {"checked", action->isChecked()}});
            if (!text.isEmpty() && action->text().contains(text)) {
                Later([action = QPointer<QAction>(action)] {
                    if (action) action->trigger();
                });
                reply["triggered"] = action->text();
                break;
            }
        }
        reply["visible"] = tray->isVisible();
        reply["items"] = items;
        return reply;
    }

    QPointer<QWidget> widget = Find(request);
    if (widget == nullptr) return {{"ok", false}, {"error", "widget not found"}};

    if (command == "get") {
        reply["widget"] = Describe(widget);
    } else if (command == "tree") {
        QJsonArray tree;
        Walk(widget, 0, tree);
        reply["tree"] = tree;
    } else if (command == "rows") {
        auto* tree = qobject_cast<QTreeWidget*>(widget);
        if (tree == nullptr) return {{"ok", false}, {"error", "not a tree"}};
        QJsonArray rows;
        WalkTree(tree, tree->invisibleRootItem(), "", rows);
        reply["rows"] = rows;
    } else if (command == "grab") {
        reply["ok"] = widget->grab().save(request["path"].toString());
    } else if (command == "close") {
        Later([widget] {
            if (widget) widget->close();
        });
    } else if (command == "tab") {
        auto* tabs = qobject_cast<QTabWidget*>(widget);
        for (int i = 0; tabs != nullptr && i < tabs->count(); ++i) {
            if (tabs->tabText(i) == request["text"].toString()) {
                Later([tabs, i] { tabs->setCurrentIndex(i); });
                return reply;
            }
        }
        return {{"ok", false}, {"error", "tab not found"}};
    } else if (command == "click") {
        QPoint position = widget->rect().center();
        if (auto* check = qobject_cast<QCheckBox*>(widget)) position = QPoint(8, check->height() / 2);
        QWidget* target = widget;
        if (request.contains("row")) {
            auto* list = qobject_cast<QListWidget*>(widget);
            if (list == nullptr || list->item(request["row"].toInt()) == nullptr) return {{"ok", false}, {"error", "row"}};
            QListWidgetItem* item = list->item(request["row"].toInt());
            list->scrollToItem(item);
            position = list->visualItemRect(item).center();
            target = list->viewport();
        }
        if (auto* menu = qobject_cast<QMenu*>(widget)) {
            bool found = false;
            for (QAction* action : menu->actions()) {
                if (action->text().contains(request["text"].toString())) {
                    position = menu->actionGeometry(action).center();
                    menu->setActiveAction(action);
                    found = action->isEnabled();
                    break;
                }
            }
            if (!found) return {{"ok", false}, {"error", "menu item not found or disabled"}};
        }
        if (!target->isEnabled()) return {{"ok", false}, {"error", "disabled"}};
        Later([target = QPointer<QWidget>(target), position] {
            if (target) SendMouse(target, position, Qt::LeftButton);
        });
    } else if (command == "context") {
        auto* list = qobject_cast<QListWidget*>(widget);
        QPoint position = widget->rect().center();
        if (list != nullptr) position = list->visualItemRect(list->item(request["row"].toInt())).center();
        // On Linux, the menu is closed right after it opens when no real input event opened it, so it can't be clicked
        // later: with "action", the first item containing that text is chosen as soon as the menu is shown.
        if (request.contains("action")) qApp->installEventFilter(new MenuPicker(request["action"].toString()));
        Later([widget, position] {
            if (!widget) return;
            QContextMenuEvent event(QContextMenuEvent::Mouse, position, widget->mapToGlobal(position));
            QApplication::sendEvent(widget, &event);
        });
    } else if (command == "button") {
        auto* box = qobject_cast<QMessageBox*>(widget);
        for (QAbstractButton* button : box == nullptr ? QList<QAbstractButton*>() : box->buttons()) {
            // The KDE platform theme names the buttons "&Ok" instead of "OK"
            if (button->text().remove('&').compare(request["text"].toString().remove('&'), Qt::CaseInsensitive) == 0) {
                if (request["check"].toBool() && box->checkBox() != nullptr && !ClickNativeButton(box->checkBox()->text())) {
                    box->checkBox()->setChecked(true);
                }
                Later([button = QPointer<QAbstractButton>(button), text = request["text"].toString()] {
                    if (button && !ClickNativeButton(text)) button->click();
                });
                return reply;
            }
        }
        return {{"ok", false}, {"error", "button not found"}};
    } else if (command == "set") {
        const QJsonValue value = request["value"];
        if (auto* combo = qobject_cast<QComboBox*>(widget)) {
            const int index = combo->findText(value.toString());
            if (index < 0) return {{"ok", false}, {"error", "combo item not found"}};
            Later([combo = QPointer<QComboBox>(combo), index] {
                if (combo) combo->setCurrentIndex(index);
            });
        } else if (auto* group = qobject_cast<QGroupBox*>(widget)) {
            Later([group = QPointer<QGroupBox>(group), checked = value.toBool()] {
                if (group) group->setChecked(checked);
            });
        } else if (auto* button = qobject_cast<QAbstractButton*>(widget)) {
            if (button->isChecked() != value.toBool()) {
                Later([button = QPointer<QAbstractButton>(button)] {
                    if (button) button->click();
                });
            }
        } else if (auto* edit = qobject_cast<QLineEdit*>(widget)) {
            // Typed as keys: vkconfig saves some fields on user edits only (textEdited)
            Later([edit = QPointer<QLineEdit>(edit), text = value.toString(), enter = request["enter"].toBool()] {
                if (!edit) return;
                edit->setFocus();
                edit->selectAll();
                if (text.isEmpty()) {
                    QKeyEvent press(QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier);
                    QApplication::sendEvent(edit, &press);
                }
                SendText(edit, text);
                if (edit && enter) SendText(edit, "\r");
            });
        } else if (auto* dialog = qobject_cast<QFileDialog*>(widget)) {
            Later([dialog = QPointer<QFileDialog>(dialog), path = value.toString()] {
                if (!dialog) return;
                // The folder loads asynchronously and clears the selection
                dialog->setDirectory(QFileInfo(path).path());
                QTimer::singleShot(1000, dialog, [dialog, path] {
                    dialog->findChild<QLineEdit*>("fileNameEdit")->setText(path);
                    QMetaObject::invokeMethod(dialog, "accept");
                });
            });
        } else {
            return {{"ok", false}, {"error", "unsupported widget"}};
        }
    } else if (command == "move_row") {
        // Qt runs a drag session (native on macOS, a nested event loop on Linux), which needs real mouse input. This moves the row in the model and sends
        // the event vkconfig reacts to at the end of a drag: it covers the reordering code, not the mouse drag itself.
        auto* list = qobject_cast<QListWidget*>(widget);
        const int from = request["from"].toInt();
        const int to = request["to"].toInt();
        Later([list, from, to] {
            list->setCurrentRow(from);
            list->model()->moveRow(QModelIndex(), from, QModelIndex(), to > from ? to + 1 : to);
            QObject child;
            QChildEvent event(QEvent::ChildRemoved, &child);
            QApplication::sendEvent(list, &event);
        });
    } else {
        return {{"ok", false}, {"error", "unknown command"}};
    }
    return reply;
}

static void StartServer() {
    auto* server = new QLocalServer(qApp);
    const QString name = qEnvironmentVariable("VKC_DRIVER_SOCKET");
    QLocalServer::removeServer(name);
    if (!server->listen(name)) {
        fprintf(stderr, "vkconfig_driver: cannot listen on %s\n", qPrintable(name));
        return;
    }
    QObject::connect(server, &QLocalServer::newConnection, server, [server] {
        while (QLocalSocket* socket = server->nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket] {
                while (socket->canReadLine()) {
                    const QJsonObject reply = HandleRequest(QJsonDocument::fromJson(socket->readLine()).object());
                    socket->write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + "\n");
                    socket->flush();
                }
            });
        }
    });
}

__attribute__((constructor)) static void Load() {
    // Do not load the driver in the processes vkconfig starts (vulkaninfo, vkcube...)
    unsetenv("DYLD_INSERT_LIBRARIES");
    unsetenv("LD_PRELOAD");
    // Qt file dialogs, unlike the native ones, can be filled by object name
    if (getenv("VKC_DRIVER_QT_DIALOGS") != nullptr) QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
}
// Runs once QCoreApplication exists, before main() shows any window
Q_COREAPP_STARTUP_FUNCTION(StartServer)
