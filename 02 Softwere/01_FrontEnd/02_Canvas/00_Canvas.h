#pragma once

#include <QGraphicsView>
#include <QKeySequence>
#include <QStringList>
#include <QList>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "02_BackEnd/00_ClassStructures/05_Support.h"
#include "02_BackEnd/00_ClassStructures/07_StateMachine.h"

class Project;
class Simulator;
struct Wire;
class GateItem;
class GateSymbolItem;
class PinItem;
class PortItem;
class QGraphicsPathItem;
class StateItem;
class TransitionItem;
struct FsmTransition;
class WireItem;
class QGraphicsPathItem;
class QGraphicsRectItem;
class QAction;

namespace Board
{
constexpr double Grid = BoardLayout::Grid;
constexpr double PortZone = BoardLayout::PortZone;
constexpr double PortHeight = BoardLayout::PortSpacing;
constexpr double GateMargin = 1 * Grid;
constexpr double TextSize = 22.0;
constexpr double PinSnapDistance = 1 * Grid;
constexpr int HitPixels = 8;
constexpr double CornerRadius = 1 * Grid;
}

namespace Zoom
{
constexpr double Min = 0.5;
constexpr double Max = 4.0;
constexpr double Step = 1.15;
}

class Canvas : public QGraphicsView
{
public:
    enum class Tool { Select, Wire, Move, Copy, Delete, Place, State };
    using ToolChanged = std::function<void(Tool, const std::string&)>;
    using EditCallback = std::function<void()>;
    using DuplicateCallback = std::function<int(int)>;
    using ModuleCallback = std::function<void(int)>;
    using PressCallback = std::function<void(int, bool)>;

    explicit Canvas(Project& project, QWidget* parent = nullptr);

    void setTool(Tool tool, const std::string& definitionId = {});
    Tool currentTool() const { return tool; }
    Project& editedProject() const { return project; }
    void onToolChanged(ToolChanged callback);

    void zoomIn();
    void zoomOut();
    void resetZoom();
    void selectAll();

    void onBeforeChange(EditCallback callback);
    void onChangeCancelled(EditCallback callback);
    void onDeleteRequested(EditCallback callback);
    void onDuplicateRequested(DuplicateCallback callback);
    void onProjectReplaced(EditCallback callback);
    void onModuleOpenRequested(ModuleCallback callback);
    void onLeaveRequested(EditCallback callback);
    void onModulesChanged(EditCallback callback);
    void notifyModulesChanged();
    void setEditActions(const QList<QAction*>& actions);

    void cancelCurrentAction();
    void rebuild();
    void projectReplaced();
    std::vector<int> selectedGateIndices() const;
    std::vector<int> selectedWireIndices() const;
    void selectItems(const std::vector<int>& gateIndices, const std::vector<int>& wireIndices);
    void deleteSelection();
    void carrySelection(const QPointF& anchor);
    QPointF pastePosition() const;
    int placeGateNearCursor(const std::string& definitionId);
    bool deleteSelectedMachineItems();
    bool hasMachineSelection() const;
    StateMachine copyMachineSelection() const;
    void pasteMachine(const StateMachine& piece);
    bool isStateMachine() const;

    void showSimulation(const Simulator* running);
    void refreshSimulation();
    bool isSimulating() const { return simulator != nullptr; }
    void onInstancePressed(PressCallback callback);

