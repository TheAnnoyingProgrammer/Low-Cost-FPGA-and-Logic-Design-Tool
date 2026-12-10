#include "00_Canvas.h"
#include "01_GateItem.h"
#include "02_WireItem.h"
#include "03_PortItem.h"
#include "04_StateItem.h"
#include "05_TransitionItem.h"
#include "06_StateDialogs.h"
#include "07_PeripheralItem.h"
#include "08_SignalDialog.h"
#include <QAction>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QApplication>
#include <QKeySequence>
#include <QCursor>
#include <QFont>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QScrollBar>
#include <QWheelEvent>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <optional>
#include <limits>
#include <queue>
#include "02_BackEnd/00_ClassStructures/00_Project.h"
#include "02_BackEnd/02_Simulation/00_Simulator.h"

namespace
{
const QColor outsideColour(233, 235, 239);
const QColor boardColour(250, 250, 251);
const QColor gridColour(208, 212, 219);
const QColor projectStripColour(178, 216, 160);
const QColor moduleStripColour(204, 207, 212);
const QColor markColour(27, 127, 59);
const double junctionRadius = 4.0;
const double danglingSize = 6.0;

Point toPoint(const QPointF& point)
{
    return { point.x(), point.y() };
}

std::vector<QPointF> withCorners(const std::vector<QPointF>& points)
{
    std::vector<QPointF> routed;
    if (points.empty()) return routed;

    routed.push_back(points.front());
    for (size_t i = 1; i < points.size(); ++i)
    {
        routed.push_back(QPointF(points[i].x(), points[i - 1].y()));
        routed.push_back(points[i]);
    }
    return routed;
}

std::vector<QPointF> zRouteThrough(const QPointF& start, const QPointF& end, double middleX)
{
    return { start, QPointF(middleX, start.y()), QPointF(middleX, end.y()), end };
}

std::vector<QPointF> zRoute(const QPointF& start, const QPointF& end)
{
    if (start.y() == end.y()) return { start, end };
    const double middleX = Canvas::snapToGrid(QPointF((start.x() + end.x()) / 2, 0.0)).x();
    return zRouteThrough(start, end, middleX);
}

enum Direction { Right, Down, Left, Up, DirectionCount };

const int columnStep[DirectionCount] = { 1, 0, -1, 0 };
const int rowStep[DirectionCount] = { 0, 1, 0, -1 };
const int turnCost = 4;
const int crossingCost = 6;

Direction opposite(Direction direction)
{
    return static_cast<Direction>((direction + 2) % DirectionCount);
}

bool isHorizontalDirection(Direction direction)
{
    return direction == Right || direction == Left;
}

struct RouteRequest
{
    QPointF start;
    std::optional<Direction> startExit;
    QPointF end;
    std::optional<Direction> endExit;
    std::vector<QRectF> obstacles;
    std::vector<Wire> blockingWires;
    std::vector<QPointF> blockedPins;
    double boardWidth;
    double boardHeight;
};

struct GridCell
{
    int column = 0;
    int row = 0;

    bool operator==(const GridCell& other) const { return column == other.column && row == other.row; }
    bool operator!=(const GridCell& other) const { return !(*this == other); }
};

class GridRouter
{
public:
    explicit GridRouter(const RouteRequest& request);
    std::vector<QPointF> route();

private:
    enum class CellUse { Free, Blocked, HorizontalWire, VerticalWire };

    struct SearchEntry
    {
        int estimate;
        int cost;
        int state;
        bool operator>(const SearchEntry& other) const { return estimate > other.estimate; }
    };

    struct RouteWalk
    {
        bool valid = true;
        bool crosses = false;
    };

    const RouteRequest& request;
    const int columns;
    const int rows;
    std::vector<CellUse> cellUses;
    GridCell startCell;
    GridCell endCell;

    GridCell cellAt(const QPointF& point) const;
    QPointF pointAt(const GridCell& cell) const;
    bool inBounds(const GridCell& cell) const;
    int cellIndex(const GridCell& cell) const;
    int stateOf(const GridCell& cell, Direction direction) const;
    GridCell cellOfState(int state) const;
    Direction directionOfState(int state) const;
    CellUse& useOf(const GridCell& cell);
    CellUse useOf(const GridCell& cell) const;

    void markObstacles();
    void markWire(const Wire& wire);
    void markWireCell(const GridCell& cell, CellUse wireUse);
    void markPins();
    bool canTurnAt(const GridCell& cell) const;
    bool canEnter(const GridCell& cell, Direction direction, bool& crossing) const;
    int distanceToEnd(const GridCell& cell) const;
    std::vector<QPointF> tracePath(const std::vector<int>& previous, int endState) const;
    std::vector<std::vector<QPointF>> middleFirstCandidates() const;
    RouteWalk walk(const std::vector<QPointF>& corners) const;
    std::vector<QPointF> straightestClearRoute() const;
    std::vector<QPointF> searchRoute();
};

GridRouter::GridRouter(const RouteRequest& request)
    : request(request)
    , columns(qRound((request.boardWidth - 2 * Board::PortZone) / Board::Grid) + 1)
    , rows(qRound(request.boardHeight / Board::Grid) + 1)
    , cellUses(columns * rows, CellUse::Free)
    , startCell(cellAt(request.start))
    , endCell(cellAt(request.end))
{
    markObstacles();
    for (const Wire& wire : request.blockingWires)
        markWire(wire);
    markPins();
    if (inBounds(startCell)) useOf(startCell) = CellUse::Free;
    if (inBounds(endCell)) useOf(endCell) = CellUse::Free;
}

GridCell GridRouter::cellAt(const QPointF& point) const
{
    return { qRound((point.x() - Board::PortZone) / Board::Grid), qRound(point.y() / Board::Grid) };
}

QPointF GridRouter::pointAt(const GridCell& cell) const
{
    return { Board::PortZone + cell.column * Board::Grid, cell.row * Board::Grid };
}

bool GridRouter::inBounds(const GridCell& cell) const
{
    return cell.column >= 0 && cell.column < columns && cell.row >= 0 && cell.row < rows;
}

int GridRouter::cellIndex(const GridCell& cell) const
{
    return cell.row * columns + cell.column;
}

int GridRouter::stateOf(const GridCell& cell, Direction direction) const
{
    return cellIndex(cell) * DirectionCount + direction;
}

GridCell GridRouter::cellOfState(int state) const
{
    const int index = state / DirectionCount;
    return { index % columns, index / columns };
}

Direction GridRouter::directionOfState(int state) const
{
    return static_cast<Direction>(state % DirectionCount);
}

GridRouter::CellUse& GridRouter::useOf(const GridCell& cell)
{
    return cellUses[cellIndex(cell)];
}

GridRouter::CellUse GridRouter::useOf(const GridCell& cell) const
{
    return cellUses[cellIndex(cell)];
}

void GridRouter::markObstacles()
{
    for (const QRectF& obstacle : request.obstacles)
    {
        const GridCell topLeft = cellAt(obstacle.topLeft());
        const GridCell bottomRight = cellAt(obstacle.bottomRight());
        for (int row = topLeft.row; row <= bottomRight.row; ++row)
            for (int column = topLeft.column; column <= bottomRight.column; ++column)
                if (inBounds({ column, row })) useOf({ column, row }) = CellUse::Blocked;
    }
}

void GridRouter::markWireCell(const GridCell& cell, CellUse wireUse)
{
    if (!inBounds(cell)) return;
    CellUse& use = useOf(cell);
    use = use == CellUse::Free ? wireUse : CellUse::Blocked;
}

void GridRouter::markWire(const Wire& wire)
{
    const GridCell first = cellAt({ wire.start.x, wire.start.y });
    const GridCell last = cellAt({ wire.end.x, wire.end.y });
    const bool horizontal = first.row == last.row;
    const bool vertical = first.column == last.column;

    if (horizontal != vertical)
    {
        const CellUse wireUse = horizontal ? CellUse::HorizontalWire : CellUse::VerticalWire;
        const int columnDelta = (last.column > first.column) - (last.column < first.column);
        const int rowDelta = (last.row > first.row) - (last.row < first.row);
        for (GridCell cell = first; cell != last; cell = { cell.column + columnDelta, cell.row + rowDelta })
            markWireCell(cell, wireUse);
    }
    for (const GridCell& end : { first, last })
        if (inBounds(end)) useOf(end) = CellUse::Blocked;
}

void GridRouter::markPins()
{
    for (const QPointF& pin : request.blockedPins)
    {
        const GridCell cell = cellAt(pin);
        if (inBounds(cell)) useOf(cell) = CellUse::Blocked;
    }
}

bool GridRouter::canTurnAt(const GridCell& cell) const
{
    return cell != startCell && useOf(cell) == CellUse::Free;
}

bool GridRouter::canEnter(const GridCell& cell, Direction direction, bool& crossing) const
{
    crossing = false;
    if (!inBounds(cell) || cell == startCell) return false;
    if (cell == endCell) return !request.endExit || direction == opposite(*request.endExit);

    switch (useOf(cell))
    {
    case CellUse::Free:           return true;
    case CellUse::Blocked:        return false;
    case CellUse::HorizontalWire: crossing = !isHorizontalDirection(direction); return crossing;
    case CellUse::VerticalWire:   crossing = isHorizontalDirection(direction); return crossing;
    }
    return false;
}

int GridRouter::distanceToEnd(const GridCell& cell) const
{
    return std::abs(cell.column - endCell.column) + std::abs(cell.row - endCell.row);
}

std::vector<QPointF> GridRouter::tracePath(const std::vector<int>& previous, int endState) const
{
    std::vector<QPointF> cells;
    for (int state = endState; state >= 0; state = previous[state])
        cells.push_back(pointAt(cellOfState(state)));
    std::reverse(cells.begin(), cells.end());

    std::vector<QPointF> corners{ cells.front() };
    for (size_t i = 1; i + 1 < cells.size(); ++i)
    {
        const QPointF incoming = cells[i] - cells[i - 1];
        const QPointF outgoing = cells[i + 1] - cells[i];
        if (incoming != outgoing) corners.push_back(cells[i]);
    }
    corners.push_back(cells.back());
    return corners;
}

std::vector<std::vector<QPointF>> GridRouter::middleFirstCandidates() const
{
    const QPointF start = pointAt(startCell);
    const QPointF end = pointAt(endCell);
    if (start.y() == end.y()) return { { start, end } };

    const double left = std::min(start.x(), end.x());
    const double right = std::max(start.x(), end.x());
    const double middle = Canvas::snapToGrid(QPointF((left + right) / 2, 0.0)).x();
    auto isInside = [&](double x) { return x > left && x < right; };

    std::vector<std::vector<QPointF>> candidates;
    for (double offset = 0.0; isInside(middle + offset) || isInside(middle - offset); offset += Board::Grid)
        for (double middleX : { middle + offset, middle - offset })
        {
            if (offset == 0.0 && middleX != middle + offset) continue;
            if (isInside(middleX)) candidates.push_back(zRouteThrough(start, end, middleX));
        }
    return candidates;
}

GridRouter::RouteWalk GridRouter::walk(const std::vector<QPointF>& corners) const
{
    RouteWalk result;
    std::optional<Direction> heading;
    for (size_t i = 1; i < corners.size(); ++i)
    {
        GridCell cell = cellAt(corners[i - 1]);
        const GridCell target = cellAt(corners[i]);
        const int columnDelta = (target.column > cell.column) - (target.column < cell.column);
        const int rowDelta = (target.row > cell.row) - (target.row < cell.row);
        if (columnDelta != 0 && rowDelta != 0) return { false, false };
        if (columnDelta == 0 && rowDelta == 0) continue;

        const Direction direction = columnDelta > 0 ? Right : columnDelta < 0 ? Left : rowDelta > 0 ? Down : Up;
        if (!heading && request.startExit && direction != *request.startExit) return { false, false };
        if (heading && direction != *heading && !canTurnAt(cell)) return { false, false };
        heading = direction;

        while (cell != target)
        {
            cell = { cell.column + columnDelta, cell.row + rowDelta };
            bool crossing = false;
            if (!canEnter(cell, direction, crossing)) return { false, false };
            result.crosses = result.crosses || crossing;
        }
    }
    return result;
}

std::vector<QPointF> GridRouter::straightestClearRoute() const
{
    const std::vector<std::vector<QPointF>> candidates = middleFirstCandidates();
    for (bool allowCrossings : { false, true })
        for (const std::vector<QPointF>& candidate : candidates)
        {
            const RouteWalk result = walk(candidate);
            if (result.valid && (allowCrossings || !result.crosses)) return candidate;
        }
    return {};
}

std::vector<QPointF> GridRouter::route()
{
    if (!inBounds(startCell) || !inBounds(endCell) || startCell == endCell) return {};
    const std::vector<QPointF> straightest = straightestClearRoute();
    if (!straightest.empty()) return straightest;
    return searchRoute();
}

std::vector<QPointF> GridRouter::searchRoute()
{
    const int stateCount = columns * rows * DirectionCount;
    std::vector<int> bestCost(stateCount, std::numeric_limits<int>::max());
    std::vector<int> previous(stateCount, -1);
    std::priority_queue<SearchEntry, std::vector<SearchEntry>, std::greater<SearchEntry>> open;

    for (int direction = 0; direction < DirectionCount; ++direction)
    {
        if (request.startExit && direction != *request.startExit) continue;
        const int firstState = stateOf(startCell, static_cast<Direction>(direction));
        bestCost[firstState] = 0;
        open.push({ distanceToEnd(startCell), 0, firstState });
    }

    while (!open.empty())
    {
        const SearchEntry entry = open.top();
        open.pop();
        if (entry.cost > bestCost[entry.state]) continue;

        const GridCell cell = cellOfState(entry.state);
        if (cell == endCell) return tracePath(previous, entry.state);

        const Direction heading = directionOfState(entry.state);
        for (int turn = 0; turn < DirectionCount; ++turn)
        {
            const Direction direction = static_cast<Direction>(turn);
            if (direction == opposite(heading)) continue;
            const bool turning = direction != heading;
            if (turning && !canTurnAt(cell)) continue;

            const GridCell next{ cell.column + columnStep[direction], cell.row + rowStep[direction] };
            bool crossing = false;
            if (!canEnter(next, direction, crossing)) continue;

            const int cost = entry.cost + 1 + (turning ? turnCost : 0) + (crossing ? crossingCost : 0);
            const int nextState = stateOf(next, direction);
            if (cost >= bestCost[nextState]) continue;
            bestCost[nextState] = cost;
            previous[nextState] = entry.state;
            open.push({ cost + distanceToEnd(next), cost, nextState });
        }
    }
    return {};
}

bool isHorizontal(const WireItem* wire)
{
    return wire->startPoint() != wire->endPoint() && wire->startPoint().y() == wire->endPoint().y();
}

bool isVertical(const WireItem* wire)
{
    return wire->startPoint() != wire->endPoint() && wire->startPoint().x() == wire->endPoint().x();
}

bool arePerpendicular(const WireItem* first, const WireItem* second)
{
    return (isHorizontal(first) && isVertical(second)) || (isVertical(first) && isHorizontal(second));
}

QPainterPath routePath(const std::vector<QPointF>& points)
{
    QPainterPath path;
    if (points.empty()) return path;

    path.moveTo(points.front());
    for (size_t i = 1; i < points.size(); ++i)
        path.lineTo(points[i]);
    return path;
}
}

