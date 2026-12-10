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
#include "02_BackEnd/00_ClassStructures/08_Peripheral.h"

namespace
{
const std::string primitiveLibraryName = "Primitive";
const std::vector<std::string> mainGateNames{ "NOT", "AND", "OR", "XOR" };
const QString stateKey = "state";
const QString placePrefix = "place:";

struct ModeItems
{
    std::vector<QAction*> gateOnly;
    std::vector<QAction*> circuitOnly;
    std::vector<QAction*> machineOnly;
    std::vector<QAction*> simulationOnly;
};

QString keyFor(Canvas::Tool tool, const std::string& definitionId)
{
    switch (tool)
    {
    case Canvas::Tool::Wire:   return "wire";
    case Canvas::Tool::Move:   return "move";
    case Canvas::Tool::Copy:   return "copy";
    case Canvas::Tool::Delete: return "delete";
    case Canvas::Tool::Place:  return "place:" + QString::fromStdString(definitionId);
    case Canvas::Tool::State:  return stateKey;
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
    else if (key == stateKey) canvas->setTool(Canvas::Tool::State);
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

void clearMenu(QMenu* menu, QActionGroup* group)
{
    for (QAction* action : menu->actions())
    {
        group->removeAction(action);
        delete action;
    }
}

std::vector<QAction*> addPeripheralTools(QToolBar* bar, QActionGroup* group)
{
    std::vector<QAction*> tools;
    for (PeripheralType type : allPeripheralTypes())
    {
        const std::string name = peripheralName(type);
        tools.push_back(addTool(bar, group, QString::fromStdString(name), placeKey(simulationLibraryName, name)));
    }
    return tools;
}

void fillOtherGatesMenu(QMenu* menu, QActionGroup* group, const Project& project)
{
    clearMenu(menu, group);
    for (const auto& [libraryName, library] : project.libraries)
        if (libraryName != modulesLibraryName && libraryName != simulationLibraryName)
            for (const auto& [definitionName, definition] : library.getDefinitions())
                if (!isMainGate(libraryName, definitionName))
                    addTool(menu, group, QString::fromStdString(definitionName), placeKey(libraryName, definitionName));
}

void fillModulesMenu(QMenu* menu, QActionGroup* group, const Project& project)
{
    clearMenu(menu, group);
    for (const Definition* module : project.modules())
        addTool(menu, group, QString::fromStdString(module->name), placeKey(modulesLibraryName, module->name));
    if (menu->isEmpty()) menu->addAction("No modules yet")->setEnabled(false);
}

QMenu* addDropdownButton(QToolBar* bar, const QString& text, std::vector<QAction*>& gateOnlyItems)
{
    auto* button = new QToolButton(bar);
    button->setText(text);
    button->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(button);
    button->setMenu(menu);
    gateOnlyItems.push_back(bar->addWidget(button));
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

void showConnectToolAs(QAction* connectTool, bool isMachine)
{
    const QString name = isMachine ? "Arrow" : "Wire";
    connectTool->setIcon(QIcon(":/icons/" + QString(isMachine ? "arrow" : "wire") + ".png"));
    connectTool->setText(name);
    connectTool->setToolTip(name);
}

void updateToolAvailability(QActionGroup* group, const ModeItems& items, const Project& project)
{
    const bool isMachine = project.isStateMachine();
    const bool isSimulation = project.isSimulation();
    for (QAction* item : items.gateOnly) item->setVisible(!isMachine && !isSimulation);
    for (QAction* item : items.circuitOnly) item->setVisible(!isMachine);
    for (QAction* item : items.machineOnly) item->setVisible(isMachine);
    for (QAction* item : items.simulationOnly) item->setVisible(isSimulation);
    for (QAction* action : group->actions())
        if (action->data().toString() == "wire") showConnectToolAs(action, isMachine);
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

    ModeItems items;
    const int actionsBeforeGates = static_cast<int>(group->actions().size());
    addMainGates(bar, group, workspace.mainProject());
    for (int i = actionsBeforeGates; i < static_cast<int>(group->actions().size()); ++i) items.gateOnly.push_back(group->actions()[i]);
    QMenu* otherGates = addDropdownButton(bar, "Other Gates", items.gateOnly);
    QMenu* myModules = addDropdownButton(bar, "My Modules", items.circuitOnly);
    items.machineOnly.push_back(addTool(bar, group, "New State", stateKey));
    items.simulationOnly = addPeripheralTools(bar, group);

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

    workspace.onCurrentChanged([&workspace, group, otherGates, myModules, items]() {
        fillOtherGatesMenu(otherGates, group, workspace.currentProject());
        fillModulesMenu(myModules, group, workspace.currentProject());
        updateToolAvailability(group, items, workspace.currentProject());
        syncCheckedTool(group, workspace.currentCanvas()->currentTool(), {});
    });
    fillOtherGatesMenu(otherGates, group, workspace.currentProject());
    fillModulesMenu(myModules, group, workspace.currentProject());
    updateToolAvailability(group, items, workspace.currentProject());
}