    static QPointF snapToGrid(const QPointF& point);
    static QPointF constrainGatePosition(const QPointF& position, const QSizeF& size, const Project& project);
    QPointF constrainWirePoint(const QPointF& point) const;
    double boardWidth() const;
    double boardHeight() const;

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void drawBackground(QPainter* painter, const QRectF& rect) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;

private:
    void rebuildPorts();
    void updateSceneRect();
    bool openModuleAt(const QPoint& viewPosition);
    bool canResizeBoard() const;
    enum ResizeEdges { NoEdge = 0, LeftEdge = 1, RightEdge = 2, TopEdge = 4, BottomEdge = 8 };
    struct ContentBounds
    {
        double left;
        double top;
        double right;
        double bottom;
    };
    int resizeEdgesAt(const QPoint& viewPosition) const;
    static Qt::CursorShape cursorFor(int edges);
    ContentBounds contentBounds() const;
    bool isPortPosition(Point point) const;
    bool isInputPortPosition(Point point) const;
    bool isOutputPortPosition(Point point) const;
    double firstPortY() const;
    static double snapUp(double value);
    static double snapDown(double value);
    void startBoardResize(int edges);
    void resizeBoardTo(const QPointF& scenePosition);
    void moveRightEdgeTo(double sceneX);
    void moveBottomEdgeTo(double sceneY);
    void moveLeftEdgeTo(double sceneX);
    void moveTopEdgeTo(double sceneY);
    void rebuildKeepingView(const QPointF& shift);
    void finishBoardResize();
    PortItem* movablePortAt(const QPoint& viewPosition) const;
    void startPortDrag(PortItem* port);
    void movePortTo(double sceneY);
    void finishPortDrag();
    std::optional<PinType> portStripAt(const QPoint& viewPosition) const;
    void showPortMenu(PinType side, const QPoint& viewPosition);
    void renamePort(PortItem* port);
    void renamePortAt(int portIndex);
    double sideZone() const;
    void showMachinePinMenu(const QPoint& viewPosition);
    void addModuleActions(QMenu& menu, int instanceIndex);
    void addSignalAction(QMenu& menu, int instanceIndex);
    void attachPeripheral(GateSymbolItem* body, const std::string& definitionId);
    void simulationPress(const QPoint& viewPosition);
    void simulationRelease();
    bool isSignalGenerator(int instanceIndex) const;
    bool editSignalAt(const QPoint& viewPosition);
    void editSignalOf(int instanceIndex);
    void renameModuleOf(int instanceIndex);
    void createVariantOf(int instanceIndex);
    void changeModules(const std::function<bool()>& change);
    void changePorts(const std::function<bool()>& change);
    void rebuildMachineItems();
    QStringList dataInputNames() const;
    QStringList outputNames() const;
    QString transitionLabel(const FsmTransition& transition) const;
    StateItem* stateItemAt(const QPoint& viewPosition) const;
    TransitionItem* transitionItemAt(const QPoint& viewPosition) const;
    QPointF constrainStatePosition(const QPointF& scenePosition) const;
    void machineMousePress(QMouseEvent* event);
    void machineMouseMove(const QPointF& scenePosition);
    void addStateAt(const QPointF& scenePosition);
    void startStateDrag(int stateIndex, const QPointF& scenePosition);
    std::vector<int> selectedStateIndices() const;
    void duplicateStateAt(int stateIndex);
    void selectStates(const std::vector<int>& stateIndices);
    void updateConnectPreview(const QPointF& scenePosition);
    void moveStateTo(const QPointF& scenePosition);
    void finishStateDrag();
    void startConnect(int stateIndex);
    void finishConnect(int stateIndex);
    void cancelConnect();
    bool editMachineItemAt(const QPoint& viewPosition);
    void editState(int stateIndex);
    void editTransition(int transitionIndex);
    bool showMachineMenu(const QPoint& viewPosition);
    void deleteMachineItemAt(const QPoint& viewPosition);
    void changeMachine(const std::function<bool()>& change);
    void applyZoom();
    void addZoomShortcuts();
    void addViewShortcut(const QList<QKeySequence>& shortcuts, std::function<void()> handler);
    void zoomAt(const QPoint& viewPosition, double factor);
    void startPan(const QPoint& viewPosition);
    void panTo(const QPoint& viewPosition);
    void stopPan();
    bool panMoved() const;
    void updateCursor();
    void cancelAction();

    struct DraggedWireEnd
    {
        WireItem* wire;
        bool atStart;
        QPointF origin;
    };

    struct CarriedGate
    {
        GateItem* gate;
        QPointF origin;
    };

    struct CarriedWire
    {
        WireItem* wire;
        QPointF startOrigin;
        QPointF endOrigin;
    };

    struct ReroutedChain
    {
        PinItem* movingPin;
        PinItem* farPin;
        QPointF farPoint;
        std::vector<WireItem*> wires;
    };

    struct CarriedWireEnd
    {
        WireItem* wire;
        bool atStart;
        QPointF movingOrigin;
        QPointF otherOrigin;
        QPointF otherFollow;
        std::vector<DraggedWireEnd> neighbours;
    };

    PinItem* nearestPinWithin(const QPointF& scenePosition, double distance) const;
    QPointF snapPoint(const QPointF& scenePosition) const;
    bool pinSitsAt(const QPointF& scenePosition) const;
    int wiresTouching(const QPointF& scenePosition) const;
    bool wireMiddleAt(const QPointF& scenePosition) const;
    QPointF connectionPointAt(const QPoint& viewPosition) const;
    bool isConnectionPoint(const QPointF& scenePosition) const;
    bool drawingWire() const;
    void wireClick(const QPoint& viewPosition);
    void startWire(const QPointF& point);
    void addWirePoint(const QPointF& point);
    void finishWire();
    std::vector<QPointF> wireRoute(const std::vector<QPointF>& points) const;
    static constexpr int anyExit = -1;
    std::vector<QPointF> pinToPinRoute(const QPointF& start, const QPointF& end) const;
    std::vector<QPointF> routeBetween(const QPointF& start, int startExit, const QPointF& end, int endExit) const;
    PinItem* pinItemAt(const QPointF& scenePosition) const;
    int exitDirectionAt(const QPointF& pinPosition) const;
    std::vector<QRectF> gateRects() const;
    std::vector<Wire> wiresNotConnectedTo(const QPointF& start, const QPointF& end) const;
    std::vector<QPointF> pinPositions() const;
    void createWire(const QPointF& start, const QPointF& end);
    void updatePreview(const QPointF& cursor);
    void cancelWire();

    void drawJunctions(QPainter* painter) const;
    void drawDanglingEnds(QPainter* painter) const;

