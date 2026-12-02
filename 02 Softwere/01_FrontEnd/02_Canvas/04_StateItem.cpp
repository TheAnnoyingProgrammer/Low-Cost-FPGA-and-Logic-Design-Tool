#include "04_StateItem.h"
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include "02_BackEnd/00_ClassStructures/07_StateMachine.h"

namespace
{
const QColor fillColour(238, 243, 255);
const QColor edgeColour(70, 85, 110);
const QColor selectedColour(47, 125, 246);
const QColor startColour(34, 160, 91);
const QColor textColour(35, 50, 77);
const QColor hintColour(110, 118, 130);
const double startArrowLength = 36.0;
const double startArrowHead = 9.0;
const double defaultRingGap = 6.0;
const int nameTextSize = 15;
const int hintTextSize = 10;
const QString holdHint = "else: stay";
const QString defaultHint = "else: default";
}

StateItem::StateItem(int stateIndex, const StateMachine& machine)
    : stateIndex(stateIndex)
    , machine(machine)
{
    const double radius = StateMachine::StateRadius;
    setRect(-radius, -radius, 2 * radius, 2 * radius);
    setFlags(ItemIsSelectable);
    setZValue(2);
    const FsmState& state = machine.states[stateIndex];
    setPos(state.position.x, state.position.y);
}

QRectF StateItem::boundingRect() const
{
    return rect().adjusted(-startArrowLength - defaultRingGap, -defaultRingGap * 2, defaultRingGap * 2, defaultRingGap * 2);
}

void StateItem::paintStartMarker(QPainter* painter) const
{
    const QPointF tip(rect().left(), 0.0);
    const QPointF tail(tip.x() - startArrowLength, 0.0);
    painter->setPen(QPen(startColour, 3.0));
    painter->drawLine(tail, tip);
    QPainterPath head;
    head.moveTo(tip);
    head.lineTo(tip + QPointF(-startArrowHead, -startArrowHead / 1.6));
    head.lineTo(tip + QPointF(-startArrowHead, startArrowHead / 1.6));
    head.closeSubpath();
    painter->fillPath(head, startColour);
}

void StateItem::paintDefaultRing(QPainter* painter) const
{
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(edgeColour, 1.5, Qt::DashLine));
    painter->drawEllipse(rect().adjusted(-defaultRingGap, -defaultRingGap, defaultRingGap, defaultRingGap));
}

void StateItem::paintLabels(QPainter* painter) const
{
    const FsmState& state = machine.states[stateIndex];
    const bool showsOutputs = state.outputs.find_first_not_of(StateMachine::Unset) != std::string::npos;
    const double lineHeight = hintTextSize + 3.0;
    const double nameTop = showsOutputs ? -nameTextSize - lineHeight / 2 : -nameTextSize + 2.0;
    const double width = rect().width();

    QFont nameFont = painter->font();
    nameFont.setPixelSize(nameTextSize);
    nameFont.setBold(true);
    painter->setFont(nameFont);
    painter->setPen(textColour);
    painter->drawText(QRectF(-width / 2, nameTop, width, nameTextSize + 2.0), Qt::AlignCenter, QString::fromStdString(state.name));

    QFont hintFont = painter->font();
    hintFont.setPixelSize(hintTextSize);
    hintFont.setBold(false);
    painter->setFont(hintFont);
    painter->setPen(hintColour);
    double lineTop = nameTop + nameTextSize + 4.0;
    if (showsOutputs)
    {
        painter->drawText(QRectF(-width / 2, lineTop, width, lineHeight), Qt::AlignCenter, "out " + QString::fromStdString(state.outputs));
        lineTop += lineHeight;
    }
    painter->drawText(QRectF(-width / 2, lineTop, width, lineHeight), Qt::AlignCenter,
                      state.noMatch == NoMatchRule::Hold ? holdHint : defaultHint);
}

void StateItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    painter->setRenderHint(QPainter::Antialiasing);
    const bool isStart = machine.startState == stateIndex;
    const bool isDefault = machine.effectiveDefaultState() == stateIndex && !isStart;

    if (isStart) paintStartMarker(painter);
    if (isDefault) paintDefaultRing(painter);

    painter->setBrush(fillColour);
    const QColor border = isSelected() ? selectedColour : isStart ? startColour : edgeColour;
    painter->setPen(QPen(border, isSelected() || isStart ? 3.0 : 2.0));
    painter->drawEllipse(rect());
    paintLabels(painter);
}
