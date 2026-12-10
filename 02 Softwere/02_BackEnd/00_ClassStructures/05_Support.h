#pragma once

#include <string>
#include <vector>

struct Point
{
    double x = 0.0;
    double y = 0.0;
};

Point operator+(Point a, Point b);
bool samePosition(Point a, Point b);

enum class PinType
{
    Input,
    Output
};

struct Pin
{
    std::string name;
    PinType type = PinType::Input;
    Point offset;
};

struct Port
{
    std::string name;
    PinType direction = PinType::Input;
    Point position;
};

enum class DocumentKind
{
    Project,
    Module,
    StateMachine,
    Simulation
};

enum class SignalMode
{
    Clock,
    Pattern
};

struct SignalSettings
{
    SignalMode mode = SignalMode::Clock;
    double frequency = 1.0;
    std::string pattern = "1100";
};

inline const std::string clockPortName = "clk";
inline const std::string resetPortName = "reset";
bool isControlPortName(const std::string& portName);

namespace BoardLayout
{
constexpr double Grid = 20.0;
constexpr double PortZone = 6 * Grid;
constexpr double PortSpacing = 2 * Grid;
constexpr double PortMargin = 4 * Grid;
constexpr double PortClearance = 2 * Grid;
constexpr double ProjectWidth = 1920.0;
constexpr double ModuleWidth = 960.0;
constexpr double StateMachineMinimumHeight = 480.0;
constexpr double MinimumInnerWidth = 12 * Grid;
constexpr int ProjectPortCount = 16;
constexpr int MinimumPortCount = 1;
}

void layoutPorts(std::vector<Port>& ports, double boardWidth, bool keepHeights);
double autoBoardHeight(const std::vector<Port>& ports);
double lowestPortY(const std::vector<Port>& ports);

struct Symbol
{
    double width = 0.0;
    double height = 0.0;
    std::string shape;
};

enum class GateType
{
    NOT,
    AND,
    OR,
    XOR,
    NAND,
    NOR,
    XNOR
};

std::string toString(GateType type);