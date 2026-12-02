#include "00_MenuBar.h"
#include <QAction>
#include <QCloseEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStandardPaths>
#include <functional>
#include <memory>
#include "01_FrontEnd/02_Canvas/00_Canvas.h"
#include "02_BackEnd/01_VerilogProcessing/00_Pipeline.h"
#include "02_BackEnd/04_JSONStructure/03_ProjectFile.h"

namespace
{
const QString applicationTitle = "BuddyBoard IDE";
const QString projectFileFilter = "BuddyBoard Project (*.bbproj)";
const QString projectExtension = ".bbproj";

struct FileState
{
    Project& project;
    Canvas* canvas;
    Pipeline& pipeline;
    QWidget* window;
    std::string savedSnapshot;
    QString lastDirectory;
};

std::string snapshotOf(const Project& project)
{
    return projectToJson(project).dump();
}

bool isModified(const FileState& state)
{
    return snapshotOf(state.project) != state.savedSnapshot;
}

void markSaved(FileState& state)
{
    state.savedSnapshot = snapshotOf(state.project);
}

void updateWindowTitle(FileState& state)
{
    state.window->setWindowTitle(QString::fromStdString(state.project.name) + " - " + applicationTitle);
}

QString startingDirectory(const FileState& state)
{
    if (!state.lastDirectory.isEmpty()) return state.lastDirectory;
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

QString withProjectExtension(const QString& path)
{
    return path.endsWith(projectExtension, Qt::CaseInsensitive) ? path : path + projectExtension;
}

void showProjectReplaced(FileState& state)
{
    state.pipeline.reset();
    state.canvas->projectReplaced();
    markSaved(state);
    updateWindowTitle(state);
}

bool writeProjectTo(FileState& state, const QString& path)
{
    const QFileInfo file(path);
    const std::string previousName = state.project.name;
    state.project.name = file.completeBaseName().toStdString();

    if (!saveProject(state.project, path.toStdString()))
    {
        state.project.name = previousName;
        QMessageBox::critical(state.window, "Save failed", "Could not write " + path);
        return false;
    }

    state.lastDirectory = file.absolutePath();
    markSaved(state);
    updateWindowTitle(state);
    return true;
}

bool saveProjectAs(FileState& state)
{
    const QString suggestedPath = startingDirectory(state) + "/" + QString::fromStdString(state.project.name) + projectExtension;
    const QString path = QFileDialog::getSaveFileName(state.window, "Save Project As", suggestedPath, projectFileFilter);
    if (path.isEmpty()) return false;
    return writeProjectTo(state, withProjectExtension(path));
}

bool saveCurrentProject(FileState& state)
{
    if (state.project.filePath.empty()) return saveProjectAs(state);
    return writeProjectTo(state, QString::fromStdString(state.project.filePath));
}

bool confirmDiscardChanges(FileState& state)
{
    if (!isModified(state)) return true;

    const QMessageBox::StandardButton choice = QMessageBox::warning(
        state.window, "Unsaved changes",
        "Save changes to " + QString::fromStdString(state.project.name) + "?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);

    if (choice == QMessageBox::Save) return saveCurrentProject(state);
    return choice == QMessageBox::Discard;
}

void newProject(FileState& state)
{
    if (!confirmDiscardChanges(state)) return;
    resetProject(state.project);
    showProjectReplaced(state);
}

void openProject(FileState& state)
{
    if (!confirmDiscardChanges(state)) return;

    const QString path = QFileDialog::getOpenFileName(state.window, "Open Project", startingDirectory(state), projectFileFilter);
    if (path.isEmpty()) return;

    if (!loadProject(state.project, path.toStdString()))
    {
        QMessageBox::critical(state.window, "Open failed", "Could not open " + path);
        return;
    }

    state.lastDirectory = QFileInfo(path).absolutePath();
    showProjectReplaced(state);
}

class CloseGuard : public QObject
{
public:
    explicit CloseGuard(std::shared_ptr<FileState> state)
        : QObject(state->window)
        , state(std::move(state))
    {
        this->state->window->installEventFilter(this);
    }

    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() != QEvent::Close || confirmDiscardChanges(*state)) return false;
        event->ignore();
        return true;
    }

private:
    std::shared_ptr<FileState> state;
};

QAction* addFileAction(QMenu* menu, const QString& text, const QKeySequence& shortcut, std::function<void()> handler)
{
    QAction* action = menu->addAction(text);
    action->setShortcut(shortcut);
    QObject::connect(action, &QAction::triggered, menu, std::move(handler));
    return action;
}
}

void buildFileMenu(QMenuBar* menuBar, Project& project, Canvas* canvas, Pipeline& pipeline)
{
    auto state = std::make_shared<FileState>(FileState{ project, canvas, pipeline, menuBar->window(), {}, {} });
    markSaved(*state);
    updateWindowTitle(*state);
    new CloseGuard(state);

    QMenu* menu = menuBar->addMenu("File");
    addFileAction(menu, "New", QKeySequence::New, [state]() { newProject(*state); });
    addFileAction(menu, "Open", QKeySequence::Open, [state]() { openProject(*state); });
    addFileAction(menu, "Save", QKeySequence::Save, [state]() { saveCurrentProject(*state); });
    addFileAction(menu, "Save As", QKeySequence::SaveAs, [state]() { saveProjectAs(*state); });
    menu->addSeparator();
    addFileAction(menu, "Exit", QKeySequence::Quit, [state]() { state->window->close(); });
}