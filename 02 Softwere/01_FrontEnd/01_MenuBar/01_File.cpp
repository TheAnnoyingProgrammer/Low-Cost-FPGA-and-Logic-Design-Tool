#include "00_MenuBar.h"
#include <QAction>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <functional>
#include <memory>
#include <optional>
#include "01_FrontEnd/00_MainWindow/01_Workspace.h"
#include "01_FrontEnd/02_Canvas/00_Canvas.h"
#include "02_BackEnd/01_VerilogProcessing/00_Pipeline.h"
#include "02_BackEnd/04_JSONStructure/03_ProjectFile.h"

namespace
{
const QString applicationTitle = "BuddyBoard IDE";
const QString projectExtension = ".bbproj";
const QString moduleExtension = ".bbmod";
const QString simulationExtension = ".bbsim";
const QString projectFileFilter = "BuddyBoard Project (*.bbproj)";
const QString moduleFileFilter = "BuddyBoard Module (*.bbmod)";
const QString simulationFileFilter = "BuddyBoard Simulation (*.bbsim)";
const QString anyFileFilter = "BuddyBoard Files (*.bbproj *.bbmod *.bbsim)";
const QString defaultModuleName = "Module";
const QString defaultStateMachineName = "StateMachine";
const int defaultModuleInputs = 2;
const int defaultModuleOutputs = 1;
const int maximumModulePins = 64;

struct ModuleSpec
{
    QString name;
    int inputCount;
    int outputCount;
};

struct FileState
{
    Workspace& workspace;
    Pipeline& pipeline;
    QWidget* window;
    QString lastDirectory;
    std::string savedSnapshot;
    QAction* saveModuleAction = nullptr;
};

std::string snapshotOf(const Project& project)
{
    return projectToJson(project).dump();
}

bool isModified(FileState& state)
{
    state.workspace.commitLevels();
    return snapshotOf(state.workspace.mainProject()) != state.savedSnapshot;
}

void markSaved(FileState& state)
{
    state.savedSnapshot = snapshotOf(state.workspace.mainProject());
}

bool isModule(const Project& project)
{
    return project.isModuleLike();
}

void updateWindowState(FileState& state)
{
    state.window->setWindowTitle(QString::fromStdString(state.workspace.location()) + " - " + applicationTitle);
    if (state.saveModuleAction) state.saveModuleAction->setEnabled(state.workspace.isInsideModule());
}

QString startingDirectory(const FileState& state)
{
    if (!state.lastDirectory.isEmpty()) return state.lastDirectory;
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

QString withExtension(const QString& path, const QString& extension)
{
    return path.endsWith(extension, Qt::CaseInsensitive) ? path : path + extension;
}

void rememberDirectory(FileState& state, const QString& path)
{
    state.lastDirectory = QFileInfo(path).absolutePath();
}

bool writeProjectTo(FileState& state, const QString& path)
{
    state.workspace.commitLevels();
    Project& project = state.workspace.mainProject();
    const std::string previousName = project.name;
    project.name = QFileInfo(path).completeBaseName().toStdString();

    if (!saveProject(project, path.toStdString()))
    {
        project.name = previousName;
        QMessageBox::critical(state.window, "Save failed", "Could not write " + path);
        return false;
    }

    rememberDirectory(state, path);
    markSaved(state);
    updateWindowState(state);
    return true;
}

bool saveProjectAs(FileState& state)
{
    const bool isSimulation = state.workspace.mainProject().isSimulation();
    const QString extension = isSimulation ? simulationExtension : projectExtension;
    const QString suggestedPath = startingDirectory(state) + "/"
                                  + QString::fromStdString(state.workspace.mainProject().name) + extension;
    const QString path = QFileDialog::getSaveFileName(state.window, isSimulation ? "Save Simulation As" : "Save Project As",
                                                      suggestedPath, isSimulation ? simulationFileFilter : projectFileFilter);
    if (path.isEmpty()) return false;
    return writeProjectTo(state, withExtension(path, extension));
}

bool saveCurrentProject(FileState& state)
{
    const std::string& path = state.workspace.mainProject().filePath;
    if (path.empty()) return saveProjectAs(state);
    return writeProjectTo(state, QString::fromStdString(path));
}

void saveModuleAs(FileState& state)
{
    if (!state.workspace.isInsideModule()) return;
    state.workspace.commitLevels();
    Project& module = state.workspace.currentProject();
    const QString suggestedPath = startingDirectory(state) + "/" + QString::fromStdString(module.name) + moduleExtension;
    const QString path = QFileDialog::getSaveFileName(state.window, "Save Module As", suggestedPath, moduleFileFilter);
    if (path.isEmpty()) return;

    const QString target = withExtension(path, moduleExtension);
    if (!saveProject(module, target.toStdString()))
    {
        QMessageBox::critical(state.window, "Save failed", "Could not write " + target);
        return;
    }
    rememberDirectory(state, target);
}

bool confirmDiscardChanges(FileState& state)
{
    if (!isModified(state)) return true;

    const QMessageBox::StandardButton choice = QMessageBox::warning(
        state.window, "Unsaved changes",
        "Save changes to " + QString::fromStdString(state.workspace.mainProject().name) + "?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);

    if (choice == QMessageBox::Save) return saveCurrentProject(state);
    return choice == QMessageBox::Discard;
}

void showReplacedProject(FileState& state)
{
    state.pipeline.reset();
    state.workspace.mainCanvas()->projectReplaced();
    markSaved(state);
    state.workspace.notifyCurrentChanged();
}

void newProject(FileState& state)
{
    if (!confirmDiscardChanges(state)) return;
    state.workspace.dropModuleLevels();
    resetProject(state.workspace.mainProject());
    showReplacedProject(state);
}

void newSimulation(FileState& state)
{
    if (!confirmDiscardChanges(state)) return;
    state.workspace.dropModuleLevels();
    state.workspace.mainProject() = Project::makeSimulation();
    showReplacedProject(state);
}

std::optional<ModuleSpec> askForModuleSpec(QWidget* parent, const QString& title, const QString& defaultName)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    auto* form = new QFormLayout(&dialog);

    auto* name = new QLineEdit(defaultName, &dialog);
    auto* inputs = new QSpinBox(&dialog);
    inputs->setRange(BoardLayout::MinimumPortCount, maximumModulePins);
    inputs->setValue(defaultModuleInputs);
    auto* outputs = new QSpinBox(&dialog);
    outputs->setRange(BoardLayout::MinimumPortCount, maximumModulePins);
    outputs->setValue(defaultModuleOutputs);

    form->addRow("Module name", name);
    form->addRow("Inputs", inputs);
    form->addRow("Outputs", outputs);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(name, &QLineEdit::textChanged, &dialog, [buttons](const QString& text) {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!text.trimmed().isEmpty());
    });

    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return ModuleSpec{ name->text().trimmed(), inputs->value(), outputs->value() };
}

void placeAndEnterModule(FileState& state, const std::string& moduleName)
{
    const int instanceIndex = state.workspace.currentCanvas()->placeGateNearCursor(modulesLibraryName + ":" + moduleName);
    if (instanceIndex >= 0) state.workspace.enterModule(instanceIndex);
}

using ModuleMaker = Project (*)(const std::string&, int, int);

void createModule(FileState& state, const QString& title, const QString& defaultName, ModuleMaker make)
{
    const std::optional<ModuleSpec> spec = askForModuleSpec(state.window, title, defaultName);
    if (!spec) return;

    Project& current = state.workspace.currentProject();
    const std::string name = spec->name.toStdString();
    if (current.findDefinition(modulesLibraryName + ":" + name) || name == current.name)
    {
        QMessageBox::warning(state.window, "Name taken", "A module named " + spec->name + " already exists.");
        return;
    }

    current.storeModule(make(name, spec->inputCount, spec->outputCount).toModuleDefinition());
    placeAndEnterModule(state, name);
}

void newModule(FileState& state)
{
    createModule(state, "New Module", defaultModuleName, &Project::makeModule);
}

void newStateMachine(FileState& state)
{
    createModule(state, "New State Machine", defaultStateMachineName, &Project::makeStateMachine);
}

void openModuleFile(FileState& state, const QString& path, const std::string& moduleName)
{
    if (!importModule(state.workspace.currentProject(), path.toStdString()))
    {
        QMessageBox::critical(state.window, "Open failed", "Could not open " + path);
        return;
    }
    placeAndEnterModule(state, moduleName);
}

void openProjectFile(FileState& state, const QString& path)
{
    if (!confirmDiscardChanges(state)) return;
    state.workspace.dropModuleLevels();

    if (!loadProject(state.workspace.mainProject(), path.toStdString()))
    {
        QMessageBox::critical(state.window, "Open failed", "Could not open " + path);
        return;
    }
    showReplacedProject(state);
}

void openFile(FileState& state)
{
    const QString path = QFileDialog::getOpenFileName(state.window, "Open", startingDirectory(state),
                                                      anyFileFilter + ";;" + projectFileFilter + ";;" + moduleFileFilter
                                                          + ";;" + simulationFileFilter);
    if (path.isEmpty()) return;
    rememberDirectory(state, path);

    Project peek;
    if (loadProject(peek, path.toStdString()) && isModule(peek)) openModuleFile(state, path, peek.name);
    else openProjectFile(state, path);
}

void importModuleFile(FileState& state)
{
    const QString path = QFileDialog::getOpenFileName(state.window, "Import Module", startingDirectory(state), moduleFileFilter);
    if (path.isEmpty()) return;
    rememberDirectory(state, path);

    if (!importModule(state.workspace.currentProject(), path.toStdString()))
    {
        QMessageBox::critical(state.window, "Import failed", "Could not import " + path);
        return;
    }
    state.workspace.currentCanvas()->rebuild();
    state.workspace.notifyCurrentChanged();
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

void buildFileMenu(QMenuBar* menuBar, Workspace& workspace, Pipeline& pipeline)
{
    auto state = std::make_shared<FileState>(FileState{ workspace, pipeline, menuBar->window(), {}, {} });
    markSaved(*state);
    new CloseGuard(state);

    QMenu* menu = menuBar->addMenu("File");
    addFileAction(menu, "New Project", QKeySequence::New, [state]() { newProject(*state); });
    addFileAction(menu, "New Module...", QKeySequence("Ctrl+Shift+N"), [state]() { newModule(*state); });
    addFileAction(menu, "New State Machine...", QKeySequence("Ctrl+Shift+M"), [state]() { newStateMachine(*state); });
    addFileAction(menu, "New Simulation", QKeySequence("Ctrl+Alt+N"), [state]() { newSimulation(*state); });
    addFileAction(menu, "Open...", QKeySequence::Open, [state]() { openFile(*state); });
    addFileAction(menu, "Import Module...", QKeySequence("Ctrl+I"), [state]() { importModuleFile(*state); });
    menu->addSeparator();
    addFileAction(menu, "Save Project", QKeySequence::Save, [state]() { saveCurrentProject(*state); });
    addFileAction(menu, "Save Project As...", QKeySequence::SaveAs, [state]() { saveProjectAs(*state); });
    state->saveModuleAction = addFileAction(menu, "Save Module As...", QKeySequence("Ctrl+Alt+S"),
                                            [state]() { saveModuleAs(*state); });
    menu->addSeparator();
    addFileAction(menu, "Exit", QKeySequence::Quit, [state]() { state->window->close(); });

    workspace.onCurrentChanged([state]() { updateWindowState(*state); });
    updateWindowState(*state);
}