Canvas::Canvas(Project& project, QWidget* parent)
    : QGraphicsView(parent)
    , project(project)
    , graphicsScene(new QGraphicsScene(this))
{
    setScene(graphicsScene);
    updateSceneRect();
    setRenderHint(QPainter::Antialiasing);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setMouseTracking(true);
    rebuild();
    addZoomShortcuts();
    updateCursor();
}

QPointF Canvas::snapToGrid(const QPointF& point)
{
    return QPointF(qRound(point.x() / Board::Grid) * Board::Grid,
                   qRound(point.y() / Board::Grid) * Board::Grid);
}

QPointF Canvas::constrainGatePosition(const QPointF& position, const QSizeF& size, const Project& project)
{
    const QPointF snapped = snapToGrid(position);
    const double minX = Board::PortZone + Board::GateMargin;
    const double maxX = std::max(minX, project.boardWidth - Board::PortZone - Board::GateMargin - size.width());
    const double maxY = std::max(Board::Grid, project.boardHeight() - Board::Grid - size.height());
    return QPointF(std::clamp(snapped.x(), minX, maxX), std::clamp(snapped.y(), Board::Grid, maxY));
}

double Canvas::boardWidth() const
{
    return project.boardWidth;
}

double Canvas::boardHeight() const
{
    return project.boardHeight();
}

void Canvas::updateSceneRect()
{
    const double margin = 2 * std::max(boardWidth(), boardHeight());
    const QRectF wanted(-margin, -margin, boardWidth() + 2 * margin, boardHeight() + 2 * margin);
    if (!graphicsScene->sceneRect().contains(wanted)) graphicsScene->setSceneRect(wanted.united(graphicsScene->sceneRect()));
}

QPointF Canvas::constrainWirePoint(const QPointF& point) const
{
    const QPointF snapped = snapToGrid(point);
    return QPointF(std::clamp(snapped.x(), Board::PortZone, boardWidth() - Board::PortZone),
                   std::clamp(snapped.y(), 0.0, boardHeight()));
}

void Canvas::rebuildPorts()
{
    for (PortItem* port : portItems) delete port;
    portItems.clear();
    project.layoutPorts();
    if (isStateMachine())
    {
        updateSceneRect();
        return;
    }

    for (int i = 0; i < static_cast<int>(project.ports.size()); ++i)
    {
        const Port& port = project.ports[i];
        const bool isInput = port.direction == PinType::Input;
        auto* item = new PortItem(i, QString::fromStdString(port.name),
                                  isInput ? PortItem::Direction::Input : PortItem::Direction::Output, project);
        item->setPos(isInput ? 0.0 : boardWidth() - Board::PortZone, port.position.y - Board::PortHeight / 2);
        graphicsScene->addItem(item);
        portItems.push_back(item);
    }
    updateSceneRect();
}

void Canvas::onModulesChanged(EditCallback callback)
{
    modulesChanged = std::move(callback);
}

void Canvas::notifyModulesChanged()
{
    if (modulesChanged) modulesChanged();
}

void Canvas::addModuleActions(QMenu& menu, int instanceIndex)
{
    const Definition* definition = project.instances[instanceIndex].definition;
    if (!definition || !definition->isModule()) return;

    menu.addSeparator();
    connect(menu.addAction("Open Module"), &QAction::triggered, this, [this, instanceIndex]() {
        if (moduleOpenRequested) moduleOpenRequested(instanceIndex);
    });
    connect(menu.addAction("Rename Module..."), &QAction::triggered, this, [this, instanceIndex]() { renameModuleOf(instanceIndex); });
    connect(menu.addAction("Create Variant..."), &QAction::triggered, this, [this, instanceIndex]() { createVariantOf(instanceIndex); });
}

void Canvas::addSignalAction(QMenu& menu, int instanceIndex)
{
    if (!isSignalGenerator(instanceIndex)) return;
    menu.addSeparator();
    connect(menu.addAction("Signal Settings..."), &QAction::triggered, this, [this, instanceIndex]() { editSignalOf(instanceIndex); });
}

bool Canvas::isSignalGenerator(int instanceIndex) const
{
    return peripheralTypeOf(project.instances[instanceIndex].definitionId) == PeripheralType::SignalGenerator;
}

bool Canvas::editSignalAt(const QPoint& viewPosition)
{
    auto* gate = qgraphicsitem_cast<GateItem*>(topItemNear(viewPosition));
    if (!gate || !isSignalGenerator(gate->index())) return false;
    cancelCurrentAction();
    editSignalOf(gate->index());
    return true;
}

void Canvas::editSignalOf(int instanceIndex)
{
    const std::optional<SignalSettings> chosen =
        editSignalDialog(this, project.instances[instanceIndex].signal.value_or(SignalSettings{}));
    if (!chosen) return;
    notifyBeforeChange();
    project.instances[instanceIndex].signal = *chosen;
    rebuild();
}

void Canvas::attachPeripheral(GateSymbolItem* body, const std::string& definitionId)
{
    if (const std::optional<PeripheralType> type = peripheralTypeOf(definitionId)) new PeripheralItem(*type, project, body);
}

void Canvas::onInstancePressed(PressCallback callback)
{
    instancePressed = std::move(callback);
}

void Canvas::showSimulation(const Simulator* running)
{
    cancelAction();
    graphicsScene->clearSelection();
    simulator = running;
    pressedInstance = -1;
    if (simulator) setTool(Tool::Select);
    refreshSimulation();
}

void Canvas::refreshSimulation()
{
    for (WireItem* wire : wires)
        wire->setLevel(simulator ? std::optional<bool>(simulator->wireLevel(wire->index())) : std::nullopt);
    for (GateItem* gate : gates)
        for (QGraphicsItem* child : gate->childItems())
            if (auto* peripheral = qgraphicsitem_cast<PeripheralItem*>(child)) peripheral->showFrom(simulator);
}

void Canvas::simulationPress(const QPoint& viewPosition)
{
    auto* gate = qgraphicsitem_cast<GateItem*>(topItemNear(viewPosition));
    if (!gate || !instancePressed) return;
    pressedInstance = gate->index();
    instancePressed(pressedInstance, true);
}

void Canvas::simulationRelease()
{
    if (pressedInstance >= 0 && instancePressed) instancePressed(pressedInstance, false);
    pressedInstance = -1;
}

void Canvas::renameModuleOf(int instanceIndex)
{
    const QString current = QString::fromStdString(project.instances[instanceIndex].definition->name);
    bool accepted = false;
    const QString entered = QInputDialog::getText(this, "Rename Module", "Module name:", QLineEdit::Normal, current, &accepted).trimmed();
    if (!accepted || entered.isEmpty() || entered == current) return;

    if (project.isModuleNameTaken(entered.toStdString()))
    {
        QMessageBox::warning(this, "Name taken", "A module named " + entered + " already exists.");
        return;
    }
    changeModules([this, current, entered]() { return project.renameModule(current.toStdString(), entered.toStdString()); });
}

void Canvas::createVariantOf(int instanceIndex)
{
    const std::string original = project.instances[instanceIndex].definition->name;
    bool accepted = false;
    const QString entered = QInputDialog::getText(this, "Create Variant", "New module name:", QLineEdit::Normal,
                                                  QString::fromStdString(project.uniqueModuleName(original)), &accepted).trimmed();
    if (!accepted || entered.isEmpty()) return;

    if (project.isModuleNameTaken(entered.toStdString()))
    {
        QMessageBox::warning(this, "Name taken", "A module named " + entered + " already exists.");
        return;
    }
    changeModules([this, instanceIndex, entered]() { return project.createVariant(instanceIndex, entered.toStdString()); });
}

void Canvas::changeModules(const std::function<bool()>& change)
{
    notifyBeforeChange();
    if (!change())
    {
        notifyChangeCancelled();
        return;
    }
    rebuild();
    notifyModulesChanged();
}

void Canvas::onModuleOpenRequested(ModuleCallback callback)
{
    moduleOpenRequested = std::move(callback);
}

void Canvas::onLeaveRequested(EditCallback callback)
{
    leaveRequested = std::move(callback);
}

bool Canvas::openModuleAt(const QPoint& viewPosition)
{
    auto* gate = qgraphicsitem_cast<GateItem*>(topItemNear(viewPosition));
    if (!gate || !moduleOpenRequested) return false;
    const Definition* definition = project.instances[gate->index()].definition;
    if (!definition || !definition->isModule()) return false;

    cancelCurrentAction();
    moduleOpenRequested(gate->index());
    return true;
}

bool Canvas::canResizeBoard() const
{
    return (tool == Tool::Select || tool == Tool::Move) && !carrying() && !drawingWire();
}

int Canvas::resizeEdgesAt(const QPoint& viewPosition) const
{
    const QPointF point = mapToScene(viewPosition);
    const double tolerance = Board::HitPixels / transform().m11();
    const bool withinX = point.x() >= -tolerance && point.x() <= boardWidth() + tolerance;
    const bool withinY = point.y() >= -tolerance && point.y() <= boardHeight() + tolerance;

    int edges = NoEdge;
    if (withinY && std::abs(point.x()) <= tolerance) edges |= LeftEdge;
    if (withinY && std::abs(point.x() - boardWidth()) <= tolerance) edges |= RightEdge;
    if (withinX && std::abs(point.y()) <= tolerance) edges |= TopEdge;
    if (withinX && std::abs(point.y() - boardHeight()) <= tolerance) edges |= BottomEdge;
    return edges;
}

