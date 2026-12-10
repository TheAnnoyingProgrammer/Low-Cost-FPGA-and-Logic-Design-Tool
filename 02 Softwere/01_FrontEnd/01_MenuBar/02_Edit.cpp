#include "00_MenuBar.h"
#include <QAction>
#include <QGraphicsScene>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include "01_FrontEnd/00_MainWindow/01_Workspace.h"
#include "01_FrontEnd/02_Canvas/00_Canvas.h"
#include "02_BackEnd/00_ClassStructures/00_Project.h"

namespace
{
const size_t maxHistory = 100;

struct Snapshot
{
    std::vector<Instance> instances;
    std::vector<Wire> wires;
    std::vector<Port> ports;
    double boardWidth;
    double storedHeight;
    std::map<std::string, Library> libraries;
    StateMachine machine;
};

struct ClipboardGate
{
    std::string definitionId;
    Point position;
    std::optional<SignalSettings> signal;
};

struct Clipboard
{
    std::vector<ClipboardGate> gates;
    std::vector<Wire> wires;

    bool empty() const { return gates.empty() && wires.empty(); }
};

struct PastedItems
{
    std::vector<int> gateIndices;
    std::vector<int> wireIndices;
};

struct EditActions
{
    QAction* undo = nullptr;
    QAction* redo = nullptr;
    QAction* cut = nullptr;
    QAction* copy = nullptr;
    QAction* paste = nullptr;
    QAction* remove = nullptr;
};

struct SharedEditState
{
    Clipboard clipboard;
    StateMachine machineClipboard;
    EditActions actions;
};

struct EditState
{
    Project& project;
    Canvas* canvas;
    SharedEditState& shared;
    std::vector<Snapshot> undoStack;
    std::vector<Snapshot> redoStack;
};

struct EditorStates
{
    Workspace& workspace;
    SharedEditState shared;
    std::map<Canvas*, std::shared_ptr<EditState>> states;

