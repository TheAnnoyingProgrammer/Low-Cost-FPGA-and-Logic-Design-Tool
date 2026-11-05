#pragma once

#include <QGraphicsLineItem>

class Project;

class WireItem : public QGraphicsLineItem
{
public:
    enum { Type = UserType + 3 };

    WireItem(int wireIndex, const QPointF& start, const QPointF& end, Project& project);
    int type() const override { return Type; }

    int index() const { return wireIndex; }
    void setIndex(int newIndex) { wireIndex = newIndex; }

    QPointF startPoint() const { return line().p1(); }
    QPointF endPoint() const { return line().p2(); }
    void setStartPoint(const QPointF& point);
    void setEndPoint(const QPointF& point);

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:
    void setEnds(const QPointF& start, const QPointF& end);

    int wireIndex;
    Project& project;
};