Qt::CursorShape Canvas::cursorFor(int edges)
{
    const bool horizontal = edges & (LeftEdge | RightEdge);
    const bool vertical = edges & (TopEdge | BottomEdge);
    if (horizontal && vertical)
    {
        const bool mainDiagonal = (edges & LeftEdge && edges & TopEdge) || (edges & RightEdge && edges & BottomEdge);
        return mainDiagonal ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
    }
    if (horizontal) return Qt::SizeHorCursor;
    if (vertical) return Qt::SizeVerCursor;
    return Qt::ArrowCursor;
}

Canvas::ContentBounds Canvas::contentBounds() const
{
    ContentBounds bounds{ boardWidth(), boardHeight(), 0.0, 0.0 };
    auto include = [&bounds](const QRectF& area) {
        bounds.left = std::min(bounds.left, area.left());
        bounds.top = std::min(bounds.top, area.top());
        bounds.right = std::max(bounds.right, area.right());
        bounds.bottom = std::max(bounds.bottom, area.bottom());
    };
    for (const GateItem* gate : gates)
        include(gate->mapRectToScene(gate->rect()).adjusted(-Board::GateMargin, -Board::GateMargin,
                                                            Board::GateMargin, Board::GateMargin));
    for (const Wire& wire : project.wires)
        for (Point point : { wire.start, wire.end })
            if (!isPortPosition(point)) include(QRectF(point.x, point.y, 0.0, 0.0));
    for (const StateItem* state : stateItems)
        include(state->mapRectToScene(state->rect()).adjusted(-Board::Grid, -Board::Grid, Board::Grid, Board::Grid));
    return bounds;
}

bool Canvas::isPortPosition(Point point) const
{
    for (const Port& port : project.ports)
        if (samePosition(port.position, point)) return true;
    return false;
}

void Canvas::startBoardResize(int edges)
{
    notifyBeforeChange();
    activeResize = edges;
    viewport()->setCursor(cursorFor(edges));
}

void Canvas::resizeBoardTo(const QPointF& scenePosition)
{
    const QPointF snapped = snapToGrid(scenePosition);
    if (activeResize & RightEdge) moveRightEdgeTo(snapped.x());
    if (activeResize & BottomEdge) moveBottomEdgeTo(snapped.y());
    if (activeResize & LeftEdge) moveLeftEdgeTo(snapped.x());
    if (activeResize & TopEdge) moveTopEdgeTo(snapped.y());
}

void Canvas::moveRightEdgeTo(double sceneX)
{
    const ContentBounds content = contentBounds();
    const double width = std::max({ sceneX, project.minimumBoardWidth(), snapUp(content.right + sideZone()) });
    if (width == project.boardWidth) return;

    const double shift = width - project.boardWidth;
    for (Wire& wire : project.wires)
        for (Point* point : { &wire.start, &wire.end })
            if (isOutputPortPosition(*point)) point->x += shift;
    project.boardWidth = width;
    project.layoutPorts();
    rebuildKeepingView({ 0.0, 0.0 });
}

void Canvas::moveBottomEdgeTo(double sceneY)
{
    const ContentBounds content = contentBounds();
    const double height = std::max({ sceneY, project.minimumBoardHeight(), snapUp(content.bottom) });
    if (height == project.boardHeight()) return;

    project.storedHeight = height;
    rebuildKeepingView({ 0.0, 0.0 });
}

void Canvas::moveLeftEdgeTo(double sceneX)
{
    const ContentBounds content = contentBounds();
    const double widest = boardWidth() - project.minimumBoardWidth();
    const double edge = std::min({ sceneX, widest, snapDown(content.left - sideZone()) });
    if (edge == 0.0) return;

    const double shift = -edge;
    for (Instance& instance : project.instances) instance.position.x += shift;
    for (Wire& wire : project.wires)
        for (Point* point : { &wire.start, &wire.end })
            if (!isInputPortPosition(*point)) point->x += shift;
    project.boardWidth += shift;
    project.layoutPorts();
    rebuildKeepingView({ shift, 0.0 });
}

void Canvas::moveTopEdgeTo(double sceneY)
{
    const ContentBounds content = contentBounds();
    const double tallest = boardHeight() - project.minimumBoardHeight();
    const double portLimit = isStateMachine() ? content.top : firstPortY() - BoardLayout::PortClearance;
    const double lowestTop = std::min(snapDown(content.top), portLimit);
    const double edge = std::min({ sceneY, tallest, lowestTop });
    if (edge == 0.0) return;

    const double shift = -edge;
    const double height = boardHeight() + shift;
    for (Instance& instance : project.instances) instance.position.y += shift;
    for (Wire& wire : project.wires)
    {
        wire.start.y += shift;
        wire.end.y += shift;
    }
    for (Port& port : project.ports) port.position.y += shift;
    project.storedHeight = height;
    rebuildKeepingView({ 0.0, shift });
}

double Canvas::firstPortY() const
{
    double first = boardHeight();
    for (const Port& port : project.ports) first = std::min(first, port.position.y);
    return first;
}

bool Canvas::isInputPortPosition(Point point) const
{
    for (const Port& port : project.ports)
        if (port.direction == PinType::Input && samePosition(port.position, point)) return true;
    return false;
}

bool Canvas::isOutputPortPosition(Point point) const
{
    for (const Port& port : project.ports)
        if (port.direction == PinType::Output && samePosition(port.position, point)) return true;
    return false;
}

double Canvas::snapUp(double value)
{
    return std::ceil(value / Board::Grid) * Board::Grid;
}

double Canvas::snapDown(double value)
{
    return std::floor(value / Board::Grid) * Board::Grid;
}

void Canvas::rebuildKeepingView(const QPointF& shift)
{
    const int horizontal = horizontalScrollBar()->value();
    const int vertical = verticalScrollBar()->value();
    rebuild();
    updateSceneRect();
    horizontalScrollBar()->setValue(horizontal + qRound(shift.x() * transform().m11()));
    verticalScrollBar()->setValue(vertical + qRound(shift.y() * transform().m22()));
}

void Canvas::finishBoardResize()
{
    activeResize = NoEdge;
    updateCursor();
}

PortItem* Canvas::movablePortAt(const QPoint& viewPosition) const
{
    if (!project.isModuleLike()) return nullptr;
    for (QGraphicsItem* item : items(viewPosition))
        if (auto* port = qgraphicsitem_cast<PortItem*>(item)) return port;
    return nullptr;
}

void Canvas::startPortDrag(PortItem* port)
{
    notifyBeforeChange();
    draggedPort = port;
    portDragMoved = false;
    wiresBeforeCarry = project.wires;
    reroutedChains.clear();
    for (WireItem* wire : wiresEndingAt(port->pinItem()->scenePos()))
        reroutedChains.push_back(traceChain(port->pinItem(), wire));
    viewport()->setCursor(Qt::SizeVerCursor);
}

void Canvas::movePortTo(double sceneY)
{
    const QPointF before = draggedPort->pos();
    draggedPort->setPos(QPointF(before.x(), sceneY - Board::PortHeight / 2));
    if (draggedPort->pos() == before) return;
    portDragMoved = true;
    rerouteChains();
    graphicsScene->update();
}

void Canvas::finishPortDrag()
{
    if (draggedPort && !portDragMoved) notifyChangeCancelled();
    draggedPort = nullptr;
    reroutedChains.clear();
    updateCursor();
}

std::optional<PinType> Canvas::portStripAt(const QPoint& viewPosition) const
{
    if (!project.isModuleLike() || isStateMachine()) return std::nullopt;
    const QPointF scenePosition = mapToScene(viewPosition);
    if (scenePosition.y() < 0.0 || scenePosition.y() > boardHeight()) return std::nullopt;
    if (scenePosition.x() >= 0.0 && scenePosition.x() <= Board::PortZone) return PinType::Input;
    if (scenePosition.x() >= boardWidth() - Board::PortZone && scenePosition.x() <= boardWidth()) return PinType::Output;
    return std::nullopt;
}

void Canvas::showPortMenu(PinType side, const QPoint& viewPosition)
{
    const QString sideName = side == PinType::Input ? "input" : "output";
    PortItem* port = movablePortAt(viewPosition);
    QMenu menu(this);
    QAction* rename = port ? menu.addAction("Rename pin...") : nullptr;
    if (rename) menu.addSeparator();
    QAction* add = menu.addAction("Add " + sideName + " pin");
    QAction* remove = menu.addAction("Remove " + sideName + " pin");
    remove->setEnabled(project.portCount(side) > BoardLayout::MinimumPortCount);

    QAction* chosen = menu.exec(viewport()->mapToGlobal(viewPosition));
    if (rename && chosen == rename) renamePort(port);
    else if (chosen == add) changePorts([this, side]() { return project.addPort(side); });
    else if (chosen == remove) changePorts([this, side]() { return project.removePort(side); });
}

void Canvas::renamePort(PortItem* port)
{
    renamePortAt(port->index());
}

void Canvas::renamePortAt(int portIndex)
{
    const QString current = QString::fromStdString(project.ports[portIndex].name);
    if (project.isStateMachine() && isControlPortName(current.toStdString()))
    {
        QMessageBox::information(this, "Rename pin", "The clk and reset pins of a state machine can't be renamed.");
        return;
    }
    bool accepted = false;
    const QString entered = QInputDialog::getText(this, "Rename pin", "Pin name:", QLineEdit::Normal, current, &accepted).trimmed();
    if (!accepted || entered.isEmpty() || entered == current) return;

    if (project.hasPortNamed(entered.toStdString()))
    {
        QMessageBox::warning(this, "Name taken", "Another pin is already named " + entered + ".");
        return;
    }
    changePorts([this, portIndex, entered]() { return project.renamePort(portIndex, entered.toStdString()); });
}

void Canvas::changePorts(const std::function<bool()>& change)
{
    notifyBeforeChange();
    if (!change())
    {
        notifyChangeCancelled();
        return;
    }
    rebuildPorts();
    rebuildMachineItems();
    refreshSimulation();
    graphicsScene->update();
}

void Canvas::onToolChanged(ToolChanged callback)
{
    toolChanged = std::move(callback);
}

void Canvas::setTool(Tool newTool, const std::string& definitionId)
{
    if (simulator) newTool = Tool::Select;
    cancelAction();
    tool = newTool;
    placeDefinitionId = newTool == Tool::Place ? definitionId : std::string();

    if (tool != Tool::Select) graphicsScene->clearSelection();
    if (tool == Tool::Place) createGhost(placeDefinitionId);

    updateCursor();
    if (toolChanged) toolChanged(tool, placeDefinitionId);
}

void Canvas::cancelAction()
{
    cancelConnect();
    cancelWire();
    cancelCarry();
    cancelWireDrag();
    removeGhost();
    removeBox();
}

void Canvas::updateCursor()
{
    Qt::CursorShape shape = Qt::ArrowCursor;
    switch (tool)
    {
    case Tool::Select: shape = Qt::ArrowCursor; break;
    case Tool::Wire:   shape = Qt::CrossCursor; break;
    case Tool::Move:   shape = carrying() ? Qt::BlankCursor : Qt::SizeAllCursor; break;
    case Tool::Copy:   shape = carrying() ? Qt::BlankCursor : Qt::DragCopyCursor; break;
    case Tool::Delete: shape = Qt::ForbiddenCursor; break;
    case Tool::Place:  shape = Qt::BlankCursor; break;
    case Tool::State:  shape = Qt::CrossCursor; break;
    }
    viewport()->setCursor(shape);
}

