#pragma once

#include <QGraphicsItem>
#include <string>
#include "02_BackEnd/00_ClassStructures/08_Peripheral.h"

class GateSymbolItem;
class Project;
class Simulator;

class PeripheralItem : public QGraphicsItem
{
public:
    enum { Type = UserType + 8 };

    PeripheralItem(PeripheralType peripheral, const Project& project, GateSymbolItem* body);
    int type() const override { return Type; }

    void showFrom(const Simulator* source);
    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

private:
    int instanceIndex() const;
    SignalSettings signal() const;
    bool pinLevel(const std::string& pinName) const;
    bool inputLevel() const;
    void paintBody(QPainter* painter) const;
    void paintButton(QPainter* painter) const;
    void paintSwitch(QPainter* painter) const;
    void paintLed(QPainter* painter) const;
    void paintSevenSegment(QPainter* painter) const;
    void paintGenerator(QPainter* painter) const;
    void paintReader(QPainter* painter) const;

    PeripheralType peripheral;
    const Project& project;
    QRectF area;
    const Simulator* simulator = nullptr;
};
