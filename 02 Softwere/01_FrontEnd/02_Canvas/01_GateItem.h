#pragma once

#include <QGraphicsEllipseItem>
#include <QGraphicsRectItem>

class Definition;
class Project;

class PinItem : public QGraphicsEllipseItem
{
public:
    enum { Type = UserType + 2 };

    explicit PinItem(QGraphicsItem* parent);
    int type() const override { return Type; }
};

class GateSymbolItem : public QGraphicsRectItem
{
public:
    enum { Type = UserType + 5 };
    enum class PinStyle { Connectable, PreviewOnly };

    GateSymbolItem(const Definition& definition, PinStyle pinStyle);
    int type() const override { return Type; }

    void hideLabel();
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:
    void addLabel(const Definition& definition);
    void addPins(const Definition& definition, PinStyle pinStyle);

    QGraphicsSimpleTextItem* label = nullptr;
};

class GateItem : public GateSymbolItem
{
public:
    enum { Type = UserType + 1 };

    GateItem(int instanceIndex, const Definition& definition, Project& project);
    int type() const override { return Type; }

    int index() const { return instanceIndex; }
    void setIndex(int newIndex) { instanceIndex = newIndex; }

protected:
    QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;

private:
    int instanceIndex;
    Project& project;
};