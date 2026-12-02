#include "00_ComponentBar.h"
#include <QAction>
#include <QActionGroup>
#include <QIcon>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>
#include <algorithm>
#include <vector>
#include "01_FrontEnd/00_MainWindow/01_Workspace.h"
#include "01_FrontEnd/02_Canvas/00_Canvas.h"
#include "02_BackEnd/00_ClassStructures/00_Project.h"

namespace
{
const std::string primitiveLibraryName = "Primitive";
const std::vector<std::string> mainGateNames{ "NOT", "AND", "OR", "XOR" };

QString keyFor(Canvas::Tool tool, const std::string& definitionId)
{
    switch (tool)
    {
    case Canvas::Tool::Wire:   return "wire";
    case Canvas::Tool::Move:   return "move";
    case Canvas::Tool::Copy:   return "copy";
    case Canvas::Tool::Delete: return "delete";
    case Canvas::Tool::Place:  return "place:" + QString::fromStdString(definitionId);
    case Canvas::Tool::Select: break;
    }
    return {};
}

void activate(Canvas* canvas, const QString& key)
{
    if (key == "wire")        canvas->setTool(Canvas::Tool::Wire);
    else if (key == "move")   canvas->setTool(Canvas::Tool::Move);
    else if (key == "copy")   canvas->setTool(Canvas::Tool::Copy);
    else if (key == "delete") canvas->setTool(Canvas::Tool::Delete);
    else if (key.startsWith("place:"))
        canvas->setTool(Canvas::Tool::Place, key.mid(6).toStdString());
}

QString placeKey(const std::string& libraryName, const std::string& definitionName)
{
    return "place:" + QString::fromStdString(libraryName + ":" + definitionName);
}

bool isMainGate(const std::string& libraryName, const std::string& definitionName)
{
    return libraryName == primitiveLibraryName
           && std::find(mainGateNames.begin(), mainGateNames.end(), definitionName) != mainGateNames.end();
}

QAction* addTool(QWidget* container, QActionGroup* group, const QString& text, const QString& key)
{
    auto* action = new QAction(text, group);
    action->setCheckable(true);
    action->setData(key);
    container->addAction(action);
    return action;
}

void addIconTool(QToolBar* bar, QActionGroup* group, const QString& text, const QString& key)
{
    QAction* action = addTool(bar, group, text, key);
    action->setIcon(QIcon(":/icons/" + key + ".png"));
    action->setToolTip(text);
}

void addMainGates(QToolBar* bar, QActionGroup* group, const Project& project)
{
    auto primitive = project.libraries.find(primitiveLibraryName);
    if (primitive == project.libraries.end()) return;
    for (const std::string& gateName : mainGateNames)
        if (primitive->second.find(gateName))
            addTool(bar, group, QString::fromStdString(gateName), placeKey(primitiveLibraryName, gateName));
}

void fillOtherGatesMenu(QMenu* menu, QActionGroup* group, const Project& project)
{
    for (QAction* action : menu->actions())
    {
        group->removeAction(action);
        delete action;
    }
    for (const auto& [libraryName, library] : project.libraries)
        for (const auto& [definitionName, definition] : library.getDefinitions())
            if (!isMainGate(libraryName, definitionName))
                addTool(menu, group, QString::fromStdString(definitionName), placeKey(libraryName, definitionName));
}

QMenu* addOtherGatesButton(QToolBar* bar)
{
    auto* button = new QToolButton(bar);
    button->setText("Other Gates");
    button->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(button);
    button->setMenu(menu);
    bar->addWidget(button);
    return menu;
}

void syncCheckedTool(QActionGroup* group, Canvas::Tool tool, const std::string& definitionId)
{
    const QString key = keyFor(tool, definitionId);
    for (QAction* action : group->actions())
        if (action->data().toString() == key)
        {
            action->setChecked(true);
            return;
        }
    if (QAction* checked = group->checkedAction())
        checked->setChecked(false);
}
}

void buildComponentBar(QToolBar* bar, Workspace& workspace)
{
    auto* group = new QActionGroup(bar);
    group->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);

    addIconTool(bar, group, "Wire", "wire");
    addIconTool(bar, group, "Move", "move");
    addIconTool(bar, group, "Copy", "copy");
    addIconTool(bar, group, "Delete", "delete");
    bar->addSeparator();

    addMainGates(bar, group, workspace.mainProject());
    QMenu* otherGates = addOtherGatesButton(bar);

    QObject::connect(group, &QActionGroup::triggered, bar, [&workspace](QAction* action) {
        Canvas* canvas = workspace.currentCanvas();
        if (action->isChecked()) activate(canvas, action->data().toString());
        else canvas->setTool(Canvas::Tool::Select);
    });

    workspace.onCanvasCreated([&workspace, group](Canvas* canvas) {
        canvas->onToolChanged([&workspace, group, canvas](Canvas::Tool tool, const std::string& definitionId) {
            if (workspace.currentCanvas() == canvas) syncCheckedTool(group, tool, definitionId);
        });
    });

    workspace.onCurrentChanged([&workspace, group, otherGates]() {
        fillOtherGatesMenu(otherGates, group, workspace.currentProject());
        syncCheckedTool(group, workspace.currentCanvas()->currentTool(), {});
    });
    fillOtherGatesMenu(otherGates, group, workspace.currentProject());
}