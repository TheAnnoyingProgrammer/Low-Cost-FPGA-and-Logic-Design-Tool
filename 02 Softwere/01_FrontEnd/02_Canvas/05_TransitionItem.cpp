#include "05_TransitionItem.h"
#include <QFont>
#include <QPainter>
#include <QPainterPathStroker>
#include <QPen>
#include <QtMath>
#include "02_BackEnd/00_ClassStructures/07_StateMachine.h"

namespace
{
const QColor lineColour(26, 127, 55);
const QColor selectedColour(47, 125, 246);
const QColor labelColour(35, 50, 77);
const double lineWidth = 2.5;
const double headLength = 12.0;
const double headWidth = 7.0;
const double curveOffset = 40.0;
const double loopHeight = 70.0;
const double loopSpread = 22.0;
const double hitWidth = 14.0;
const int labelTextSize = 12;

QPointF unit(const QPointF& vector)
{
    const double length = std::hypot(vector.x(), vector.y());
    return length > 0.0 ? vector / length : QPointF(1.0, 0.0);
}

QPointF perpendicular(const QPointF& vector)
{
    return { -vector.y(), vector.x() };
}

bool hasReverse(const StateMachine& machine, const FsmTransition& transition)
{
    for (const FsmTransition& other : machine.transitions)
        if (other.from == transition.to && other.to == transition.from) return true;
    return false;
}
}

TransitionItem::TransitionItem(int transitionIndex, const StateMachine& machine, const QString& label)
    : transitionIndex(transitionIndex)
    , labelItem(new QGraphicsSimpleTextItem(label, this))
{
    setFlags(ItemIsSelectable);
    setZValue(1);
    setPen(QPen(Qt::transparent, hitWidth + headLength));

    const FsmTransition& transition = machine.transitions[transitionIndex];
    const Point from = machine.states[transition.from].position;
    const Point to = machine.states[transition.to].position;
    if (transition.from == transition.to) buildSelfLoop(QPointF(from.x, from.y));
    else buildArc(QPointF(from.x, from.y), QPointF(to.x, to.y), hasReverse(machine, transition));

    QFont font = labelItem->font();
    font.setPixelSize(labelTextSize);
    labelItem->setFont(font);
    labelItem->setBrush(labelColour);
    placeLabel();
}

void TransitionItem::buildSelfLoop(const QPointF& center)
{
    const double radius = StateMachine::StateRadius;
    const QPointF start = center + QPointF(-loopSpread, -radius + 4.0);
    const QPointF end = center + QPointF(loopSpread, -radius + 4.0);
    const QPointF top = center + QPointF(0.0, -radius - loopHeight);

    QPainterPath path(start);
    path.cubicTo(start + QPointF(-loopSpread * 2, -loopHeight), end + QPointF(loopSpread * 2, -loopHeight), end);
    setPath(path);
    buildArrowHead(end, unit(QPointF(-loopSpread * 0.6, 1.0)));
    labelAnchor = top;
}

void TransitionItem::buildArc(const QPointF& from, const QPointF& to, bool curved)
{
    const double radius = StateMachine::StateRadius;
    const QPointF direction = unit(to - from);
    const QPointF side = perpendicular(direction) * (curved ? curveOffset : 0.0);
    const QPointF control = (from + to) / 2 + side;

    const QPointF start = from + unit(control - from) * radius;
    const QPointF end = to + unit(control - to) * radius;

    QPainterPath path(start);
    path.quadTo(control, end);
    setPath(path);
    buildArrowHead(end, unit(end - control));
    labelAnchor = curved ? (start + 2 * control + end) / 4 + unit(side) * 10.0 : (start + end) / 2;
}

void TransitionItem::buildArrowHead(const QPointF& tip, const QPointF& direction)
{
    const QPointF base = tip - direction * headLength;
    const QPointF across = perpendicular(direction) * headWidth;
    arrowHead = QPolygonF({ tip, base + across, base - across });
}

void TransitionItem::placeLabel()
{
    const QRectF box = labelItem->boundingRect();
    labelItem->setPos(labelAnchor - QPointF(box.width() / 2, box.height() + 2.0));
}

QPainterPath TransitionItem::shape() const
{
    QPainterPathStroker stroker;
    stroker.setWidth(hitWidth);
    QPainterPath hit = stroker.createStroke(path());
    hit.addPolygon(arrowHead);
    return hit;
}

void TransitionItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    painter->setRenderHint(QPainter::Antialiasing);
    const QColor colour = isSelected() ? selectedColour : lineColour;
    painter->setPen(QPen(colour, isSelected() ? lineWidth + 1.0 : lineWidth));
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(path());
    painter->setPen(Qt::NoPen);
    painter->setBrush(colour);
    painter->drawPolygon(arrowHead);
}
