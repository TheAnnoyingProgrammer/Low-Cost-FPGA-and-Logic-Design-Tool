#include "02_Definition.h"
#include <algorithm>

Definition Definition::makeGate(GateType type, int requestedInputCount)
{
    Definition gate;
    gate.name = toString(type);
    gate.gateType = type;
    const int inputCount = validInputCount(type, requestedInputCount);
    gate.buildGatePins(inputCount);
    gate.buildGateSymbol(inputCount);
    return gate;
}

Definition Definition::makeCustom(const std::string& name)
{
    Definition custom;
    custom.name = name;
    return custom;
}

Definition Definition::makeModule(const std::string& name, double boardWidth, const std::vector<Port>& ports,
                                  const std::vector<Instance>& instances, const std::vector<Wire>& wires)
{
    Definition module = makeCustom(name);
    module.boardWidth = boardWidth;
    module.ports = ports;
    module.instances = instances;
    module.wires = wires;
    module.buildModulePins();
    return module;
}

void Definition::buildModulePins()
{
    std::vector<Port> ordered = ports;
    std::stable_sort(ordered.begin(), ordered.end(), [](const Port& a, const Port& b) { return a.position.y < b.position.y; });

    int inputIndex = 0;
    int outputIndex = 0;
    for (const Port& port : ordered)
    {
        const bool isInput = port.direction == PinType::Input;
        int& index = isInput ? inputIndex : outputIndex;
        pins.push_back({ port.name, port.direction, { isInput ? 0.0 : moduleWidth, pinSpacing / 2 + pinSpacing * index } });
        ++index;
    }
    symbol = { moduleWidth, pinSpacing * std::max({ inputIndex, outputIndex, 1 }), name };
}

bool Definition::isModule() const
{
    return !gateType.has_value() && !ports.empty();
}

bool Definition::isBuiltIn() const
{
    return gateType.has_value();
}

int Definition::validInputCount(GateType type, int requestedInputCount)
{
    if (type == GateType::NOT) return 1;
    return requestedInputCount < 2 ? 2 : requestedInputCount;
}

void Definition::buildGatePins(int inputCount)
{
    for (int i = 0; i < inputCount; ++i)
        pins.push_back({ std::string(1, char('A' + i)), PinType::Input, { 0.0, pinSpacing / 2 + pinSpacing * i } });
    pins.push_back({ "Y", PinType::Output, { gateWidth, pinSpacing * inputCount / 2 } });
}

void Definition::buildGateSymbol(int inputCount)
{
    symbol = { gateWidth, pinSpacing * inputCount, name };
}