void Canvas::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton)
    {
        startPan(event->pos());
        return;
    }
    if (simulator)
    {
        if (event->button() == Qt::LeftButton) simulationPress(event->pos());
        return;
    }
    if (event->button() != Qt::LeftButton)
    {
        QGraphicsView::mousePressEvent(event);
        return;
    }

    if (carrying() && !dragCarry)
    {
        drop();
        return;
    }

    if (canResizeBoard())
    {
        if (const int edges = resizeEdgesAt(event->pos()); edges != NoEdge)
        {
            startBoardResize(edges);
            return;
        }
        if (PortItem* port = movablePortAt(event->pos()))
        {
            startPortDrag(port);
            return;
        }
    }

    if (isStateMachine())
    {
        machineMousePress(event);
        return;
    }

    if ((tool == Tool::Select || tool == Tool::Move) && pinAt(event->pos()))
    {
        setTool(Tool::Wire);
        wireClick(event->pos());
        return;
    }

    switch (tool)
    {
    case Tool::Select:
    {
        selectAt(event->pos(), event->modifiers() & Qt::ShiftModifier);
        QGraphicsItem* item = topItemNear(event->pos());
        if (qgraphicsitem_cast<GateItem*>(item))
        {
            pickUp(event->pos());
            dragCarry = true;
        }
        else if (auto* wire = qgraphicsitem_cast<WireItem*>(item))
        {
            if (graphicsScene->selectedItems().size() > 1)
            {
                carrySelected(mapToScene(event->pos()));
                dragCarry = true;
            }
            else
                startWireDrag(wire, mapToScene(event->pos()));
        }
        else
            startBox(mapToScene(event->pos()));
        break;
    }
    case Tool::Wire:
        wireClick(event->pos());
        break;
    case Tool::Move:
        pickUp(event->pos());
        carryPressPoint = event->pos();
        break;
    case Tool::Copy:
        copyAt(event->pos());
        break;
    case Tool::Delete:
        if (topItemNear(event->pos())) deleteAt(event->pos());
        else startBox(mapToScene(event->pos()));
        break;
    case Tool::Place:
        if (ghost)
        {
            const std::string definitionId = placeDefinitionId;
            const QPointF position = ghost->pos();
            removeGhost();
            addGateAt(definitionId, position);
        }
        setTool(Tool::Move);
        break;
    }
}

void Canvas::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF scenePosition = mapToScene(event->pos());

    if (activeResize != NoEdge)
        resizeBoardTo(scenePosition);
    else if (draggedPort)
        movePortTo(scenePosition.y());
    else if (isStateMachine() && (draggedState >= 0 || connectFrom >= 0))
        machineMouseMove(scenePosition);
    else if (panning)
        panTo(event->pos());
    else if (selectionBox)
        updateBox(scenePosition);
    else if (tool == Tool::Wire && drawingWire())
        updatePreview(scenePosition);
    else if (draggingWire)
        moveWireDrag(scenePosition);
    else if (carrying())
    {
        if (!carriedEndsReady)
        {
            if (!carryIsCopy)
            {
                notifyBeforeChange();
                wiresBeforeCarry = project.wires;
                collectReroutedChains();
                collectCarriedWireEnds();
            }
            carriedEndsReady = true;
        }
        applyCarry(clampCarryDelta(snapToGrid(scenePosition - carryPressScene)));
    }
    else if (tool == Tool::Place && ghost)
        moveGhost(scenePosition);
    else
    {
        const int edges = canResizeBoard() ? resizeEdgesAt(event->pos()) : NoEdge;
        if (edges != NoEdge) viewport()->setCursor(cursorFor(edges));
        else if (canResizeBoard() && movablePortAt(event->pos())) viewport()->setCursor(Qt::SizeVerCursor);
        else updateCursor();
        QGraphicsView::mouseMoveEvent(event);
    }
}

void Canvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (simulator && event->button() == Qt::LeftButton)
    {
        simulationRelease();
        return;
    }
    if (activeResize != NoEdge && event->button() == Qt::LeftButton)
        finishBoardResize();
    else if (draggedPort && event->button() == Qt::LeftButton)
        finishPortDrag();
    else if (draggedState >= 0 && event->button() == Qt::LeftButton)
        finishStateDrag();
    else if (panning && event->button() == Qt::RightButton)
    {
        const bool moved = panMoved();
        stopPan();
        if (moved || simulator) return;
        if (isStateMachine())
        {
            if (!showMachineMenu(event->pos())) showMachinePinMenu(event->pos());
            return;
        }
        if (const std::optional<PinType> side = portStripAt(event->pos())) showPortMenu(*side, event->pos());
        else if (tool == Tool::Select) showEditMenu(event->pos());
        else if (topItemNear(event->pos()))
        {
            setTool(Tool::Select);
            showEditMenu(event->pos());
        }
        else setTool(Tool::Select);
    }
    else if (selectionBox && event->button() == Qt::LeftButton)
    {
        finishBox(mapToScene(event->pos()));
        if (tool == Tool::Delete) requestDelete();
    }
    else if (dragCarry && event->button() == Qt::LeftButton)
        drop();
    else if ((tool == Tool::Move || tool == Tool::Copy) && carrying() && event->button() == Qt::LeftButton && draggedSincePress(event->pos()))
        drop();
    else if (draggingWire && event->button() == Qt::LeftButton)
        stopWireDrag();
    else if (tool == Tool::Select)
        QGraphicsView::mouseReleaseEvent(event);
}

void Canvas::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (simulator)
    {
        if (event->button() == Qt::LeftButton) simulationPress(event->pos());
        return;
    }
    if (event->button() == Qt::LeftButton && !drawingWire() && editSignalAt(event->pos())) return;
    if (isStateMachine() && event->button() == Qt::LeftButton && connectFrom < 0 && editMachineItemAt(event->pos())) return;
    if (event->button() == Qt::LeftButton && !drawingWire() && openModuleAt(event->pos())) return;
    if (event->button() == Qt::LeftButton && !drawingWire() && !pinAt(event->pos()))
        if (PortItem* port = movablePortAt(event->pos()))
        {
            finishPortDrag();
            renamePort(port);
            return;
        }

    if (tool == Tool::Wire && event->button() == Qt::LeftButton && drawingWire())
    {
        addWirePoint(connectionPointAt(event->pos()));
        finishWire();
    }
    else if (tool == Tool::Select)
    {
        QGraphicsView::mouseDoubleClickEvent(event);
    }
}

void Canvas::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
        setTool(Tool::Select);
    else if (event->key() == Qt::Key_Backspace && leaveRequested)
    {
        cancelCurrentAction();
        leaveRequested();
    }
    else
        QGraphicsView::keyPressEvent(event);
}

void Canvas::resizeEvent(QResizeEvent* event)
{
    const QSize oldSize = event->oldSize();
    const bool hadSize = oldSize.isValid() && !oldSize.isEmpty();
    const QPointF center = hadSize ? mapToScene(QPoint(oldSize.width() / 2, oldSize.height() / 2))
                                   : QPointF(boardWidth() / 2, boardHeight() / 2);
    QGraphicsView::resizeEvent(event);
    applyZoom();
    centerOn(center);
}

void Canvas::showEvent(QShowEvent* event)
{
    QGraphicsView::showEvent(event);
    if (viewCentered) return;
    viewCentered = true;
    resetZoom();
}

void Canvas::wheelEvent(QWheelEvent* event)
{
    const double factor = event->angleDelta().y() > 0 ? Zoom::Step : 1.0 / Zoom::Step;
    zoomAt(event->position().toPoint(), factor);
}

void Canvas::applyZoom()
{
    const double fitScale = std::min(viewport()->width() / boardWidth(), viewport()->height() / boardHeight());
    setTransform(QTransform::fromScale(fitScale * zoomLevel, fitScale * zoomLevel));
}

void Canvas::zoomAt(const QPoint& viewPosition, double factor)
{
    const QPointF anchor = mapToScene(viewPosition);
    zoomLevel = std::clamp(zoomLevel * factor, Zoom::Min, Zoom::Max);
    applyZoom();
    const QPointF moved = mapToScene(viewPosition);
    const QPointF center = mapToScene(viewport()->rect().center());
    centerOn(center + anchor - moved);
}

void Canvas::zoomIn()
{
    zoomAt(viewport()->rect().center(), Zoom::Step);
}

void Canvas::zoomOut()
{
    zoomAt(viewport()->rect().center(), 1.0 / Zoom::Step);
}

void Canvas::resetZoom()
{
    zoomLevel = 1.0;
    applyZoom();
    centerOn(QPointF(boardWidth() / 2, boardHeight() / 2));
}

void Canvas::selectAll()
{
    cancelCurrentAction();
    for (GateItem* gate : gates) gate->setSelected(true);
    for (WireItem* wire : wires) wire->setSelected(true);
    for (StateItem* state : stateItems) state->setSelected(true);
    for (TransitionItem* transition : transitionItems) transition->setSelected(true);
}

void Canvas::addZoomShortcuts()
{
    addViewShortcut({ QKeySequence::ZoomIn, QKeySequence("Ctrl+=") }, [this]() { zoomIn(); });
    addViewShortcut({ QKeySequence::ZoomOut }, [this]() { zoomOut(); });
    addViewShortcut({ QKeySequence("Ctrl+0") }, [this]() { resetZoom(); });
}

void Canvas::addViewShortcut(const QList<QKeySequence>& shortcuts, std::function<void()> handler)
{
    auto* action = new QAction(this);
    action->setShortcuts(shortcuts);
    action->setShortcutContext(Qt::WindowShortcut);
    connect(action, &QAction::triggered, this, std::move(handler));
    addAction(action);
}

void Canvas::startPan(const QPoint& viewPosition)
{
    panning = true;
    panLast = viewPosition;
    panStart = viewPosition;
    viewport()->setCursor(Qt::ClosedHandCursor);
}

void Canvas::panTo(const QPoint& viewPosition)
{
    const QPoint delta = viewPosition - panLast;
    panLast = viewPosition;
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
    verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
}

void Canvas::stopPan()
{
    panning = false;
    updateCursor();
}

bool Canvas::panMoved() const
{
    return (panLast - panStart).manhattanLength() > QApplication::startDragDistance();
}

void Canvas::drawBackground(QPainter* painter, const QRectF& rect)
{
    const QRectF board(0, 0, boardWidth(), boardHeight());
    QPainterPath boardShape;
    boardShape.addRoundedRect(board, Board::CornerRadius, Board::CornerRadius);
    painter->fillRect(rect, outsideColour);
    painter->save();
    painter->setClipPath(boardShape);
    painter->fillRect(board, boardColour);

    painter->setPen(QPen(gridColour, 1.5, Qt::SolidLine, Qt::RoundCap));
    const QRectF area = rect.intersected(board);
    const double left = std::floor(area.left() / Board::Grid) * Board::Grid;
    const double top = std::floor(area.top() / Board::Grid) * Board::Grid;
    QVector<QPointF> dots;
    for (double x = left; x <= area.right(); x += Board::Grid)
        for (double y = top; y <= area.bottom(); y += Board::Grid)
            dots.append(QPointF(x, y));
    painter->drawPoints(dots.data(), static_cast<int>(dots.size()));

    const QColor stripColour = project.isModuleLike() ? moduleStripColour : projectStripColour;
    if (!isStateMachine() && !project.isSimulation())
    {
        painter->fillRect(QRectF(0, 0, Board::PortZone, boardHeight()), stripColour);
        painter->fillRect(QRectF(boardWidth() - Board::PortZone, 0, Board::PortZone, boardHeight()), stripColour);
    }
    painter->restore();
}

PinItem* Canvas::nearestPinWithin(const QPointF& scenePosition, double distance) const
{
    const QRectF area(scenePosition.x() - distance, scenePosition.y() - distance, 2 * distance, 2 * distance);
    PinItem* nearest = nullptr;
    double nearestDistance = distance;
    for (QGraphicsItem* item : graphicsScene->items(area))
        if (auto* pin = qgraphicsitem_cast<PinItem*>(item))
        {
            const double pinDistance = QLineF(pin->scenePos(), scenePosition).length();
            if (pinDistance <= nearestDistance)
            {
                nearest = pin;
                nearestDistance = pinDistance;
            }
        }
    return nearest;
}

QPointF Canvas::snapPoint(const QPointF& scenePosition) const
{
    if (PinItem* pin = nearestPinWithin(scenePosition, Board::PinSnapDistance)) return pin->scenePos();
    return constrainWirePoint(scenePosition);
}

bool Canvas::pinSitsAt(const QPointF& scenePosition) const
{
    for (QGraphicsItem* item : graphicsScene->items(scenePosition))
        if (auto* pin = qgraphicsitem_cast<PinItem*>(item))
            if (samePosition(toPoint(pin->scenePos()), toPoint(scenePosition))) return true;
    return false;
}

