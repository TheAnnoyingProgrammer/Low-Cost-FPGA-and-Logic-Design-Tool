#pragma once

#include <QGraphicsRectItem>
#include <QString>

class PinItem;
class Project;

class PortItem : public QGraphicsRectItem
{
public:
    enum { Type = UserType + 4 };
    enum class Direction { Input, Output };

    PortItem(int portIndex, const QString& name, Direction direction, Project& project);
    int type() const override { return Type; }
    PinItem* pinItem() const { return pin; }
    int index() const { return portIndex; }

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;

private:
    double edgeX() const;
    void syncToProject();

    int portIndex;
    Direction direction;
    Project& project;
    PinItem* pin;
};