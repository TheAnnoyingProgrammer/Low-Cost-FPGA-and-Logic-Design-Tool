#include "00_Canvas.h"
#include "01_GateItem.h"
#include "02_WireItem.h"
#include "03_PortItem.h"
#include <QApplication>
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
#include "02_BackEnd/00_ClassStructures/00_Project.h"

namespace
{
const QColor outsideColour(233, 235, 239);
const QColor boardColour(250, 250, 251);
const QColor gridColour(208, 212, 219);
const QColor stripColour(178, 216, 160);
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

std::vector<QPointF> zRoute(const QPointF& start, const QPointF& end)
{
    if (start.y() == end.y()) return { start, end };
    const double middleX = Canvas::snapToGrid(QPointF((start.x() + end.x()) / 2, 0.0)).x();
    return { start, QPointF(middleX, start.y()), QPointF(middleX, end.y()), end };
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
    graphicsScene->setSceneRect(-Board::Width / 2, -Board::Height / 2, Board::Width * 2, Board::Height * 2);
    setScene(graphicsScene);
    setRenderHint(QPainter::Antialiasing);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setMouseTracking(true);
    addPorts();
    updateCursor();
}

QPointF Canvas::snapToGrid(const QPointF& point)
{
    return QPointF(qRound(point.x() / Board::Grid) * Board::Grid,
                   qRound(point.y() / Board::Grid) * Board::Grid);
}

QPointF Canvas::constrainGatePosition(const QPointF& position, const QSizeF& size)
{
    const QPointF snapped = snapToGrid(position);
    const double minX = Board::PortZone + Board::GateMargin;
    const double maxX = Board::Width - Board::PortZone - Board::GateMargin - size.width();
    return QPointF(std::clamp(snapped.x(), minX, maxX),
                   std::clamp(snapped.y(), Board::Grid, Board::Height - Board::Grid - size.height()));
}

QPointF Canvas::constrainWirePoint(const QPointF& point)
{
    const QPointF snapped = snapToGrid(point);
    return QPointF(std::clamp(snapped.x(), Board::PortZone, Board::Width - Board::PortZone),
                   std::clamp(snapped.y(), 0.0, Board::Height));
}

void Canvas::addPorts()
{
    for (int i = 0; i < Board::PortCount; ++i)
    {
        const double y = Board::FirstPortY + Board::PortSpacing * i - Board::PortHeight / 2;

        const QString inputName = QString("X[%1]").arg(i);
        project.ports.push_back({ inputName.toStdString(), PinType::Input, {} });
        auto* input = new PortItem(static_cast<int>(project.ports.size()) - 1, inputName,
                                   PortItem::Direction::Input, project);
        input->setPos(0, y);
        graphicsScene->addItem(input);

        const QString outputName = QString("Y[%1]").arg(i);
        project.ports.push_back({ outputName.toStdString(), PinType::Output, {} });
        auto* output = new PortItem(static_cast<int>(project.ports.size()) - 1, outputName,
                                    PortItem::Direction::Output, project);
        output->setPos(Board::Width - Board::PortZone, y);
        graphicsScene->addItem(output);
    }
}

void Canvas::onToolChanged(ToolChanged callback)
{
    toolChanged = std::move(callback);
}

void Canvas::setTool(Tool newTool, const std::string& definitionId)
{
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

    if (panning)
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
                collectCarriedWireEnds();
            }
            carriedEndsReady = true;
        }
        applyCarry(clampCarryDelta(snapToGrid(scenePosition - carryPressScene)));
    }
    else if (tool == Tool::Place && ghost)
        moveGhost(scenePosition);
    else
        QGraphicsView::mouseMoveEvent(event);
}

void Canvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (panning && event->button() == Qt::RightButton)
    {
        const bool moved = panMoved();
        stopPan();
        if (moved) return;
        if (tool == Tool::Select) showEditMenu(event->pos());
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
    else
        QGraphicsView::keyPressEvent(event);
}

