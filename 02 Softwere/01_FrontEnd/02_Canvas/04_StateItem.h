#pragma once

#include <QGraphicsEllipseItem>

class StateMachine;

class StateItem : public QGraphicsEllipseItem
{
public:
    enum { Type = UserType + 6 };

    StateItem(int stateIndex, const StateMachine& machine);
    int type() const override { return Type; }
    int index() const { return stateIndex; }

    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:
    int stateIndex;
    const StateMachine& machine;

    void paintStartMarker(QPainter* painter) const;
    void paintDefaultRing(QPainter* painter) const;
    void paintLabels(QPainter* painter) const;
};
