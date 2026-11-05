#include "00_MenuBar.h"
#include <QAction>
#include <QGraphicsScene>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <algorithm>
#include <functional>
#include <memory>
#include "01_FrontEnd/02_Canvas/00_Canvas.h"
#include "02_BackEnd/00_ClassStructures/00_Project.h"

namespace
{
const size_t maxHistory = 100;

struct Snapshot
{
    std::vector<Instance> instances;
    std::vector<Wire> wires;
};

struct ClipboardGate
{
    std::string definitionId;
    Point position;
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

struct EditState
{
    Project& project;
    Canvas* canvas;
    std::vector<Snapshot> undoStack;
    std::vector<Snapshot> redoStack;
    Clipboard clipboard;
    EditActions actions;
};

bool hasSelection(const EditState& state)
{
    return !state.canvas->selectedGateIndices().empty() || !state.canvas->selectedWireIndices().empty();
}

void updateActionStates(EditState& state)
{
    const bool selected = hasSelection(state);
    state.actions.undo->setEnabled(!state.undoStack.empty());
    state.actions.redo->setEnabled(!state.redoStack.empty());
    state.actions.cut->setEnabled(selected);
    state.actions.copy->setEnabled(selected);
    state.actions.remove->setEnabled(selected);
    state.actions.paste->setEnabled(!state.clipboard.empty());
}

Snapshot takeSnapshot(const Project& project)
{
    return { project.instances, project.wires };
}

void restoreSnapshot(EditState& state, const Snapshot& snapshot)
{
    state.project.instances = snapshot.instances;
    state.project.wires = snapshot.wires;
    state.canvas->rebuild();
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
        copied.gates.push_back({ project.instances[index].definitionId, project.instances[index].position });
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
        if (state.project.place(gate.definitionId, gate.position + shift))
            pasted.gateIndices.push_back(static_cast<int>(state.project.instances.size()) - 1);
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
    state.clipboard = copyItems(state.project, state.canvas->selectedGateIndices(), state.canvas->selectedWireIndices());
    updateActionStates(state);
}

void deleteSelection(EditState& state)
{
    state.canvas->cancelCurrentAction();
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
    if (state.clipboard.empty()) return;
    recordChange(state);
    const PastedItems pasted = addClipboardItems(state, state.clipboard, QPointF(0, 0));
    state.canvas->selectItems(pasted.gateIndices, pasted.wireIndices);
    state.canvas->carrySelection(clipboardCenter(state.clipboard));
}

int duplicateGate(EditState& state, int gateIndex)
{
    recordChange(state);
    const PastedItems pasted = addClipboardItems(state, copyItems(state.project, { gateIndex }, {}), QPointF(0, 0));
    return pasted.gateIndices.front();
}

QAction* addEditAction(QMenu* menu, const QString& text, const QKeySequence& shortcut, std::function<void()> handler)
{
    QAction* action = menu->addAction(text);
    action->setShortcut(shortcut);
    QObject::connect(action, &QAction::triggered, menu, std::move(handler));
    return action;
}
}

void buildEditMenu(QMenuBar* menuBar, Project& project, Canvas* canvas)
{
    auto state = std::make_shared<EditState>(EditState{ project, canvas, {}, {}, {} });
    QMenu* menu = menuBar->addMenu("Edit");

    state->actions.undo = addEditAction(menu, "Undo", QKeySequence("Ctrl+Z"), [state]() { undo(*state); });
    state->actions.redo = addEditAction(menu, "Redo", QKeySequence("Ctrl+Shift+Z"), [state]() { redo(*state); });
    menu->addSeparator();
    state->actions.cut = addEditAction(menu, "Cut", QKeySequence("Ctrl+X"), [state]() { cutSelection(*state); });
    state->actions.copy = addEditAction(menu, "Copy", QKeySequence("Ctrl+C"), [state]() { copySelection(*state); });
    state->actions.paste = addEditAction(menu, "Paste", QKeySequence("Ctrl+V"), [state]() { paste(*state); });
    state->actions.remove = addEditAction(menu, "Delete", QKeySequence(Qt::Key_Delete), [state]() { deleteSelection(*state); });
    updateActionStates(*state);
    QObject::connect(canvas->scene(), &QGraphicsScene::selectionChanged, menu, [state]() { updateActionStates(*state); },
                     Qt::QueuedConnection);

    canvas->setEditActions(menu->actions());
    canvas->onBeforeChange([state]() { recordChange(*state); });
    canvas->onChangeCancelled([state]() { discardChange(*state); });
    canvas->onDeleteRequested([state]() { deleteSelection(*state); });
    canvas->onDuplicateRequested([state](int gateIndex) { return duplicateGate(*state, gateIndex); });
}