int Canvas::wiresTouching(const QPointF& scenePosition) const
{
    int count = 0;
    for (const Wire& wire : project.wires)
        if (wire.contains(toPoint(scenePosition))) ++count;
    return count;
}

bool Canvas::wireMiddleAt(const QPointF& scenePosition) const
{
    const Point point = toPoint(scenePosition);
    for (const Wire& wire : project.wires)
        if (wire.contains(point) && !wire.endsAt(point)) return true;
    return false;
}

QPointF Canvas::connectionPointAt(const QPoint& viewPosition) const
{
    return snapPoint(mapToScene(viewPosition));
}

bool Canvas::isConnectionPoint(const QPointF& scenePosition) const
{
    return pinSitsAt(scenePosition) || wiresTouching(scenePosition) > 0;
}

bool Canvas::drawingWire() const
{
    return !wirePoints.empty();
}

void Canvas::wireClick(const QPoint& viewPosition)
{
    const QPointF point = connectionPointAt(viewPosition);
    if (!drawingWire())
    {
        startWire(point);
        return;
    }

    addWirePoint(point);
    if (wirePoints.size() > 1 && isConnectionPoint(point)) finishWire();
    else updatePreview(mapToScene(viewPosition));
}

void Canvas::startWire(const QPointF& point)
{
    wirePoints = { point };
    previewPath = graphicsScene->addPath(QPainterPath(), WireItem::wirePen());
    previewPath->setZValue(5);
    updatePreview(point);
}

void Canvas::addWirePoint(const QPointF& point)
{
    if (wirePoints.back() != point) wirePoints.push_back(point);
}

void Canvas::finishWire()
{
    const std::vector<QPointF> points = wireRoute(wirePoints);
    if (points.size() > 1) notifyBeforeChange();
    for (size_t i = 1; i < points.size(); ++i)
        if (points[i - 1] != points[i]) createWire(points[i - 1], points[i]);
    cancelWire();
}

std::vector<QPointF> Canvas::wireRoute(const std::vector<QPointF>& points) const
{
    if (points.size() == 2 && pinSitsAt(points[0]) && pinSitsAt(points[1])) return pinToPinRoute(points[0], points[1]);
    return withCorners(points);
}

namespace
{
std::optional<Direction> toDirection(int exit)
{
    if (exit < 0 || exit >= DirectionCount) return std::nullopt;
    return static_cast<Direction>(exit);
}
}

std::vector<QPointF> Canvas::pinToPinRoute(const QPointF& start, const QPointF& end) const
{
    return routeBetween(start, exitDirectionAt(start), end, exitDirectionAt(end));
}

std::vector<QPointF> Canvas::routeBetween(const QPointF& start, int startExit, const QPointF& end, int endExit) const
{
    RouteRequest request{ start, toDirection(startExit), end, toDirection(endExit),
                         gateRects(), wiresNotConnectedTo(start, end), pinPositions(), boardWidth(), boardHeight() };
    const std::vector<QPointF> route = GridRouter(request).route();
    return route.empty() ? zRoute(start, end) : route;
}

PinItem* Canvas::pinItemAt(const QPointF& scenePosition) const
{
    for (QGraphicsItem* item : graphicsScene->items(scenePosition))
        if (auto* pin = qgraphicsitem_cast<PinItem*>(item)) return pin;
    return nullptr;
}

int Canvas::exitDirectionAt(const QPointF& pinPosition) const
{
    const PinItem* pin = pinItemAt(pinPosition);
    if (!pin) return anyExit;
    if (qgraphicsitem_cast<GateItem*>(pin->parentItem())) return pin->pos().x() <= 0.0 ? Left : Right;
    return pinPosition.x() < boardWidth() / 2 ? Right : Left;
}

std::vector<QRectF> Canvas::gateRects() const
{
    std::vector<QRectF> rects;
    for (const GateItem* gate : gates)
        rects.push_back(gate->mapRectToScene(gate->rect()));
    return rects;
}

std::vector<Wire> Canvas::wiresNotConnectedTo(const QPointF& start, const QPointF& end) const
{
    const std::vector<Wire>& all = project.wires;
    std::vector<bool> connected(all.size(), false);
    std::vector<size_t> pending;
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].endsAt(toPoint(start)) || all[i].endsAt(toPoint(end)))
        {
            connected[i] = true;
            pending.push_back(i);
        }

    while (!pending.empty())
    {
        const size_t current = pending.back();
        pending.pop_back();
        for (size_t other = 0; other < all.size(); ++other)
            if (!connected[other] && all[current].connectsTo(all[other]))
            {
                connected[other] = true;
                pending.push_back(other);
            }
    }

    std::vector<Wire> unconnected;
    for (size_t i = 0; i < all.size(); ++i)
        if (!connected[i]) unconnected.push_back(all[i]);
    return unconnected;
}

std::vector<QPointF> Canvas::pinPositions() const
{
    std::vector<QPointF> positions;
    for (QGraphicsItem* item : graphicsScene->items())
        if (auto* pin = qgraphicsitem_cast<PinItem*>(item))
            positions.push_back(pin->scenePos());
    return positions;
}

void Canvas::createWire(const QPointF& start, const QPointF& end)
{
    project.addWire(toPoint(start), toPoint(end));
    auto* wire = new WireItem(static_cast<int>(wires.size()), start, end, project);
    graphicsScene->addItem(wire);
    wires.push_back(wire);
}

void Canvas::updatePreview(const QPointF& cursor)
{
    if (!previewPath) return;
    std::vector<QPointF> points = wirePoints;
    points.push_back(snapPoint(cursor));
    previewPath->setPath(routePath(wireRoute(points)));
}

void Canvas::cancelWire()
{
    delete previewPath;
    previewPath = nullptr;
    wirePoints.clear();
}

void Canvas::drawForeground(QPainter* painter, const QRectF&)
{
    drawJunctions(painter);
    drawDanglingEnds(painter);
}

void Canvas::drawJunctions(QPainter* painter) const
{
    painter->setPen(Qt::NoPen);
    painter->setBrush(markColour);
    for (const WireItem* wire : wires)
        for (const QPointF& end : { wire->startPoint(), wire->endPoint() })
            if (wiresTouching(end) >= 3 || wireMiddleAt(end))
                painter->drawEllipse(end, junctionRadius, junctionRadius);
}

void Canvas::drawDanglingEnds(QPainter* painter) const
{
    painter->setPen(QPen(markColour, 1.5));
    painter->setBrush(Qt::NoBrush);
    for (const WireItem* wire : wires)
        for (const QPointF& end : { wire->startPoint(), wire->endPoint() })
            if (wiresTouching(end) == 1 && !pinSitsAt(end))
                painter->drawRect(QRectF(end.x() - danglingSize / 2, end.y() - danglingSize / 2,
                                         danglingSize, danglingSize));
}

void Canvas::pickUp(const QPoint& viewPosition)
{
    auto* gate = qgraphicsitem_cast<GateItem*>(topItemNear(viewPosition));
    if (!gate) return;
    if (gate->isSelected()) carrySelected(mapToScene(viewPosition));
    else startCarry({ gate }, {}, mapToScene(viewPosition));
}

void Canvas::startCarry(const std::vector<GateItem*>& gateItems, const std::vector<WireItem*>& wireItems, const QPointF& scenePosition)
{
    carriedGates.clear();
    carriedWires.clear();
    for (GateItem* gate : gateItems) carriedGates.push_back({ gate, gate->pos() });
    for (WireItem* wire : wireItems) carriedWires.push_back({ wire, wire->startPoint(), wire->endPoint() });
    carryPressScene = scenePosition;
    carriedEndsReady = false;
    updateCursor();
}

void Canvas::carrySelected(const QPointF& scenePosition)
{
    std::vector<GateItem*> selectedGates;
    std::vector<WireItem*> selectedWires;
    for (GateItem* gate : gates)
        if (gate->isSelected()) selectedGates.push_back(gate);
    for (WireItem* wire : wires)
        if (wire->isSelected()) selectedWires.push_back(wire);
    startCarry(selectedGates, selectedWires, scenePosition);
}

void Canvas::carrySelection(const QPointF& anchor)
{
    carrySelected(anchor);
    carryIsCopy = true;
    dragCarry = false;
    carriedEndsReady = true;
    applyCarry(clampCarryDelta(snapToGrid(pastePosition() - anchor)));
}

bool Canvas::carrying() const
{
    return !carriedGates.empty() || !carriedWires.empty();
}

std::vector<QPointF> Canvas::movingPoints() const
{
    std::vector<QPointF> points;
    for (const CarriedGate& carriedGate : carriedGates)
        for (QGraphicsItem* child : carriedGate.gate->childItems())
            if (auto* pin = qgraphicsitem_cast<PinItem*>(child)) points.push_back(pin->scenePos());
    for (const CarriedWire& carriedWire : carriedWires)
    {
        points.push_back(carriedWire.wire->startPoint());
        points.push_back(carriedWire.wire->endPoint());
    }
    return points;
}

bool Canvas::isMovingPoint(const QPointF& scenePosition) const
{
    const std::vector<QPointF> points = movingPoints();
    return std::find(points.begin(), points.end(), scenePosition) != points.end();
}

bool Canvas::isCarriedWire(const WireItem* wire) const
{
    for (const CarriedWire& carriedWire : carriedWires)
        if (carriedWire.wire == wire) return true;
    return false;
}

void Canvas::collectCarriedWireEnds()
{
    carriedWireEnds.clear();
    std::vector<DraggedWireEnd> attached;
    std::vector<const WireItem*> handled;
    for (const QPointF& point : movingPoints())
        for (const DraggedWireEnd& end : endsAt(point, nullptr))
        {
            if (isCarriedWire(end.wire) || isReroutedWire(end.wire)) continue;
            if (std::find(handled.begin(), handled.end(), end.wire) != handled.end()) continue;
            attached.push_back(end);
            handled.push_back(end.wire);
        }

    for (const DraggedWireEnd& end : attached)
        carriedWireEnds.push_back(makeCarriedWireEnd(end.wire, end.atStart, end.origin));
}

Canvas::CarriedWireEnd Canvas::makeCarriedWireEnd(WireItem* wire, bool atStart, const QPointF& movingPoint)
{
    const QPointF otherEnd = atStart ? wire->endPoint() : wire->startPoint();
    if (movingPoint == otherEnd || isMovingPoint(otherEnd))
        return { wire, atStart, movingPoint, otherEnd, QPointF(1, 1), {} };

    const QPointF follow = isHorizontal(wire) ? QPointF(0, 1) : QPointF(1, 0);
    CarriedWireEnd end{ wire, atStart, movingPoint, otherEnd, follow, {} };

    if (pinSitsAt(otherEnd))
    {
        const QPointF middle = middleOf(movingPoint, otherEnd);
        if (middle != movingPoint && middle != otherEnd)
        {
            setWireEnd(wire, !atStart, middle);
            createWire(middle, otherEnd);
            end.otherOrigin = middle;
            end.neighbours.push_back(jointAt(middle));
            return end;
        }
    }

    if (canStretchAt(otherEnd, wire)) end.neighbours = endsAt(otherEnd, wire);
    else end.neighbours.push_back(jointAt(otherEnd));
    return end;
}

double clampToGridStep(double value, double low, double high)
{
    if (low > high) return 0.0;
    double clamped = qRound(std::clamp(value, low, high) / Board::Grid) * Board::Grid;
    if (clamped > high) clamped -= Board::Grid;
    if (clamped < low) clamped += Board::Grid;
    return clamped;
}