    EditState& current() { return *states.at(workspace.currentCanvas()); }
};

bool hasSelection(const EditState& state)
{
    return !state.canvas->selectedGateIndices().empty() || !state.canvas->selectedWireIndices().empty();
}

void updateActionStates(EditState& state)
{
    const bool isMachine = state.project.isStateMachine();
    const bool selected = isMachine ? state.canvas->hasMachineSelection() : hasSelection(state);
    const bool canPaste = isMachine ? !state.shared.machineClipboard.states.empty() : !state.shared.clipboard.empty();
    state.shared.actions.undo->setEnabled(!state.undoStack.empty());
    state.shared.actions.redo->setEnabled(!state.redoStack.empty());
    state.shared.actions.cut->setEnabled(selected);
    state.shared.actions.copy->setEnabled(selected);
    state.shared.actions.remove->setEnabled(selected);
    state.shared.actions.paste->setEnabled(canPaste);
}

Snapshot takeSnapshot(const Project& project)
{
    return { project.instances, project.wires, project.ports, project.boardWidth, project.storedHeight, project.libraries, project.machine };
}

void restoreSnapshot(EditState& state, const Snapshot& snapshot)
{
    state.project.instances = snapshot.instances;
    state.project.wires = snapshot.wires;
    state.project.ports = snapshot.ports;
    state.project.boardWidth = snapshot.boardWidth;
    state.project.storedHeight = snapshot.storedHeight;
    state.project.libraries = snapshot.libraries;
    state.project.machine = snapshot.machine;
    state.project.resolveDefinitions();
    state.canvas->rebuild();
    state.canvas->notifyModulesChanged();
}

void recordChange(EditState& state)
{
    state.undoStack.push_back(takeSnapshot(state.project));
    if (state.undoStack.size() > maxHistory) state.undoStack.erase(state.undoStack.begin());
    state.redoStack.clear();
    updateActionStates(state);
}

void discardChange(EditState& state)
{
    if (!state.undoStack.empty()) state.undoStack.pop_back();
    updateActionStates(state);
}

void undo(EditState& state)
{
    state.canvas->cancelCurrentAction();
    if (state.undoStack.empty()) return;
    state.redoStack.push_back(takeSnapshot(state.project));
    restoreSnapshot(state, state.undoStack.back());
    state.undoStack.pop_back();
    updateActionStates(state);
}

void redo(EditState& state)
{
    state.canvas->cancelCurrentAction();
    if (state.redoStack.empty()) return;
    state.undoStack.push_back(takeSnapshot(state.project));
    restoreSnapshot(state, state.redoStack.back());
    state.redoStack.pop_back();
    updateActionStates(state);
}

Clipboard copyItems(const Project& project, const std::vector<int>& gateIndices, const std::vector<int>& wireIndices)
{
    Clipboard copied;
    for (int index : gateIndices)
        copied.gates.push_back({ project.instances[index].definitionId, project.instances[index].position, project.instances[index].signal });
    for (int index : wireIndices)
        copied.wires.push_back(project.wires[index]);
    return copied;
}

QPointF clipboardCenter(const Clipboard& clipboard)
{
    std::vector<Point> points;
    for (const ClipboardGate& gate : clipboard.gates) points.push_back(gate.position);
    for (const Wire& wire : clipboard.wires)
    {
        points.push_back(wire.start);
        points.push_back(wire.end);
    }

    auto [minX, maxX] = std::minmax_element(points.begin(), points.end(), [](Point a, Point b) { return a.x < b.x; });
    auto [minY, maxY] = std::minmax_element(points.begin(), points.end(), [](Point a, Point b) { return a.y < b.y; });
    return QPointF((minX->x + maxX->x) / 2, (minY->y + maxY->y) / 2);
}

PastedItems addClipboardItems(EditState& state, const Clipboard& clipboard, const QPointF& offset)
{
    PastedItems pasted;
    const Point shift{ offset.x(), offset.y() };
    for (const ClipboardGate& gate : clipboard.gates)
        if (Instance* placed = state.project.place(gate.definitionId, gate.position + shift))
        {
            placed->signal = gate.signal;
            pasted.gateIndices.push_back(static_cast<int>(state.project.instances.size()) - 1);
        }
    for (const Wire& wire : clipboard.wires)
    {
        state.project.addWire(wire.start + shift, wire.end + shift);
        pasted.wireIndices.push_back(static_cast<int>(state.project.wires.size()) - 1);
    }
    state.canvas->rebuild();
    return pasted;
}

void copySelection(EditState& state)
{
    if (state.project.isStateMachine())
    {
        state.shared.machineClipboard = state.canvas->copyMachineSelection();
        updateActionStates(state);
        return;
    }
    state.shared.clipboard = copyItems(state.project, state.canvas->selectedGateIndices(), state.canvas->selectedWireIndices());
    updateActionStates(state);
}

void deleteSelection(EditState& state)
{
    state.canvas->cancelCurrentAction();
    if (state.canvas->deleteSelectedMachineItems()) return;
    if (state.canvas->selectedGateIndices().empty() && state.canvas->selectedWireIndices().empty()) return;
    recordChange(state);
    state.canvas->deleteSelection();
}

void cutSelection(EditState& state)
{
    copySelection(state);
    deleteSelection(state);
}

void paste(EditState& state)
{
    state.canvas->cancelCurrentAction();
    if (state.project.isStateMachine())
    {
        state.canvas->pasteMachine(state.shared.machineClipboard);
        updateActionStates(state);
        return;
    }
    if (state.shared.clipboard.empty()) return;
    recordChange(state);
    const PastedItems pasted = addClipboardItems(state, state.shared.clipboard, QPointF(0, 0));
    state.canvas->selectItems(pasted.gateIndices, pasted.wireIndices);
    state.canvas->carrySelection(clipboardCenter(state.shared.clipboard));
}

int duplicateGate(EditState& state, int gateIndex)
{
    recordChange(state);
    const PastedItems pasted = addClipboardItems(state, copyItems(state.project, { gateIndex }, {}), QPointF(0, 0));
    return pasted.gateIndices.front();
}

void clearHistory(EditState& state)
{
    state.undoStack.clear();
    state.redoStack.clear();
    updateActionStates(state);
}

QAction* addEditAction(QMenu* menu, const QString& text, const QKeySequence& shortcut, std::function<void()> handler)
{
    QAction* action = menu->addAction(text);
    action->setShortcut(shortcut);
    QObject::connect(action, &QAction::triggered, menu, std::move(handler));
    return action;
}

void registerCanvas(EditorStates& editor, Canvas* canvas, QMenu* menu)
{
    auto state = std::make_shared<EditState>(EditState{ canvas->editedProject(), canvas, editor.shared, {}, {} });
    editor.states[canvas] = state;

    canvas->setEditActions(menu->actions());
    canvas->onBeforeChange([state]() { recordChange(*state); });
    canvas->onChangeCancelled([state]() { discardChange(*state); });
    canvas->onDeleteRequested([state]() { deleteSelection(*state); });
    canvas->onProjectReplaced([state]() { clearHistory(*state); });
    canvas->onDuplicateRequested([state](int gateIndex) { return duplicateGate(*state, gateIndex); });
    QObject::connect(canvas->scene(), &QGraphicsScene::selectionChanged, canvas, [&editor, canvas]() {
        if (editor.workspace.currentCanvas() == canvas) updateActionStates(editor.current());
    }, Qt::QueuedConnection);
}

std::function<void()> onCurrent(const std::shared_ptr<EditorStates>& editor, void (*action)(EditState&))
{
    return [editor, action]() {
        EditState& state = editor->current();
        if (!state.canvas->isSimulating()) action(state);
    };
}
}

void buildEditMenu(QMenuBar* menuBar, Workspace& workspace)
{
    auto editor = std::make_shared<EditorStates>(EditorStates{ workspace, {}, {} });
    QMenu* menu = menuBar->addMenu("Edit");
    EditActions& actions = editor->shared.actions;

    actions.undo = addEditAction(menu, "Undo", QKeySequence("Ctrl+Z"), onCurrent(editor, undo));
    actions.redo = addEditAction(menu, "Redo", QKeySequence("Ctrl+Shift+Z"), onCurrent(editor, redo));
    menu->addSeparator();
    actions.cut = addEditAction(menu, "Cut", QKeySequence("Ctrl+X"), onCurrent(editor, cutSelection));
    actions.copy = addEditAction(menu, "Copy", QKeySequence("Ctrl+C"), onCurrent(editor, copySelection));
    actions.paste = addEditAction(menu, "Paste", QKeySequence("Ctrl+V"), onCurrent(editor, paste));
    actions.remove = addEditAction(menu, "Delete", QKeySequence(Qt::Key_Delete), onCurrent(editor, deleteSelection));
    menu->addSeparator();
    addEditAction(menu, "Select All", QKeySequence::SelectAll, [editor]() {
        Canvas* canvas = editor->current().canvas;
        if (!canvas->isSimulating()) canvas->selectAll();
    });

    workspace.onCanvasCreated([editor, menu](Canvas* canvas) { registerCanvas(*editor, canvas, menu); });
    workspace.onCanvasDestroyed([editor](Canvas* canvas) { editor->states.erase(canvas); });
    workspace.onCurrentChanged([editor]() { updateActionStates(editor->current()); });
    updateActionStates(editor->current());
}