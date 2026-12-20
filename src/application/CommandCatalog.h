#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace pt {

struct CommandSpec {
    QString id;
    QString text;
    QStringList shortcuts;
    bool implemented = false;
    bool checkable = false;
};

struct MenuSpec {
    QString key;
    QString title;
    QList<CommandSpec> commands;
};

// 规范简单板的新建、单段与折线放置、端点编辑、换层、分段与框选编辑共用构建开关；实际可用性另由当前板图决定。
bool trackPlacementUserEntryAvailable();
const QList<MenuSpec>& commandCatalog();

}
