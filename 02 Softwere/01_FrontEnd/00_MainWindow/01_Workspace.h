#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

class Canvas;
class Project;
class QStackedWidget;
class QTabWidget;

struct DocumentLevel
{
    Project* project;
    std::unique_ptr<Project> ownedProject;
    Canvas* canvas;
};

struct DocumentTab
{
    QStackedWidget* stack;
    std::vector<DocumentLevel> levels;
    std::string savedSnapshot;

    Project& rootProject() const { return *levels.front().project; }
    bool isInsideModule() const { return levels.size() > 1; }
};

class Workspace
{
public:
    using CanvasCallback = std::function<void(Canvas*)>;
    using ChangeCallback = std::function<void()>;
    using TabCallback = std::function<void(int)>;

    Workspace(QTabWidget* tabWidget, Project& mainProject);
    ~Workspace();

    Project& mainProject() const;
    DocumentTab& mainTab();
    DocumentTab& currentTab();
    DocumentTab& tabAt(int index);
    int tabCount() const;
    int currentIndex() const;
    Canvas* currentCanvas() const;
    Project& currentProject() const;

    void addModuleTab(std::unique_ptr<Project> module);
    void showTab(int index);
    void closeTab(int index);
    void enterModule(int instanceIndex);
    void leaveModule();
    void commitLevels(DocumentTab& tab);
    void dropModuleLevels(DocumentTab& tab);
    void refreshTitles();
    void notifyCurrentChanged();

    void onCanvasCreated(CanvasCallback callback);
    void onCanvasDestroyed(CanvasCallback callback);
    void onCurrentChanged(ChangeCallback callback);
    void onCloseRequested(TabCallback callback);

private:
    QTabWidget* tabWidget;
    std::vector<std::unique_ptr<DocumentTab>> tabs;
    std::vector<CanvasCallback> canvasCreatedCallbacks;
    std::vector<CanvasCallback> canvasDestroyedCallbacks;
    std::vector<ChangeCallback> currentChangedCallbacks;
    TabCallback closeRequested;

    void addTab(Project* project, std::unique_ptr<Project> ownedProject);
    void pushLevel(DocumentTab& tab, Project* project, std::unique_ptr<Project> ownedProject);
    void popLevel(DocumentTab& tab);
    Canvas* createCanvas(Project& project);
    void destroyCanvas(Canvas* canvas);
    void commitTopLevel(DocumentTab& tab);
    std::string titleOf(const DocumentTab& tab) const;
};
