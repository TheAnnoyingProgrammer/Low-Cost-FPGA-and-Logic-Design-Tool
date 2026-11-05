#include "00_Canvas.h"
#include "01_GateItem.h"
#include "02_WireItem.h"
#include "03_PortItem.h"
#include <QCursor>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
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
    graphicsScene->setSceneRect(0, 0, Board::Width, Board::Height);
    setScene(graphicsScene);
    setRenderHint(QPainter::Antialiasing);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setMouseTracking(true);   // things follow the mouse without a button held
    addPorts();
    updateCursor();
}

// ---------------------------------------------------------------- helpers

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

// ---------------------------------------------------------------- tools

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
    removeGhost();
}

void Canvas::updateCursor()
{
    Qt::CursorShape shape = Qt::ArrowCursor;
    switch (tool)
    {
    case Tool::Select: shape = Qt::ArrowCursor; break;
    case Tool::Wire:   shape = Qt::CrossCursor; break;
    case Tool::Move:   shape = carried ? Qt::BlankCursor : Qt::SizeAllCursor; break;
    case Tool::Delete: shape = Qt::ForbiddenCursor; break;
    case Tool::Place:  shape = Qt::BlankCursor; break;   // the gate itself is the cursor
    }
    viewport()->setCursor(shape);
}

// ---------------------------------------------------------------- mouse / keys

void Canvas::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton)
    {
        setTool(Tool::Select);   // right-click unselects the tool (and cancels what it was doing)
        return;
    }
    if (event->button() != Qt::LeftButton)
    {
        QGraphicsView::mousePressEvent(event);
        return;
    }

    switch (tool)
    {
    case Tool::Select:
        QGraphicsView::mousePressEvent(event);   // Qt handles click-to-select
        break;
    case Tool::Wire:
        wireClick(event->pos());
        break;
    case Tool::Move:
        if (carried) drop();
        else pickUp(event->pos());
        break;
    case Tool::Delete:
        deleteAt(event->pos());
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

    if (tool == Tool::Wire && drawingWire())
        updatePreview(scenePosition);
    else if (tool == Tool::Move && carried)
    {
        carried->setPos(scenePosition + carryOffset);
        moveCarriedWireEnds();
    }
    else if (tool == Tool::Place && ghost)
        moveGhost(scenePosition);
    else
        QGraphicsView::mouseMoveEvent(event);
}

void Canvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (tool == Tool::Select)
        QGraphicsView::mouseReleaseEvent(event);   // other tools are click-based; releases don't matter
}

void Canvas::mouseDoubleClickEvent(QMouseEvent* event)
{
    // The first click of a double-click already arrived as a normal press.
    if (tool == Tool::Wire && event->button() == Qt::LeftButton && drawingWire())
    {
        addWirePoint(connectionPointAt(event->pos()));
        finishWire();
    }
    else if (tool == Tool::Select)
    {
        QGraphicsView::mouseDoubleClickEvent(event);
    }
    // Other tools ignore the second click so it doesn't act twice.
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
    QGraphicsView::resizeEvent(event);
    fitInView(sceneRect(), Qt::KeepAspectRatio);   // always show the whole board
}

void Canvas::drawBackground(QPainter* painter, const QRectF& rect)
{
    const QRectF board(0, 0, Board::Width, Board::Height);
    painter->fillRect(rect, outsideColour);
    painter->fillRect(board, boardColour);

    // Grid dots
    painter->setPen(QPen(gridColour, 1.5, Qt::SolidLine, Qt::RoundCap));
    const QRectF area = rect.intersected(board);
    const double left = std::floor(area.left() / Board::Grid) * Board::Grid;
    const double top = std::floor(area.top() / Board::Grid) * Board::Grid;
    QVector<QPointF> dots;
    for (double x = left; x <= area.right(); x += Board::Grid)
        for (double y = top; y <= area.bottom(); y += Board::Grid)
            dots.append(QPointF(x, y));
    painter->drawPoints(dots.data(), static_cast<int>(dots.size()));

    // Port strips (no-go zones)
    painter->fillRect(QRectF(0, 0, Board::PortZone, Board::Height), stripColour);
    painter->fillRect(QRectF(Board::Width - Board::PortZone, 0, Board::PortZone, Board::Height), stripColour);
}

