#include "01_Workspace.h"
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include "01_FrontEnd/02_Canvas/00_Canvas.h"
#include "02_BackEnd/00_ClassStructures/00_Project.h"

namespace
{
const std::string levelSeparator = " › ";
const int mainTabIndex = 0;
}

Workspace::Workspace(QTabWidget* tabWidget, Project& mainProject)
    : tabWidget(tabWidget)
{
    tabWidget->setTabsClosable(true);
    tabWidget->setDocumentMode(true);
    addTab(&mainProject, nullptr);
    tabWidget->tabBar()->setTabButton(mainTabIndex, QTabBar::RightSide, nullptr);
    tabWidget->tabBar()->setTabButton(mainTabIndex, QTabBar::LeftSide, nullptr);

    QObject::connect(tabWidget, &QTabWidget::currentChanged, tabWidget, [this](int) { notifyCurrentChanged(); });
    QObject::connect(tabWidget, &QTabWidget::tabCloseRequested, tabWidget, [this](int index) {
        if (closeRequested) closeRequested(index);
    });
}

Workspace::~Workspace()
{
    canvasCreatedCallbacks.clear();
    canvasDestroyedCallbacks.clear();
    currentChangedCallbacks.clear();
}

Project& Workspace::mainProject() const
{
    return tabs.front()->rootProject();
}

DocumentTab& Workspace::mainTab()
{
    return *tabs.front();
}

DocumentTab& Workspace::currentTab()
{
    return *tabs[currentIndex()];
}

DocumentTab& Workspace::tabAt(int index)
{
    return *tabs[index];
}

int Workspace::tabCount() const
{
    return static_cast<int>(tabs.size());
}

int Workspace::currentIndex() const
{
    return std::max(tabWidget->currentIndex(), mainTabIndex);
}

Canvas* Workspace::currentCanvas() const
{
    return tabs[currentIndex()]->levels.back().canvas;
}

Project& Workspace::currentProject() const
{
    return *tabs[currentIndex()]->levels.back().project;
}

void Workspace::addModuleTab(std::unique_ptr<Project> module)
{
    Project* project = module.get();
    addTab(project, std::move(module));
    showTab(tabCount() - 1);
}

void Workspace::showTab(int index)
{
    tabWidget->setCurrentIndex(index);
    notifyCurrentChanged();
}

void Workspace::closeTab(int index)
{
    if (index == mainTabIndex || index >= tabCount()) return;
    DocumentTab& tab = *tabs[index];
    while (!tab.levels.empty()) popLevel(tab);
    tabWidget->removeTab(index);
    delete tab.stack;
    tabs.erase(tabs.begin() + index);
    notifyCurrentChanged();
}

void Workspace::enterModule(int instanceIndex)
{
    DocumentTab& tab = currentTab();
    Project& parent = currentProject();
    const Definition* module = parent.instances[instanceIndex].definition;
    if (!module || !module->isModule()) return;

    auto child = std::make_unique<Project>(Project::fromDefinition(*module, parent));
    Project* childProject = child.get();
    pushLevel(tab, childProject, std::move(child));
    notifyCurrentChanged();
}

void Workspace::leaveModule()
{
    DocumentTab& tab = currentTab();
    if (!tab.isInsideModule()) return;
    commitTopLevel(tab);
    popLevel(tab);
    tab.levels.back().canvas->rebuild();
    tab.stack->setCurrentWidget(tab.levels.back().canvas);
    notifyCurrentChanged();
}

void Workspace::commitLevels(DocumentTab& tab)
{
    for (size_t level = tab.levels.size() - 1; level > 0; --level)
    {
        Project& child = *tab.levels[level].project;
        Project& parent = *tab.levels[level - 1].project;
        parent.mergeModulesFrom(child);
        parent.storeModule(child.toModuleDefinition());
    }
}

void Workspace::dropModuleLevels(DocumentTab& tab)
{
    while (tab.isInsideModule()) popLevel(tab);
    tab.stack->setCurrentWidget(tab.levels.back().canvas);
}

void Workspace::refreshTitles()
{
    for (int i = 0; i < tabCount(); ++i)
        tabWidget->setTabText(i, QString::fromStdString(titleOf(*tabs[i])));
}

void Workspace::notifyCurrentChanged()
{
    refreshTitles();
    for (const ChangeCallback& callback : currentChangedCallbacks)
        callback();
    if (Canvas* canvas = currentCanvas()) canvas->setFocus();
}

void Workspace::onCanvasCreated(CanvasCallback callback)
{
    for (const std::unique_ptr<DocumentTab>& tab : tabs)
        for (const DocumentLevel& level : tab->levels)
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

void Workspace::onCloseRequested(TabCallback callback)
{
    closeRequested = std::move(callback);
}

void Workspace::addTab(Project* project, std::unique_ptr<Project> ownedProject)
{
    auto tab = std::make_unique<DocumentTab>();
    tab->stack = new QStackedWidget(tabWidget);
    DocumentTab& added = *tab;
    tabs.push_back(std::move(tab));
    pushLevel(added, project, std::move(ownedProject));
    tabWidget->addTab(added.stack, QString::fromStdString(titleOf(added)));
}

void Workspace::pushLevel(DocumentTab& tab, Project* project, std::unique_ptr<Project> ownedProject)
{
    Canvas* canvas = createCanvas(*project);
    tab.levels.push_back({ project, std::move(ownedProject), canvas });
    tab.stack->addWidget(canvas);
    tab.stack->setCurrentWidget(canvas);
}

void Workspace::popLevel(DocumentTab& tab)
{
    DocumentLevel& level = tab.levels.back();
    destroyCanvas(level.canvas);
    tab.levels.pop_back();
}

Canvas* Workspace::createCanvas(Project& project)
{
    auto* canvas = new Canvas(project);
    canvas->onModuleOpenRequested([this](int instanceIndex) { enterModule(instanceIndex); });
    canvas->onLeaveRequested([this]() { leaveModule(); });
    for (const CanvasCallback& callback : canvasCreatedCallbacks)
        callback(canvas);
    return canvas;
}

void Workspace::destroyCanvas(Canvas* canvas)
{
    for (const CanvasCallback& callback : canvasDestroyedCallbacks)
        callback(canvas);
    canvas->deleteLater();
    canvas->hide();
    canvas->setParent(nullptr);
}

void Workspace::commitTopLevel(DocumentTab& tab)
{
    const size_t top = tab.levels.size() - 1;
    Project& child = *tab.levels[top].project;
    Project& parent = *tab.levels[top - 1].project;
    parent.mergeModulesFrom(child);
    parent.storeModule(child.toModuleDefinition());
}

std::string Workspace::titleOf(const DocumentTab& tab) const
{
    std::string title;
    for (const DocumentLevel& level : tab.levels)
        title += (title.empty() ? "" : levelSeparator) + level.project->name;
    return title;
}