QPointF Canvas::clampCarryDelta(const QPointF& delta) const
{
    double lowX = -boardWidth(), highX = boardWidth(), lowY = -boardHeight(), highY = boardHeight();
    for (const CarriedGate& carriedGate : carriedGates)
    {
        const QSizeF size = carriedGate.gate->rect().size();
        lowX = std::max(lowX, Board::PortZone + Board::GateMargin - carriedGate.origin.x());
        highX = std::min(highX, boardWidth() - Board::PortZone - Board::GateMargin - size.width() - carriedGate.origin.x());
        lowY = std::max(lowY, Board::Grid - carriedGate.origin.y());
        highY = std::min(highY, boardHeight() - Board::Grid - size.height() - carriedGate.origin.y());
    }
    for (const CarriedWire& carriedWire : carriedWires)
        for (const QPointF& point : { carriedWire.startOrigin, carriedWire.endOrigin })
        {
            lowX = std::max(lowX, Board::PortZone - point.x());
            highX = std::min(highX, boardWidth() - Board::PortZone - point.x());
            lowY = std::max(lowY, -point.y());
            highY = std::min(highY, boardHeight() - point.y());
        }
    return QPointF(clampToGridStep(delta.x(), lowX, highX), clampToGridStep(delta.y(), lowY, highY));
}

void Canvas::applyCarry(const QPointF& delta)
{
    for (const CarriedGate& carriedGate : carriedGates)
        carriedGate.gate->setPos(carriedGate.origin + delta);
    for (const CarriedWire& carriedWire : carriedWires)
        carriedWire.wire->setEnds(carriedWire.startOrigin + delta, carriedWire.endOrigin + delta);

    for (const CarriedWireEnd& end : carriedWireEnds)
    {
        const QPointF moving = end.movingOrigin + delta;
        const QPointF other = end.otherOrigin + QPointF(delta.x() * end.otherFollow.x(), delta.y() * end.otherFollow.y());
        if (end.atStart) end.wire->setEnds(moving, other);
        else end.wire->setEnds(other, moving);

        for (const DraggedWireEnd& neighbour : end.neighbours)
            setWireEnd(neighbour.wire, neighbour.atStart, other);
    }
    rerouteChains();
    graphicsScene->update();
}

bool Canvas::isReroutedWire(const WireItem* wire) const
{
    for (const ReroutedChain& chain : reroutedChains)
        if (std::find(chain.wires.begin(), chain.wires.end(), wire) != chain.wires.end()) return true;
    return false;
}

std::vector<WireItem*> Canvas::wiresEndingAt(const QPointF& point) const
{
    std::vector<WireItem*> found;
    for (WireItem* wire : wires)
        if (!isReroutedWire(wire) && (wire->startPoint() == point || wire->endPoint() == point))
            found.push_back(wire);
    return found;
}

Canvas::ReroutedChain Canvas::traceChain(PinItem* movingPin, WireItem* firstWire) const
{
    ReroutedChain chain{ movingPin, nullptr, {}, { firstWire } };
    QPointF point = movingPin->scenePos();
    WireItem* current = firstWire;
    while (true)
    {
        const QPointF next = current->startPoint() == point ? current->endPoint() : current->startPoint();
        chain.farPoint = next;
        if (PinItem* pin = pinItemAt(next); pin && next == pin->scenePos())
        {
            chain.farPin = pin;
            return chain;
        }

        std::vector<WireItem*> continuing;
        for (WireItem* wire : wiresEndingAt(next))
            if (std::find(chain.wires.begin(), chain.wires.end(), wire) == chain.wires.end())
                continuing.push_back(wire);
        if (continuing.size() != 1 || wireMiddleAt(next)) return chain;

        point = next;
        current = continuing.front();
        chain.wires.push_back(current);
    }
}

void Canvas::collectReroutedChains()
{
    reroutedChains.clear();
    if (!carriedWires.empty()) return;

    for (const CarriedGate& carriedGate : carriedGates)
        for (QGraphicsItem* child : carriedGate.gate->childItems())
            if (auto* pin = qgraphicsitem_cast<PinItem*>(child))
                for (WireItem* wire : wiresEndingAt(pin->scenePos()))
                    reroutedChains.push_back(traceChain(pin, wire));
}

void Canvas::rerouteChains()
{
    if (reroutedChains.empty()) return;

    for (ReroutedChain& chain : reroutedChains)
    {
        for (WireItem* wire : chain.wires) deleteWire(wire);
        chain.wires.clear();
    }

    for (ReroutedChain& chain : reroutedChains)
    {
        const QPointF start = chain.movingPin->scenePos();
        const QPointF end = chain.farPin ? chain.farPin->scenePos() : chain.farPoint;
        const std::vector<QPointF> route = routeBetween(start, exitDirectionAt(start), end, exitDirectionAt(end));
        for (size_t i = 1; i < route.size(); ++i)
        {
            if (route[i - 1] == route[i]) continue;
            createWire(route[i - 1], route[i]);
            chain.wires.push_back(wires.back());
        }
    }
}

WireItem* Canvas::wireAt(const QPoint& viewPosition) const
{
    return qgraphicsitem_cast<WireItem*>(topItemNear(viewPosition));
}

void Canvas::startWireDrag(WireItem* wire, const QPointF& scenePosition)
{
    if (wire->startPoint() == wire->endPoint()) return;
    draggingWire = wire;
    wireDragStart = scenePosition;
    draggedWireEnds.clear();
}

void Canvas::buildWireDragEnds()
{
    notifyBeforeChange();
    for (bool atStart : { true, false })
    {
        const QPointF point = atStart ? draggingWire->startPoint() : draggingWire->endPoint();
        addDraggedEnd(draggingWire, atStart);
        if (canStretchAt(point, draggingWire))
        {
            const std::vector<DraggedWireEnd> neighbours = endsAt(point, draggingWire);
            draggedWireEnds.insert(draggedWireEnds.end(), neighbours.begin(), neighbours.end());
        }
        else
            draggedWireEnds.push_back(jointAt(point));
    }
}

void Canvas::addDraggedEnd(WireItem* wire, bool atStart)
{
    draggedWireEnds.push_back({ wire, atStart, atStart ? wire->startPoint() : wire->endPoint() });
}

void Canvas::moveWireDrag(const QPointF& scenePosition)
{
    if (draggedWireEnds.empty()) buildWireDragEnds();
    const QPointF snapped = snapToGrid(scenePosition - wireDragStart);
    const QPointF offset = isHorizontal(draggingWire) ? QPointF(0, snapped.y()) : QPointF(snapped.x(), 0);
    for (const DraggedWireEnd& end : draggedWireEnds)
        setWireEnd(end.wire, end.atStart, clampWirePoint(end.origin + offset));
    graphicsScene->update();
}

void Canvas::stopWireDrag()
{
    draggingWire = nullptr;
    draggedWireEnds.clear();
    removeJoints();
}

void Canvas::cancelWireDrag()
{
    const bool changed = !draggedWireEnds.empty();
    for (const DraggedWireEnd& end : draggedWireEnds)
        setWireEnd(end.wire, end.atStart, end.origin);
    stopWireDrag();
    if (changed) notifyChangeCancelled();
}

PinItem* Canvas::pinAt(const QPoint& viewPosition) const
{
    for (QGraphicsItem* item : items(viewPosition))
        if (auto* pin = qgraphicsitem_cast<PinItem*>(item)) return pin;
    return nullptr;
}

QPointF Canvas::clampWirePoint(const QPointF& point) const
{
    return QPointF(std::clamp(point.x(), Board::PortZone, boardWidth() - Board::PortZone),
                   std::clamp(point.y(), 0.0, boardHeight()));
}

QPointF Canvas::middleOf(const QPointF& start, const QPointF& end)
{
    const QPointF middle = snapToGrid((start + end) / 2);
    return start.y() == end.y() ? QPointF(middle.x(), start.y()) : QPointF(start.x(), middle.y());
}

void Canvas::setWireEnd(WireItem* wire, bool atStart, const QPointF& point)
{
    if (atStart) wire->setStartPoint(point);
    else wire->setEndPoint(point);
}

bool Canvas::canStretchAt(const QPointF& point, const WireItem* wire) const
{
    if (pinSitsAt(point) || wireMiddleAt(point)) return false;
    for (const DraggedWireEnd& end : endsAt(point, wire))
        if (!arePerpendicular(end.wire, wire)) return false;
    return true;
}

std::vector<Canvas::DraggedWireEnd> Canvas::endsAt(const QPointF& point, const WireItem* exclude) const
{
    std::vector<DraggedWireEnd> found;
    for (WireItem* wire : wires)
    {
        if (wire == exclude) continue;
        if (wire->startPoint() == point) found.push_back({ wire, true, point });
        if (wire->endPoint() == point) found.push_back({ wire, false, point });
    }
    return found;
}

Canvas::DraggedWireEnd Canvas::jointAt(const QPointF& point)
{
    createWire(point, point);
    joints.push_back(wires.back());
    return { wires.back(), true, point };
}

void Canvas::removeJoints()
{
    for (WireItem* joint : joints)
        if (joint->startPoint() == joint->endPoint()) deleteWire(joint);
    joints.clear();
}

void Canvas::drop()
{
    reroutedChains.clear();
    carriedGates.clear();
    carriedWires.clear();
    dragCarry = false;
    carryIsCopy = false;
    carriedEndsReady = false;
    carriedWireEnds.clear();
    removeJoints();
    updateCursor();
}

bool Canvas::draggedSincePress(const QPoint& viewPosition) const
{
    return (viewPosition - carryPressPoint).manhattanLength() > QApplication::startDragDistance();
}

void Canvas::cancelCarry()
{
    const bool changed = carrying() && (carriedEndsReady || carryIsCopy);
    const bool rerouted = !reroutedChains.empty();
    if (rerouted) project.wires = wiresBeforeCarry;
    reroutedChains.clear();
    if (carrying()) applyCarry(QPointF(0, 0));
    if (carryIsCopy)
    {
        for (const CarriedWire& carriedWire : carriedWires) deleteWire(carriedWire.wire);
        for (const CarriedGate& carriedGate : carriedGates) deleteGate(carriedGate.gate);
    }
    carriedGates.clear();
    carriedWires.clear();
    dragCarry = false;
    carryIsCopy = false;
    carriedEndsReady = false;
    carriedWireEnds.clear();
    removeJoints();
    if (rerouted) rebuild();
    if (changed) notifyChangeCancelled();
}

void Canvas::createGhost(const std::string& definitionId)
{
    const Definition* definition = project.findDefinition(definitionId);
    if (!definition) return;

    auto* preview = new GateSymbolItem(*definition, GateSymbolItem::PinStyle::PreviewOnly);
    attachPeripheral(preview, definitionId);
    ghost = preview;
    ghost->setZValue(10);
    graphicsScene->addItem(ghost);

    moveGhost(mapToScene(viewport()->mapFromGlobal(QCursor::pos())));
}

void Canvas::moveGhost(const QPointF& scenePosition)
{
    const QSizeF size = ghost->rect().size();
    ghost->setPos(constrainGatePosition(scenePosition - QPointF(size.width() / 2, size.height() / 2), size, project));
}

void Canvas::removeGhost()
{
    delete ghost;
    ghost = nullptr;
}

void Canvas::addGateAt(const std::string& definitionId, const QPointF& position)
{
    notifyBeforeChange();
    Instance* instance = project.place(definitionId, { position.x(), position.y() });
    if (!instance || !instance->definition) return;

    auto* gate = new GateItem(static_cast<int>(gates.size()), *instance->definition, project);
    attachPeripheral(gate, definitionId);
    gate->setPos(position);
    graphicsScene->addItem(gate);
    gates.push_back(gate);
}

void Canvas::deleteAt(const QPoint& viewPosition)
{
    QGraphicsItem* item = topItemNear(viewPosition);
    if (!item) return;
    graphicsScene->clearSelection();
    item->setSelected(true);
    requestDelete();
}

void Canvas::deleteWire(WireItem* wire)
{
    const int index = wire->index();
    project.wires.erase(project.wires.begin() + index);
    wires.erase(wires.begin() + index);
    for (int i = index; i < static_cast<int>(wires.size()); ++i)
        wires[i]->setIndex(i);

    delete wire;
}

void Canvas::deleteGate(GateItem* gate)
{
    const int index = gate->index();
    project.instances.erase(project.instances.begin() + index);
    gates.erase(gates.begin() + index);
    for (int i = index; i < static_cast<int>(gates.size()); ++i)
        gates[i]->setIndex(i);

    delete gate;
}

void Canvas::onBeforeChange(EditCallback callback)
{
    beforeChange = std::move(callback);
}

void Canvas::onChangeCancelled(EditCallback callback)
{
    changeCancelled = std::move(callback);
}

void Canvas::onDeleteRequested(EditCallback callback)
{
    deleteRequested = std::move(callback);
}