// ---------------------------------------------------------------- wire tool

PinItem* Canvas::pinAt(const QPoint& viewPosition) const
{
    for (QGraphicsItem* item : items(viewPosition))
        if (auto* pin = qgraphicsitem_cast<PinItem*>(item)) return pin;
    return nullptr;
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
    if (PinItem* pin = pinAt(viewPosition)) return pin->scenePos();
    return constrainWirePoint(mapToScene(viewPosition));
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
    previewPath = graphicsScene->addPath(QPainterPath(), QPen(QColor(120, 120, 120), 2, Qt::DashLine));
    previewPath->setZValue(5);
    updatePreview(point);
}

void Canvas::addWirePoint(const QPointF& point)
{
    if (wirePoints.back() != point) wirePoints.push_back(point);
}

void Canvas::finishWire()
{
    const std::vector<QPointF> points = withCorners(wirePoints);
    for (size_t i = 1; i < points.size(); ++i)
        if (points[i - 1] != points[i]) createWire(points[i - 1], points[i]);
    cancelWire();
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
    points.push_back(constrainWirePoint(cursor));
    previewPath->setPath(routePath(withCorners(points)));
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

// ---------------------------------------------------------------- move tool

void Canvas::pickUp(const QPoint& viewPosition)
{
    for (QGraphicsItem* item : items(viewPosition))   // topmost first
    {
        QGraphicsItem* top = item;                    // a pin or label means its gate/port
        while (top->parentItem()) top = top->parentItem();

        if (qgraphicsitem_cast<GateItem*>(top) || qgraphicsitem_cast<PortItem*>(top))
        {
            carried = top;
            carryOrigin = top->pos();
            carryOffset = top->pos() - mapToScene(viewPosition);
            collectCarriedWireEnds();
            updateCursor();
            return;
        }
    }
}

void Canvas::collectCarriedWireEnds()
{
    carriedWireEnds.clear();
    for (QGraphicsItem* child : carried->childItems())
        if (auto* pin = qgraphicsitem_cast<PinItem*>(child))
            for (WireItem* wire : wires)
            {
                if (wire->startPoint() == pin->scenePos()) carriedWireEnds.push_back({ wire, true, pin });
                if (wire->endPoint() == pin->scenePos()) carriedWireEnds.push_back({ wire, false, pin });
            }
}

void Canvas::moveCarriedWireEnds()
{
    for (const CarriedWireEnd& end : carriedWireEnds)
    {
        if (end.atStart) end.wire->setStartPoint(end.pin->scenePos());
        else end.wire->setEndPoint(end.pin->scenePos());
    }
}

void Canvas::drop()
{
    carried = nullptr;
    carriedWireEnds.clear();
    updateCursor();
}

void Canvas::cancelCarry()
{
    if (carried)
    {
        carried->setPos(carryOrigin);
        moveCarriedWireEnds();
    }
    carried = nullptr;
    carriedWireEnds.clear();
}

// ---------------------------------------------------------------- place tool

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
    Instance* instance = project.place(definitionId, { position.x(), position.y() });
    if (!instance || !instance->definition) return;

    auto* gate = new GateItem(static_cast<int>(gates.size()), *instance->definition, project);
    gate->setPos(position);
    graphicsScene->addItem(gate);
    gates.push_back(gate);
}

// ---------------------------------------------------------------- delete tool

void Canvas::deleteAt(const QPoint& viewPosition)
{
    for (QGraphicsItem* item : items(viewPosition))   // topmost first
    {
        if (auto* wire = qgraphicsitem_cast<WireItem*>(item))
        {
            deleteWire(wire);
            return;
        }

        QGraphicsItem* top = item;                    // a click on a pin or label means its gate
        while (top->parentItem()) top = top->parentItem();
        if (auto* gate = qgraphicsitem_cast<GateItem*>(top))
        {
            deleteGate(gate);
            return;
        }
        if (qgraphicsitem_cast<PortItem*>(top)) return;   // ports can't be deleted
    }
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