    QList<QGraphicsItem*> itemsNear(const QPoint& viewPosition) const;
    QGraphicsItem* topItemNear(const QPoint& viewPosition) const;
    void selectAt(const QPoint& viewPosition, bool addToSelection);
    void startBox(const QPointF& scenePosition);
    void updateBox(const QPointF& scenePosition);
    void finishBox(const QPointF& scenePosition);
    void removeBox();
    void requestDelete();
    void showEditMenu(const QPoint& viewPosition);
    void copyAt(const QPoint& viewPosition);
    void notifyBeforeChange();
    void notifyChangeCancelled();

    void pickUp(const QPoint& viewPosition);
    void startCarry(const std::vector<GateItem*>& gateItems, const std::vector<WireItem*>& wireItems, const QPointF& scenePosition);
    void carrySelected(const QPointF& scenePosition);
    bool carrying() const;
    std::vector<QPointF> movingPoints() const;
    bool isMovingPoint(const QPointF& scenePosition) const;
    bool isCarriedWire(const WireItem* wire) const;
    void applyCarry(const QPointF& delta);
    QPointF clampCarryDelta(const QPointF& delta) const;
    WireItem* wireAt(const QPoint& viewPosition) const;
    void startWireDrag(WireItem* wire, const QPointF& scenePosition);
    void addDraggedEnd(WireItem* wire, bool atStart);
    void moveWireDrag(const QPointF& scenePosition);
    void stopWireDrag();
    void cancelWireDrag();
    void buildWireDragEnds();

    PinItem* pinAt(const QPoint& viewPosition) const;
    QPointF clampWirePoint(const QPointF& point) const;
    static QPointF middleOf(const QPointF& start, const QPointF& end);
    static void setWireEnd(WireItem* wire, bool atStart, const QPointF& point);
    bool canStretchAt(const QPointF& point, const WireItem* wire) const;
    std::vector<DraggedWireEnd> endsAt(const QPointF& point, const WireItem* exclude) const;
    DraggedWireEnd jointAt(const QPointF& point);
    void removeJoints();

    void collectCarriedWireEnds();
    bool isReroutedWire(const WireItem* wire) const;
    std::vector<WireItem*> wiresEndingAt(const QPointF& point) const;
    ReroutedChain traceChain(PinItem* movingPin, WireItem* firstWire) const;
    void collectReroutedChains();
    void rerouteChains();
    CarriedWireEnd makeCarriedWireEnd(WireItem* wire, bool atStart, const QPointF& movingPoint);
    void drop();
    bool draggedSincePress(const QPoint& viewPosition) const;
    void cancelCarry();

    void createGhost(const std::string& definitionId);
    void moveGhost(const QPointF& scenePosition);
    void removeGhost();
    void addGateAt(const std::string& definitionId, const QPointF& position);

    void deleteAt(const QPoint& viewPosition);
    void deleteGate(GateItem* gate);
    void deleteWire(WireItem* wire);

    Project& project;
    QGraphicsScene* graphicsScene;
    Tool tool = Tool::Select;

    double zoomLevel = 1.0;
    bool panning = false;
    QPoint panLast;
    QPoint panStart;
    ToolChanged toolChanged;

    std::vector<GateItem*> gates;
    std::vector<WireItem*> wires;

    std::vector<QPointF> wirePoints;
    QGraphicsPathItem* previewPath = nullptr;

    std::vector<CarriedGate> carriedGates;
    std::vector<CarriedWire> carriedWires;
    QPointF carryPressScene;
    std::vector<CarriedWireEnd> carriedWireEnds;
    std::vector<ReroutedChain> reroutedChains;
    std::vector<Wire> wiresBeforeCarry;
    bool dragCarry = false;
    QPoint carryPressPoint;
    bool carriedEndsReady = false;
    bool carryIsCopy = false;

    QGraphicsRectItem* selectionBox = nullptr;
    QPointF boxStart;

    EditCallback beforeChange;
    EditCallback changeCancelled;
    EditCallback deleteRequested;
    DuplicateCallback duplicateRequested;
    EditCallback projectReplacedCallback;
    ModuleCallback moduleOpenRequested;
    EditCallback leaveRequested;
    EditCallback modulesChanged;
    int activeResize = NoEdge;
    PortItem* draggedPort = nullptr;
    std::vector<StateItem*> stateItems;
    std::vector<TransitionItem*> transitionItems;
    int draggedState = -1;
    bool stateDragMoved = false;
    QPointF stateDragOffset;
    std::vector<int> draggedGroup;
    std::vector<Point> draggedGroupOrigins;
    int connectFrom = -1;
    QGraphicsPathItem* connectPreview = nullptr;
    bool portDragMoved = false;
    bool viewCentered = false;
    QList<QAction*> editActions;
    bool contextMenuActive = false;
    QPointF contextScenePosition;

    WireItem* draggingWire = nullptr;
    QPointF wireDragStart;
    std::vector<DraggedWireEnd> draggedWireEnds;
    std::vector<WireItem*> joints;
    std::vector<PortItem*> portItems;

    std::string placeDefinitionId;
    QGraphicsRectItem* ghost = nullptr;

    const Simulator* simulator = nullptr;
    PressCallback instancePressed;
    int pressedInstance = -1;
};