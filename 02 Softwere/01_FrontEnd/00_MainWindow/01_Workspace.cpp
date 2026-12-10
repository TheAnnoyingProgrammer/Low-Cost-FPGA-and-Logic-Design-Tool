#include "01_Workspace.h"
#include <QStackedWidget>
#include "01_FrontEnd/02_Canvas/00_Canvas.h"
#include "02_BackEnd/00_ClassStructures/00_Project.h"

namespace
{
const std::string levelSeparator = " › ";
}

Workspace::Workspace(Project& mainProject, QWidget* parent)
    : stack(new QStackedWidget(parent))
{
    pushLevel(&mainProject, nullptr);
}

Workspace::~Workspace()
{
    canvasCreatedCallbacks.clear();
    canvasDestroyedCallbacks.clear();
    currentChangedCallbacks.clear();
}

QWidget* Workspace::widget() const
{
    return stack;
}

Project& Workspace::mainProject() const
{
    return *levels.front().project;
}

Canvas* Workspace::mainCanvas() const
{
    return levels.front().canvas;
}

Project& Workspace::currentProject() const
{
    return *levels.back().project;
}

Canvas* Workspace::currentCanvas() const
{
    return levels.back().canvas;
}

bool Workspace::isInsideModule() const
{
    return levels.size() > 1;
}

std::string Workspace::location() const
{
    std::string path;
    for (const DocumentLevel& level : levels)
        path += (path.empty() ? "" : levelSeparator) + level.project->name;
    return path;
}

void Workspace::enterModule(int instanceIndex)
{
    if (currentCanvas()->isSimulating()) return;
    const Definition* module = currentProject().instances[instanceIndex].definition;
    if (module && module->isModule()) enterDefinition(*module);
}

void Workspace::enterDefinition(const Definition& module)
{
    auto child = std::make_unique<Project>(Project::fromDefinition(module, currentProject()));
    Project* childProject = child.get();
    pushLevel(childProject, std::move(child));
    notifyCurrentChanged();
}

void Workspace::leaveModule()
{
    if (!isInsideModule()) return;
    commitLevel(levels.size() - 1);
    popLevel();
    currentCanvas()->rebuild();
    stack->setCurrentWidget(currentCanvas());
    notifyCurrentChanged();
}

void Workspace::commitLevels()
{
    for (size_t level = levels.size() - 1; level > 0; --level)
        commitLevel(level);
}

void Workspace::dropModuleLevels()
{
    while (isInsideModule()) popLevel();
    stack->setCurrentWidget(currentCanvas());
    notifyCurrentChanged();
}

void Workspace::notifyCurrentChanged()
{
    for (const ChangeCallback& callback : currentChangedCallbacks)
        callback();
    currentCanvas()->setFocus();
}

void Workspace::onCanvasCreated(CanvasCallback callback)
{
    for (const DocumentLevel& level : levels)
        callback(level.canvas);
    canvasCreatedCallbacks.push_back(std::move(callback));
}

void Workspace::onCanvasDestroyed(CanvasCallback callback)
{
    canvasDestroyedCallbacks.push_back(std::move(callback));
}

void Workspace::onCurrentChanged(ChangeCallback callback)
{
    currentChangedCallbacks.push_back(std::move(callback));
}

void Workspace::pushLevel(Project* project, std::unique_ptr<Project> ownedProject)
{
    Canvas* canvas = createCanvas(*project);
    levels.push_back({ project, std::move(ownedProject), canvas });
    stack->addWidget(canvas);
    stack->setCurrentWidget(canvas);
}

void Workspace::popLevel()
{
    destroyCanvas(levels.back().canvas);
    levels.pop_back();
}

void Workspace::commitLevel(size_t level)
{
    Project& child = *levels[level].project;
    Project& parent = *levels[level - 1].project;
    parent.mergeModulesFrom(child);
    parent.storeModule(child.toModuleDefinition());
}

Canvas* Workspace::createCanvas(Project& project)
{
    auto* canvas = new Canvas(project);
    canvas->onModuleOpenRequested([this](int instanceIndex) { enterModule(instanceIndex); });
    canvas->onLeaveRequested([this]() { leaveModule(); });
    canvas->onModulesChanged([this]() { notifyCurrentChanged(); });
    for (const CanvasCallback& callback : canvasCreatedCallbacks)
        callback(canvas);
    return canvas;
}

void Workspace::destroyCanvas(Canvas* canvas)
{
    for (const CanvasCallback& callback : canvasDestroyedCallbacks)
        callback(canvas);
    stack->removeWidget(canvas);
    canvas->hide();
    canvas->deleteLater();
}