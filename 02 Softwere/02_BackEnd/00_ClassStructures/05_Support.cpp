#include "05_Support.h"
#include <algorithm>
#include <cmath>

namespace
{
const double positionTolerance = 0.5;
}

Point operator+(Point a, Point b)
{
    return { a.x + b.x, a.y + b.y };
}

bool samePosition(Point a, Point b)
{
    return std::abs(a.x - b.x) <= positionTolerance && std::abs(a.y - b.y) <= positionTolerance;
}

namespace
{
double nextFreePortY(const std::vector<Port>& ports, PinType direction)
{
    double next = BoardLayout::PortMargin;
    for (const Port& port : ports)
        if (port.direction == direction && port.position.y > 0.0)
            next = std::max(next, port.position.y + BoardLayout::PortSpacing);
    return next;
}
}

bool isControlPortName(const std::string& portName)
{
    return portName == clockPortName || portName == resetPortName;
}

void layoutPorts(std::vector<Port>& ports, double boardWidth, bool keepHeights)
{
    int inputIndex = 0;
    int outputIndex = 0;
    for (Port& port : ports)
    {
        const bool isInput = port.direction == PinType::Input;
        int& index = isInput ? inputIndex : outputIndex;
        port.position.x = isInput ? BoardLayout::PortZone : boardWidth - BoardLayout::PortZone;
        if (!keepHeights) port.position.y = BoardLayout::PortMargin + BoardLayout::PortSpacing * index;
        else if (port.position.y <= 0.0) port.position.y = nextFreePortY(ports, port.direction);
        ++index;
    }
}

double autoBoardHeight(const std::vector<Port>& ports)
{
    int inputs = 0;
    int outputs = 0;
    for (const Port& port : ports)
        ++(port.direction == PinType::Input ? inputs : outputs);
    const int rows = std::max({ inputs, outputs, 1 });
    return 2 * BoardLayout::PortMargin + BoardLayout::PortSpacing * (rows - 1);
}

double lowestPortY(const std::vector<Port>& ports)
{
    double lowest = 0.0;
    for (const Port& port : ports)
        lowest = std::max(lowest, port.position.y);
    return lowest;
}

std::string toString(GateType type)
{
    switch (type)
    {
    case GateType::NOT:  return "NOT";
    case GateType::AND:  return "AND";
    case GateType::OR:   return "OR";
    case GateType::XOR:  return "XOR";
    case GateType::NAND: return "NAND";
    case GateType::NOR:  return "NOR";
    case GateType::XNOR: return "XNOR";
    }
    return "UNKNOWN";
}