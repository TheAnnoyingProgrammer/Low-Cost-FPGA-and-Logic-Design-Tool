#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

class Canvas;
class Definition;
class Project;
class QStackedWidget;
class QWidget;

struct DocumentLevel
{
    Project* project;
    std::unique_ptr<Project> ownedProject;
    Canvas* canvas;
};

class Workspace
{
public:
    using CanvasCallback = std::function<void(Canvas*)>;
    using ChangeCallback = std::function<void()>;

    Workspace(Project& mainProject, QWidget* parent);
    ~Workspace();

    QWidget* widget() const;
    Project& mainProject() const;
    Canvas* mainCanvas() const;
    Project& currentProject() const;
    Canvas* currentCanvas() const;
    bool isInsideModule() const;
    std::string location() const;

    void enterModule(int instanceIndex);
    void enterDefinition(const Definition& module);
    void leaveModule();
    void commitLevels();
    void dropModuleLevels();
    void notifyCurrentChanged();

    void onCanvasCreated(CanvasCallback callback);
    void onCanvasDestroyed(CanvasCallback callback);
    void onCurrentChanged(ChangeCallback callback);

private:
    QStackedWidget* stack;
    std::vector<DocumentLevel> levels;
    std::vector<CanvasCallback> canvasCreatedCallbacks;
    std::vector<CanvasCallback> canvasDestroyedCallbacks;
    std::vector<ChangeCallback> currentChangedCallbacks;

    void pushLevel(Project* project, std::unique_ptr<Project> ownedProject);
    void popLevel();
    void commitLevel(size_t level);
    Canvas* createCanvas(Project& project);
    void destroyCanvas(Canvas* canvas);
};