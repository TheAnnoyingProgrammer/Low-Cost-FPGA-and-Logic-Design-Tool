#pragma once

#include <QGraphicsPathItem>
#include <QString>

class StateMachine;

class TransitionItem : public QGraphicsPathItem
{
public:
    enum { Type = UserType + 7 };

    TransitionItem(int transitionIndex, const StateMachine& machine, const QString& label);
    int type() const override { return Type; }
    int index() const { return transitionIndex; }

    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:
    int transitionIndex;
    QPolygonF arrowHead;
    QPointF labelAnchor;
    QGraphicsSimpleTextItem* labelItem;

    void buildSelfLoop(const QPointF& center);
    void buildArc(const QPointF& from, const QPointF& to, bool curved);
    void buildArrowHead(const QPointF& tip, const QPointF& direction);
    void placeLabel();
};