void Canvas::resizeEvent(QResizeEvent* event)
{
    const QPointF center = mapToScene(viewport()->rect().center());
    QGraphicsView::resizeEvent(event);
    applyZoom();
    centerOn(event->oldSize().isValid() ? center : QPointF(Board::Width / 2, Board::Height / 2));
}

void Canvas::wheelEvent(QWheelEvent* event)
{
    const double factor = event->angleDelta().y() > 0 ? Zoom::Step : 1.0 / Zoom::Step;
    zoomAt(event->position().toPoint(), factor);
}

void Canvas::applyZoom()
{
    const double fitScale = std::min(viewport()->width() / Board::Width, viewport()->height() / Board::Height);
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
    const QRectF board(0, 0, Board::Width, Board::Height);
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

    painter->fillRect(QRectF(0, 0, Board::PortZone, Board::Height), stripColour);
    painter->fillRect(QRectF(Board::Width - Board::PortZone, 0, Board::PortZone, Board::Height), stripColour);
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
    previewPath = graphicsScene->addPath(QPainterPath(), QPen(QColor(120, 120, 120), 4, Qt::DashLine));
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
    if (points.size() == 2 && pinSitsAt(points[0]) && pinSitsAt(points[1])) return zRoute(points[0], points[1]);
    return withCorners(points);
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
            if (isCarriedWire(end.wire)) continue;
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
    double lowX = -Board::Width, highX = Board::Width, lowY = -Board::Height, highY = Board::Height;
    for (const CarriedGate& carriedGate : carriedGates)
    {
        const QSizeF size = carriedGate.gate->rect().size();
        lowX = std::max(lowX, Board::PortZone + Board::GateMargin - carriedGate.origin.x());
        highX = std::min(highX, Board::Width - Board::PortZone - Board::GateMargin - size.width() - carriedGate.origin.x());
        lowY = std::max(lowY, Board::Grid - carriedGate.origin.y());
        highY = std::min(highY, Board::Height - Board::Grid - size.height() - carriedGate.origin.y());
    }
    for (const CarriedWire& carriedWire : carriedWires)
        for (const QPointF& point : { carriedWire.startOrigin, carriedWire.endOrigin })
        {
            lowX = std::max(lowX, Board::PortZone - point.x());
            highX = std::min(highX, Board::Width - Board::PortZone - point.x());
            lowY = std::max(lowY, -point.y());
            highY = std::min(highY, Board::Height - point.y());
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
    graphicsScene->update();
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

QPointF Canvas::clampWirePoint(const QPointF& point)
{
    return QPointF(std::clamp(point.x(), Board::PortZone, Board::Width - Board::PortZone),
                   std::clamp(point.y(), 0.0, Board::Height));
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
    if (changed) notifyChangeCancelled();
}

void Canvas::createGhost(const std::string& definitionId)
{
    const Definition* definition = project.findDefinition(definitionId);
    if (!definition) return;

    ghost = new QGraphicsRectItem(0, 0, definition->symbol.width, definition->symbol.height);
    ghost->setBrush(QColor(238, 243, 255));
    ghost->setPen(QPen(QColor(47, 125, 246), 1.5, Qt::DashLine));
    ghost->setOpacity(0.75);
    ghost->setZValue(10);
    auto* label = new QGraphicsSimpleTextItem(QString::fromStdString(definition->name), ghost);
    QFont font = label->font();
    font.setPixelSize(Board::TextSize);
    label->setFont(font);
    const QRectF textBox = label->boundingRect();
    label->setPos((ghost->rect().width() - textBox.width()) / 2, (ghost->rect().height() - textBox.height()) / 2);
    graphicsScene->addItem(ghost);

    moveGhost(mapToScene(viewport()->mapFromGlobal(QCursor::pos())));
}

void Canvas::moveGhost(const QPointF& scenePosition)
{
    const QSizeF size = ghost->rect().size();
    ghost->setPos(constrainGatePosition(scenePosition - QPointF(size.width() / 2, size.height() / 2), size));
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

void Canvas::rebuild()
{
    cancelAction();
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
        if (qgraphicsitem_cast<GateItem*>(item) || qgraphicsitem_cast<WireItem*>(item))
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