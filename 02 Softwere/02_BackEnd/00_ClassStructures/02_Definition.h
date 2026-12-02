#pragma once

#include <optional>
#include <string>
#include <vector>
#include "03_Instance.h"
#include "04_Wire.h"
#include "05_Support.h"
#include "07_StateMachine.h"

class Definition
{
public:
    static Definition makeGate(GateType type, int requestedInputCount = 2);
    static Definition makeCustom(const std::string& name);
    static Definition makeModule(const std::string& name, double boardWidth, const std::vector<Port>& ports,
                                 const std::vector<Instance>& instances, const std::vector<Wire>& wires);

    std::string name;
    std::vector<Pin> pins;
    Symbol symbol;

    std::optional<GateType> gateType;
    std::vector<Instance> instances;
    std::vector<Wire> wires;
    std::vector<Port> ports;
    double boardWidth = 0.0;
    double boardHeight = 0.0;
    bool isStateMachine = false;
    StateMachine machine;

    bool isBuiltIn() const;
    bool isModule() const;

private:
    static constexpr double gateWidth = 80.0;
    static constexpr double pinSpacing = 40.0;
    static constexpr double moduleWidth = 120.0;

    static int validInputCount(GateType type, int requestedInputCount);
    void buildGatePins(int inputCount);
    void buildGateSymbol(int inputCount);
    void buildModulePins();
};