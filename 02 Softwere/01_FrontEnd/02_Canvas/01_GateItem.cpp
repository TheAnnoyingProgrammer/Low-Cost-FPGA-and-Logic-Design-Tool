#include "01_GateItem.h"
#include "00_Canvas.h"
#include <QBrush>
#include <QFont>
#include <QPainter>
#include <QPen>
#include "02_BackEnd/00_ClassStructures/00_Project.h"

namespace
{
const double pinRadius = 9.0;
const QColor pinColour(43, 47, 54);
const QColor fillColour(238, 243, 255);
const QColor edgeColour(70, 85, 110);
const QColor selectedColour(47, 125, 246);
const QColor textColour(35, 50, 77);

void styleAsPin(QGraphicsEllipseItem* dot)
{
    dot->setRect(-pinRadius, -pinRadius, 2 * pinRadius, 2 * pinRadius);
    dot->setBrush(QBrush(pinColour));
    dot->setPen(Qt::NoPen);
}

QGraphicsEllipseItem* makePinDot(GateSymbolItem::PinStyle pinStyle, QGraphicsItem* parent)
{
    if (pinStyle == GateSymbolItem::PinStyle::Connectable) return new PinItem(parent);
    auto* dot = new QGraphicsEllipseItem(parent);
    styleAsPin(dot);
    return dot;
}
}

PinItem::PinItem(QGraphicsItem* parent)
    : QGraphicsEllipseItem(parent)
{
    styleAsPin(this);
}

GateSymbolItem::GateSymbolItem(const Definition& definition, PinStyle pinStyle)
    : QGraphicsRectItem(0, 0, definition.symbol.width, definition.symbol.height)
{
    setPen(QPen(edgeColour, 2.5));
    addLabel(definition);
    addPins(definition, pinStyle);
}

void GateSymbolItem::addLabel(const Definition& definition)
{
    label = new QGraphicsSimpleTextItem(QString::fromStdString(definition.name), this);
    QFont font = label->font();
    font.setPixelSize(Board::TextSize);
    label->setFont(font);
    label->setBrush(textColour);
    const QRectF textBox = label->boundingRect();
    label->setPos((rect().width() - textBox.width()) / 2, (rect().height() - textBox.height()) / 2);
}

void GateSymbolItem::hideLabel()
{
    if (label) label->hide();
}

void GateSymbolItem::addPins(const Definition& definition, PinStyle pinStyle)
{
    for (const Pin& pin : definition.pins)
    {
        QGraphicsEllipseItem* dot = makePinDot(pinStyle, this);
        dot->setToolTip(QString::fromStdString(pin.name));
        dot->setPos(pin.offset.x, pin.offset.y);
    }
}

void GateSymbolItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setBrush(fillColour);
    painter->setPen(isSelected() ? QPen(selectedColour, 2.5) : QPen(edgeColour, 1.5));
    painter->drawRoundedRect(rect(), 4, 4);
}

GateItem::GateItem(int instanceIndex, const Definition& definition, Project& project)
    : GateSymbolItem(definition, PinStyle::Connectable)
    , instanceIndex(instanceIndex)
    , project(project)
{
    setFlags(ItemIsSelectable | ItemSendsGeometryChanges);
}

QVariant GateItem::itemChange(GraphicsItemChange change, const QVariant& value)
{
    if (change == ItemPositionChange)
        return Canvas::constrainGatePosition(value.toPointF(), rect().size(), project);

    if (change == ItemPositionHasChanged)
        project.instances[instanceIndex].position = { pos().x(), pos().y() };
    return GateSymbolItem::itemChange(change, value);
}