void Canvas::onDuplicateRequested(DuplicateCallback callback)
{
    duplicateRequested = std::move(callback);
}

void Canvas::setEditActions(const QList<QAction*>& actions)
{
    editActions = actions;
}

void Canvas::notifyBeforeChange()
{
    if (beforeChange) beforeChange();
}

void Canvas::notifyChangeCancelled()
{
    if (changeCancelled) changeCancelled();
}

void Canvas::cancelCurrentAction()
{
    cancelAction();
}

void Canvas::onProjectReplaced(EditCallback callback)
{
    projectReplacedCallback = std::move(callback);
}

void Canvas::projectReplaced()
{
    rebuild();
    resetZoom();
    if (projectReplacedCallback) projectReplacedCallback();
}

void Canvas::rebuild()
{
    cancelAction();
    rebuildPorts();
    const std::vector<GateItem*> oldGates = std::move(gates);
    const std::vector<WireItem*> oldWires = std::move(wires);
    gates.clear();
    wires.clear();
    joints.clear();
    for (GateItem* gate : oldGates) delete gate;
    for (WireItem* wire : oldWires) delete wire;

    for (int i = 0; i < static_cast<int>(project.instances.size()); ++i)
    {
        const Instance& instance = project.instances[i];
        auto* gate = new GateItem(i, *instance.definition, project);
        attachPeripheral(gate, instance.definitionId);
        gate->setPos(instance.position.x, instance.position.y);
        graphicsScene->addItem(gate);
        gates.push_back(gate);
    }
    for (int i = 0; i < static_cast<int>(project.wires.size()); ++i)
    {
        const Wire& wire = project.wires[i];
        auto* item = new WireItem(i, QPointF(wire.start.x, wire.start.y), QPointF(wire.end.x, wire.end.y), project);
        graphicsScene->addItem(item);
        wires.push_back(item);
    }
    rebuildMachineItems();
    graphicsScene->update();
}

std::vector<int> Canvas::selectedGateIndices() const
{
    std::vector<int> indices;
    for (const GateItem* gate : gates)
        if (gate->isSelected()) indices.push_back(gate->index());
    return indices;
}

std::vector<int> Canvas::selectedWireIndices() const
{
    std::vector<int> indices;
    for (const WireItem* wire : wires)
        if (wire->isSelected()) indices.push_back(wire->index());
    return indices;
}

void Canvas::selectItems(const std::vector<int>& gateIndices, const std::vector<int>& wireIndices)
{
    graphicsScene->clearSelection();
    for (int index : gateIndices) gates[index]->setSelected(true);
    for (int index : wireIndices) wires[index]->setSelected(true);
}

void Canvas::deleteSelection()
{
    std::vector<WireItem*> selectedWires;
    std::vector<GateItem*> selectedGates;
    for (WireItem* wire : wires)
        if (wire->isSelected()) selectedWires.push_back(wire);
    for (GateItem* gate : gates)
        if (gate->isSelected()) selectedGates.push_back(gate);

    for (WireItem* wire : selectedWires) deleteWire(wire);
    for (GateItem* gate : selectedGates) deleteGate(gate);
    graphicsScene->update();
}

int Canvas::placeGateNearCursor(const std::string& definitionId)
{
    const Definition* definition = project.findDefinition(definitionId);
    if (!definition) return -1;

    const QPoint cursor = viewport()->mapFromGlobal(QCursor::pos());
    const QPoint anchor = viewport()->rect().contains(cursor) ? cursor : viewport()->rect().center();
    const QSizeF size(definition->symbol.width, definition->symbol.height);
    const QPointF corner = mapToScene(anchor) - QPointF(size.width() / 2, size.height() / 2);

    cancelCurrentAction();
    addGateAt(definitionId, constrainGatePosition(corner, size, project));
    return static_cast<int>(project.instances.size()) - 1;
}

QPointF Canvas::pastePosition() const
{
    if (contextMenuActive) return contextScenePosition;
    return mapToScene(viewport()->mapFromGlobal(QCursor::pos()));
}

QList<QGraphicsItem*> Canvas::itemsNear(const QPoint& viewPosition) const
{
    const QPoint corner(Board::HitPixels, Board::HitPixels);
    return items(QRect(viewPosition - corner, viewPosition + corner));
}

QGraphicsItem* Canvas::topItemNear(const QPoint& viewPosition) const
{
    for (QGraphicsItem* item : itemsNear(viewPosition))
    {
        if (qgraphicsitem_cast<WireItem*>(item)) return item;
        QGraphicsItem* top = item;
        while (top->parentItem()) top = top->parentItem();
        if (qgraphicsitem_cast<GateItem*>(top)) return top;
    }
    return nullptr;
}

void Canvas::selectAt(const QPoint& viewPosition, bool addToSelection)
{
    QGraphicsItem* item = topItemNear(viewPosition);
    if (item && item->isSelected()) return;
    if (!addToSelection) graphicsScene->clearSelection();
    if (item) item->setSelected(true);
}

void Canvas::startBox(const QPointF& scenePosition)
{
    boxStart = scenePosition;
    selectionBox = new QGraphicsRectItem();
    selectionBox->setZValue(20);
    graphicsScene->addItem(selectionBox);
    updateBox(scenePosition);
}

void Canvas::updateBox(const QPointF& scenePosition)
{
    const bool containedMode = scenePosition.x() >= boxStart.x();
    const QColor colour = containedMode ? QColor(47, 125, 246) : QColor(27, 127, 59);
    selectionBox->setPen(QPen(colour, 0, containedMode ? Qt::SolidLine : Qt::DashLine));
    QColor fill = colour;
    fill.setAlpha(30);
    selectionBox->setBrush(fill);
    selectionBox->setRect(QRectF(boxStart, scenePosition).normalized());
}

void Canvas::finishBox(const QPointF& scenePosition)
{
    const QRectF area = QRectF(boxStart, scenePosition).normalized();
    const Qt::ItemSelectionMode mode = scenePosition.x() >= boxStart.x() ? Qt::ContainsItemShape : Qt::IntersectsItemShape;
    removeBox();
    for (QGraphicsItem* item : graphicsScene->items(area, mode))
        if (qgraphicsitem_cast<GateItem*>(item) || qgraphicsitem_cast<WireItem*>(item)
            || qgraphicsitem_cast<StateItem*>(item) || qgraphicsitem_cast<TransitionItem*>(item))
            item->setSelected(true);
}

void Canvas::removeBox()
{
    delete selectionBox;
    selectionBox = nullptr;
}

void Canvas::requestDelete()
{
    if (deleteRequested) deleteRequested();
}

void Canvas::showEditMenu(const QPoint& viewPosition)
{
    if (editActions.isEmpty()) return;
    selectAt(viewPosition, false);
    QMenu menu(this);
    menu.addActions(editActions);
    if (auto* gate = qgraphicsitem_cast<GateItem*>(topItemNear(viewPosition)))
    {
        addModuleActions(menu, gate->index());
        addSignalAction(menu, gate->index());
    }
    contextScenePosition = mapToScene(viewPosition);
    contextMenuActive = true;
    menu.exec(viewport()->mapToGlobal(viewPosition));
    contextMenuActive = false;
}

void Canvas::copyAt(const QPoint& viewPosition)
{
    auto* gate = qgraphicsitem_cast<GateItem*>(topItemNear(viewPosition));
    if (!gate || !duplicateRequested) return;

    const int copyIndex = duplicateRequested(gate->index());
    startCarry({ gates[copyIndex] }, {}, mapToScene(viewPosition));
    carryIsCopy = true;
    carryPressPoint = viewPosition;
}
bool Canvas::isStateMachine() const
{
    return project.isStateMachine();
}

QStringList Canvas::dataInputNames() const
{
    QStringList names;
    for (const Port& port : project.ports)
        if (port.direction == PinType::Input && !isControlPortName(port.name)) names << QString::fromStdString(port.name);
    return names;
}

QStringList Canvas::outputNames() const
{
    QStringList names;
    for (const Port& port : project.ports)
        if (port.direction == PinType::Output) names << QString::fromStdString(port.name);
    return names;
}

QString Canvas::transitionLabel(const FsmTransition& transition) const
{
    const QStringList inputs = dataInputNames();
    const QStringList outputs = outputNames();

    QStringList terms;
    for (int i = 0; i < inputs.size() && i < static_cast<int>(transition.condition.size()); ++i)
        if (transition.condition[i] != StateMachine::Unset)
            terms << (transition.condition[i] == StateMachine::Low ? "!" : "") + inputs[i];

    QStringList assignments;
    for (int i = 0; i < outputs.size() && i < static_cast<int>(transition.outputs.size()); ++i)
        if (transition.outputs[i] != StateMachine::Unset)
            assignments << outputs[i] + "=" + QChar(transition.outputs[i]);

    const QString condition = terms.isEmpty() ? "always" : terms.join(" & ");
    return assignments.isEmpty() ? condition : condition + " / " + assignments.join(", ");
}

void Canvas::rebuildMachineItems()
{
    for (StateItem* item : stateItems) delete item;
    for (TransitionItem* item : transitionItems) delete item;
    stateItems.clear();
    transitionItems.clear();
    if (!isStateMachine()) return;

    for (int i = 0; i < static_cast<int>(project.machine.transitions.size()); ++i)
    {
        auto* item = new TransitionItem(i, project.machine, transitionLabel(project.machine.transitions[i]));
        graphicsScene->addItem(item);
        transitionItems.push_back(item);
    }
    for (int i = 0; i < static_cast<int>(project.machine.states.size()); ++i)
    {
        auto* item = new StateItem(i, project.machine);
        graphicsScene->addItem(item);
        stateItems.push_back(item);
    }
}

StateItem* Canvas::stateItemAt(const QPoint& viewPosition) const
{
    for (QGraphicsItem* item : items(viewPosition))
        if (auto* state = qgraphicsitem_cast<StateItem*>(item))
            if (state->shape().contains(state->mapFromScene(mapToScene(viewPosition)))) return state;
    return nullptr;
}

TransitionItem* Canvas::transitionItemAt(const QPoint& viewPosition) const
{
    for (QGraphicsItem* item : itemsNear(viewPosition))
        if (auto* transition = qgraphicsitem_cast<TransitionItem*>(item)) return transition;
    return nullptr;
}

QPointF Canvas::constrainStatePosition(const QPointF& scenePosition) const
{
    const QPointF snapped = snapToGrid(scenePosition);
    const double radius = StateMachine::StateRadius;
    const double minX = Board::Grid + radius;
    const double maxX = std::max(minX, boardWidth() - Board::Grid - radius);
    const double minY = Board::Grid + radius;
    const double maxY = std::max(minY, boardHeight() - Board::Grid - radius);
    return { std::clamp(snapped.x(), minX, maxX), std::clamp(snapped.y(), minY, maxY) };
}

void Canvas::machineMousePress(QMouseEvent* event)
{
    const QPointF scenePosition = mapToScene(event->pos());
    StateItem* state = stateItemAt(event->pos());

    switch (tool)
    {
    case Tool::State:
        if (!state) addStateAt(scenePosition);
        return;
    case Tool::Wire:
        if (connectFrom >= 0 && state) finishConnect(state->index());
        else if (state) startConnect(state->index());
        else cancelConnect();
        return;
    case Tool::Delete:
        deleteMachineItemAt(event->pos());
        return;
    case Tool::Copy:
        if (state) duplicateStateAt(state->index());
        return;
    default:
        break;
    }

    const bool adding = event->modifiers() & Qt::ShiftModifier;
    if (state)
    {
        if (!state->isSelected())
        {
            if (!adding) graphicsScene->clearSelection();
            state->setSelected(true);
        }
        startStateDrag(state->index(), scenePosition);
    }
    else if (TransitionItem* transition = transitionItemAt(event->pos()))
    {
        if (!adding) graphicsScene->clearSelection();
        transition->setSelected(true);
    }
    else
    {
        if (!adding) graphicsScene->clearSelection();
        startBox(scenePosition);
    }
}

std::vector<int> Canvas::selectedStateIndices() const
{
    std::vector<int> indices;
    for (StateItem* item : stateItems)
        if (item->isSelected()) indices.push_back(item->index());
    return indices;
}

