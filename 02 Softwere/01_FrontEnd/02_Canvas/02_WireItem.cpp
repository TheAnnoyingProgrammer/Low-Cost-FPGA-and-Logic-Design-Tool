#include "02_WireItem.h"
#include <QPainter>
#include <QPainterPathStroker>
#include <QPen>
#include "02_BackEnd/00_ClassStructures/00_Project.h"

namespace
{
const QColor wireColour(27, 127, 59);
const QColor selectedColour(47, 125, 246);
const QColor highColour(34, 197, 94);
const QColor lowColour(148, 163, 184);
const double hitWidth = 8.0;
}

QPen WireItem::wirePen()
{
    return QPen(wireColour, 4.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
}

WireItem::WireItem(int wireIndex, const QPointF& start, const QPointF& end, Project& project)
    : wireIndex(wireIndex)
    , project(project)
{
    setPen(wirePen());
    setFlag(ItemIsSelectable);
    setZValue(-1);
    setEnds(start, end);
}

void WireItem::setStartPoint(const QPointF& point)
{
    setEnds(point, endPoint());
}

void WireItem::setEndPoint(const QPointF& point)
{
    setEnds(startPoint(), point);
}

void WireItem::setEnds(const QPointF& start, const QPointF& end)
{
    prepareGeometryChange();
    setLine(QLineF(start, end));
    project.wires[wireIndex] = { { start.x(), start.y() }, { end.x(), end.y() } };
}

void WireItem::setLevel(std::optional<bool> newLevel)
{
    if (level == newLevel) return;
    level = newLevel;
    update();
}

QPainterPath WireItem::shape() const
{
    QPainterPath path;
    path.moveTo(startPoint());
    path.lineTo(endPoint());
    QPainterPathStroker stroker;
    stroker.setWidth(hitWidth);
    return stroker.createStroke(path);
}

QRectF WireItem::boundingRect() const
{
    return shape().boundingRect();
}

void WireItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    QPen drawPen = pen();
    if (level) drawPen.setColor(*level ? highColour : lowColour);
    if (isSelected()) drawPen.setColor(selectedColour);
    painter->setPen(drawPen);
    painter->drawLine(line());
}