void Canvas::selectStates(const std::vector<int>& stateIndices)
{
    graphicsScene->clearSelection();
    for (int index : stateIndices)
        if (index >= 0 && index < static_cast<int>(stateItems.size())) stateItems[index]->setSelected(true);
}

void Canvas::duplicateStateAt(int stateIndex)
{
    const StateMachine piece = project.machine.extract({ stateIndex });
    const Point origin = piece.states.front().position;
    const QPointF target = constrainStatePosition(QPointF(origin.x, origin.y) + QPointF(3 * Board::Grid, 3 * Board::Grid));
    std::vector<int> added;
    changeMachine([this, &added, piece, origin, target]() {
        added = project.machine.insert(piece, { target.x() - origin.x, target.y() - origin.y });
        return true;
    });
    selectStates(added);
}

bool Canvas::hasMachineSelection() const
{
    for (StateItem* item : stateItems) if (item->isSelected()) return true;
    for (TransitionItem* item : transitionItems) if (item->isSelected()) return true;
    return false;
}

StateMachine Canvas::copyMachineSelection() const
{
    return project.machine.extract(selectedStateIndices());
}

void Canvas::pasteMachine(const StateMachine& piece)
{
    if (!isStateMachine() || piece.states.empty()) return;

    QPointF center;
    for (const FsmState& state : piece.states) center += QPointF(state.position.x, state.position.y);
    center /= static_cast<double>(piece.states.size());
    const QPointF anchor = viewport()->rect().contains(viewport()->mapFromGlobal(QCursor::pos())) ? pastePosition()
                                                                                                  : mapToScene(viewport()->rect().center());
    const QPointF offset = snapToGrid(anchor - center);

    std::vector<int> added;
    changeMachine([this, &added, &piece, offset]() {
        StateMachine fitted = piece;
        fitted.resizeSignals(project.dataInputCount(), project.portCount(PinType::Output));
        added = project.machine.insert(fitted, { offset.x(), offset.y() });
        for (int index : added)
        {
            Point& position = project.machine.states[index].position;
            const QPointF inside = constrainStatePosition(QPointF(position.x, position.y));
            position = { inside.x(), inside.y() };
        }
        return true;
    });
    selectStates(added);
}

void Canvas::machineMouseMove(const QPointF& scenePosition)
{
    if (draggedState >= 0) moveStateTo(scenePosition);
    else if (connectPreview) updateConnectPreview(scenePosition);
}

void Canvas::updateConnectPreview(const QPointF& scenePosition)
{
    const Point center = project.machine.states[connectFrom].position;
    const QPointF from(center.x, center.y);
    const QLineF line(from, scenePosition);
    if (line.length() < StateMachine::StateRadius)
    {
        connectPreview->setPath(QPainterPath());
        return;
    }

    const QPointF direction = (scenePosition - from) / line.length();
    const QPointF across(-direction.y(), direction.x());
    const QPointF base = scenePosition - direction * 12.0;
    QPainterPath path(from + direction * StateMachine::StateRadius);
    path.lineTo(base);
    path.addPolygon(QPolygonF({ scenePosition, base + across * 7.0, base - across * 7.0, scenePosition }));
    connectPreview->setPath(path);
}

void Canvas::addStateAt(const QPointF& scenePosition)
{
    const QPointF center = constrainStatePosition(scenePosition);
    changeMachine([this, center]() {
        project.machine.addState({ center.x(), center.y() }, project.portCount(PinType::Output));
        return true;
    });
}

void Canvas::startStateDrag(int stateIndex, const QPointF& scenePosition)
{
    const Point center = project.machine.states[stateIndex].position;
    draggedState = stateIndex;
    stateDragMoved = false;
    stateDragOffset = QPointF(center.x, center.y) - scenePosition;
    draggedGroup = selectedStateIndices();
    draggedGroupOrigins.clear();
    for (int index : draggedGroup) draggedGroupOrigins.push_back(project.machine.states[index].position);
}

void Canvas::moveStateTo(const QPointF& scenePosition)
{
    const Point anchorOrigin = draggedGroupOrigins[std::find(draggedGroup.begin(), draggedGroup.end(), draggedState) - draggedGroup.begin()];
    const QPointF anchorTarget = constrainStatePosition(scenePosition + stateDragOffset);
    const QPointF delta = anchorTarget - QPointF(anchorOrigin.x, anchorOrigin.y);
    const Point current = project.machine.states[draggedState].position;
    if (anchorTarget == QPointF(current.x, current.y)) return;

    if (!stateDragMoved) notifyBeforeChange();
    stateDragMoved = true;
    for (size_t i = 0; i < draggedGroup.size(); ++i)
    {
        const QPointF moved = constrainStatePosition(QPointF(draggedGroupOrigins[i].x, draggedGroupOrigins[i].y) + delta);
        project.machine.states[draggedGroup[i]].position = { moved.x(), moved.y() };
    }
    rebuildMachineItems();
    selectStates(draggedGroup);
}

void Canvas::finishStateDrag()
{
    draggedState = -1;
    stateDragMoved = false;
    draggedGroup.clear();
    draggedGroupOrigins.clear();
}

void Canvas::startConnect(int stateIndex)
{
    cancelConnect();
    connectFrom = stateIndex;
    QPen pen = WireItem::wirePen();
    pen.setWidthF(2.5);
    pen.setJoinStyle(Qt::MiterJoin);
    connectPreview = graphicsScene->addPath(QPainterPath(), pen, pen.color());
    connectPreview->setZValue(3);
}

void Canvas::finishConnect(int stateIndex)
{
    const int from = connectFrom;
    cancelConnect();
    changeMachine([this, from, stateIndex]() {
        project.machine.addTransition(from, stateIndex, project.dataInputCount(), project.portCount(PinType::Output));
        return true;
    });
    editTransition(static_cast<int>(project.machine.transitions.size()) - 1);
}

void Canvas::cancelConnect()
{
    connectFrom = -1;
    delete connectPreview;
    connectPreview = nullptr;
}

bool Canvas::editMachineItemAt(const QPoint& viewPosition)
{
    if (StateItem* state = stateItemAt(viewPosition))
    {
        finishStateDrag();
        editState(state->index());
        return true;
    }
    if (TransitionItem* transition = transitionItemAt(viewPosition))
    {
        editTransition(transition->index());
        return true;
    }
    return false;
}

void Canvas::editState(int stateIndex)
{
    StateMachine& machine = project.machine;
    const std::optional<StateEdit> edited = editStateDialog(this, machine.states[stateIndex], outputNames(),
                                                            machine.startState == stateIndex,
                                                            machine.effectiveDefaultState() == stateIndex);
    if (!edited) return;
    if (edited->name != machine.states[stateIndex].name && machine.isStateNameTaken(edited->name))
    {
        QMessageBox::warning(this, "Name taken", "Another state is already named " + QString::fromStdString(edited->name) + ".");
        return;
    }

    changeMachine([this, stateIndex, edit = *edited]() {
        StateMachine& target = project.machine;
        FsmState& state = target.states[stateIndex];
        state.name = edit.name;
        state.outputs = edit.outputs;
        state.noMatch = edit.noMatch;
        if (edit.isStart) target.startState = stateIndex;
        if (edit.isDefault) target.defaultState = stateIndex;
        else if (target.defaultState == stateIndex) target.defaultState = -1;
        return true;
    });
}

void Canvas::editTransition(int transitionIndex)
{
    const StateMachine& machine = project.machine;
    const FsmTransition& transition = machine.transitions[transitionIndex];
    const QString title = "Arrow " + QString::fromStdString(machine.states[transition.from].name) + " \u2192 "
                          + QString::fromStdString(machine.states[transition.to].name);
    const std::optional<TransitionEdit> edited = editTransitionDialog(this, transition, title, dataInputNames(), outputNames());
    if (!edited) return;

    changeMachine([this, transitionIndex, edit = *edited]() {
        FsmTransition& target = project.machine.transitions[transitionIndex];
        target.condition = edit.condition;
        target.outputs = edit.outputs;
        return true;
    });
}

bool Canvas::showMachineMenu(const QPoint& viewPosition)
{
    StateItem* state = stateItemAt(viewPosition);
    TransitionItem* transition = state ? nullptr : transitionItemAt(viewPosition);
    if (!state && !transition) return false;

    graphicsScene->clearSelection();
    QMenu menu(this);
    QAction* edit = menu.addAction(state ? "Edit State..." : "Edit Arrow...");
    QAction* makeStart = state ? menu.addAction("Set as Start State") : nullptr;
    QAction* makeDefault = state ? menu.addAction("Set as Default State") : nullptr;
    menu.addSeparator();
    QAction* remove = menu.addAction("Delete");

    QAction* chosen = menu.exec(viewport()->mapToGlobal(viewPosition));
    if (!chosen) return true;
    const int index = state ? state->index() : transition->index();
    if (chosen == edit) state ? editState(index) : editTransition(index);
    else if (chosen == makeStart) changeMachine([this, index]() { project.machine.startState = index; return true; });
    else if (chosen == makeDefault) changeMachine([this, index]() { project.machine.defaultState = index; return true; });
    else if (chosen == remove)
        changeMachine([this, index, isState = state != nullptr]() {
            if (isState) project.machine.removeState(index);
            else project.machine.removeTransition(index);
            return true;
        });
    return true;
}

void Canvas::deleteMachineItemAt(const QPoint& viewPosition)
{
    if (StateItem* state = stateItemAt(viewPosition))
    {
        const int index = state->index();
        changeMachine([this, index]() { project.machine.removeState(index); return true; });
    }
    else if (TransitionItem* transition = transitionItemAt(viewPosition))
    {
        const int index = transition->index();
        changeMachine([this, index]() { project.machine.removeTransition(index); return true; });
    }
}

bool Canvas::deleteSelectedMachineItems()
{
    if (!isStateMachine()) return false;
    std::vector<int> states;
    std::vector<int> transitions;
    for (StateItem* item : stateItems) if (item->isSelected()) states.push_back(item->index());
    for (TransitionItem* item : transitionItems) if (item->isSelected()) transitions.push_back(item->index());
    if (states.empty() && transitions.empty()) return true;

    changeMachine([this, states, transitions]() {
        for (auto index = transitions.rbegin(); index != transitions.rend(); ++index) project.machine.removeTransition(*index);
        for (auto index = states.rbegin(); index != states.rend(); ++index) project.machine.removeState(*index);
        return true;
    });
    return true;
}

void Canvas::changeMachine(const std::function<bool()>& change)
{
    notifyBeforeChange();
    if (!change())
    {
        notifyChangeCancelled();
        return;
    }
    rebuildMachineItems();
    graphicsScene->update();
}

double Canvas::sideZone() const
{
    return isStateMachine() ? 0.0 : Board::PortZone;
}

void Canvas::showMachinePinMenu(const QPoint& viewPosition)
{
    graphicsScene->clearSelection();
    contextScenePosition = mapToScene(viewPosition);
    QMenu menu(this);
    QAction* addInput = menu.addAction("Add input pin");
    QAction* addOutput = menu.addAction("Add output pin");
    QAction* removeInput = menu.addAction("Remove last input pin");
    QAction* removeOutput = menu.addAction("Remove last output pin");
    removeInput->setEnabled(project.dataInputCount() > BoardLayout::MinimumPortCount);
    removeOutput->setEnabled(project.portCount(PinType::Output) > BoardLayout::MinimumPortCount);

    QMenu* rename = menu.addMenu("Rename pin");
    for (int i = 0; i < static_cast<int>(project.ports.size()); ++i)
        if (!isControlPortName(project.ports[i].name))
            connect(rename->addAction(QString::fromStdString(project.ports[i].name)), &QAction::triggered, this,
                    [this, i]() { renamePortAt(i); });

    if (!editActions.isEmpty())
    {
        menu.addSeparator();
        menu.addActions(editActions);
    }

    contextMenuActive = true;
    QAction* chosen = menu.exec(viewport()->mapToGlobal(viewPosition));
    contextMenuActive = false;
    if (chosen == addInput) changePorts([this]() { return project.addPort(PinType::Input); });
    else if (chosen == addOutput) changePorts([this]() { return project.addPort(PinType::Output); });
    else if (chosen == removeInput) changePorts([this]() { return project.removePort(PinType::Input); });
    else if (chosen == removeOutput) changePorts([this]() { return project.removePort(PinType::Output); });
}