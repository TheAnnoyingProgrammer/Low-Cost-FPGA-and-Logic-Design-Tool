#include "00_Simulator.h"
#include <algorithm>
#include <limits>
#include "02_BackEnd/00_ClassStructures/06_Node.h"

namespace
{
const size_t maximumEvaluationsPerGate = 64;
const int maximumClockRounds = 16;
const int maximumEventsPerAdvance = 100000;
const int maximumModuleDepth = 32;
const std::vector<LevelChange> noHistory;
}

Simulator::Simulator(const Project& project)
{
    PinNets pinNets = connectCircuit(project.instances, project.wires, project.ports, {}, &wireNets);
    for (int i = 0; i < static_cast<int>(project.instances.size()); ++i)
    {
        const Instance& instance = project.instances[i];
        if (!instance.definition) continue;
        for (const Pin& pin : instance.definition->pins)
            topPinNets[{ i, pin.name }] = pinNet(pinNets, instance.name, pin.name);

        if (const std::optional<PeripheralType> type = peripheralTypeOf(instance.definitionId))
            addPeripheral(i, instance, *type, pinNets);
        else
            addInstance(instance, pinNets, 0);
    }

    resolveNets();
    levels.assign(netParent.size(), false);
    buildFanout();
    driveInitialLevels();
    settleAll();
    for (MachineCell& cell : machines) cell.lastClock = levels[cell.clock];
    recordReaders();
}

double Simulator::time() const
{
    return now;
}

void Simulator::advance(double seconds)
{
    const double target = now + std::clamp(seconds, 0.0, MaximumStepSeconds);
    for (int event = 0; event < maximumEventsPerAdvance; ++event)
    {
        double edge = std::numeric_limits<double>::infinity();
        for (const Generator& generator : generators) edge = std::min(edge, nextEdgeTime(generator));
        if (edge > target) break;

        now = edge;
        std::vector<int> pending;
        for (Generator& generator : generators)
            if (nextEdgeTime(generator) <= edge)
            {
                ++generator.tick;
                drive(generator.net, generatorLevel(generator), pending);
            }
        settleAndClock(std::move(pending));
    }
    now = target;
    trimReaders();
}

void Simulator::setInputLevel(int instanceIndex, bool level)
{
    auto input = inputs.find(instanceIndex);
    if (input == inputs.end()) return;
    input->second.level = level;
    std::vector<int> pending;
    drive(input->second.net, level, pending);
    settleAndClock(std::move(pending));
}

bool Simulator::inputLevel(int instanceIndex) const
{
    auto input = inputs.find(instanceIndex);
    return input != inputs.end() && input->second.level;
}

bool Simulator::wireLevel(int wireIndex) const
{
    if (wireIndex < 0 || wireIndex >= static_cast<int>(wireNets.size()) || wireNets[wireIndex] < 0) return false;
    return levels[wireNets[wireIndex]];
}

bool Simulator::pinLevel(int instanceIndex, const std::string& pinName) const
{
    auto pin = topPinNets.find({ instanceIndex, pinName });
    return pin != topPinNets.end() && levels[pin->second];
}

const std::vector<LevelChange>& Simulator::readerHistory(int instanceIndex) const
{
    auto reader = readers.find(instanceIndex);
    return reader == readers.end() ? noHistory : reader->second.history;
}

int Simulator::newNet()
{
    netParent.push_back(static_cast<int>(netParent.size()));
    return netParent.back();
}

int Simulator::netRoot(int net)
{
    while (netParent[net] != net)
        net = netParent[net] = netParent[netParent[net]];
    return net;
}

void Simulator::joinNets(int first, int second)
{
    netParent[netRoot(first)] = netRoot(second);
}

int Simulator::pinNet(PinNets& pinNets, const std::string& owner, const std::string& pin)
{
    auto [found, inserted] = pinNets.try_emplace({ owner, pin }, -1);
    if (inserted) found->second = newNet();
    return found->second;
}

Simulator::PinNets Simulator::connectCircuit(const std::vector<Instance>& instances, const std::vector<Wire>& wires,
                                             const std::vector<Port>& ports, const std::map<std::string, int>& portNets,
                                             std::vector<int>* circuitWireNets)
{
    PinNets pinNets;
    if (circuitWireNets) circuitWireNets->assign(wires.size(), -1);
    for (const Node& node : Node::buildAll(instances, wires, ports))
    {
        const int net = newNet();
        if (circuitWireNets)
            for (int wireIndex : node.wireIndices) (*circuitWireNets)[wireIndex] = net;

        for (const Endpoint& endpoint : node.endpoints)
        {
            if (endpoint.kind == EndpointKind::BoardPort)
            {
                auto port = portNets.find(endpoint.ownerName);
                if (port != portNets.end()) joinNets(net, port->second);
                continue;
            }
            auto [existing, inserted] = pinNets.try_emplace({ endpoint.ownerName, endpoint.pinName }, net);
            if (!inserted) joinNets(net, existing->second);
        }
    }
    return pinNets;
}

void Simulator::addInstance(const Instance& instance, PinNets& pinNets, int depth)
{
    const Definition* definition = instance.definition;
    if (!definition) return;
    if (definition->gateType) addGate(instance, pinNets);
    else if (definition->isStateMachine) addMachine(instance, pinNets);
    else if (definition->isModule() && depth < maximumModuleDepth) addModule(instance, pinNets, depth);
}

void Simulator::addGate(const Instance& instance, PinNets& pinNets)
{
    GateCell gate{ *instance.definition->gateType, {}, -1 };
    for (const Pin& pin : instance.definition->pins)
    {
        const int net = pinNet(pinNets, instance.name, pin.name);
        if (pin.type == PinType::Input) gate.inputs.push_back(net);
        else gate.output = net;
    }
    if (gate.output >= 0) gates.push_back(gate);
}

void Simulator::addMachine(const Instance& instance, PinNets& pinNets)
{
    const Definition& definition = *instance.definition;
    MachineCell cell{ definition.machine, pinNet(pinNets, instance.name, clockPortName),
                      pinNet(pinNets, instance.name, resetPortName), {}, {}, 0, false, {} };
    for (const Port& port : definition.ports)
    {
        if (port.direction == PinType::Input && isControlPortName(port.name)) continue;
        const int net = pinNet(pinNets, instance.name, port.name);
        (port.direction == PinType::Input ? cell.inputs : cell.outputs).push_back(net);
    }

    cell.outputLevels.assign(cell.outputs.size(), false);
    const int stateCount = static_cast<int>(cell.machine.states.size());
    if (stateCount > 0)
    {
        cell.state = std::clamp(cell.machine.startState, 0, stateCount - 1);
        cell.outputLevels = resolvedOutputs(cell, cell.machine.states[cell.state].outputs, "", true);
    }
    machines.push_back(cell);
}

void Simulator::addModule(const Instance& instance, PinNets& pinNets, int depth)
{
    const Definition& module = *instance.definition;
    std::map<std::string, int> portNets;
    for (const Port& port : module.ports)
        portNets[port.name] = pinNet(pinNets, instance.name, port.name);

    PinNets innerNets = connectCircuit(module.instances, module.wires, module.ports, portNets, nullptr);
    for (const Instance& child : module.instances)
        addInstance(child, innerNets, depth + 1);
}

void Simulator::addPeripheral(int instanceIndex, const Instance& instance, PeripheralType type, PinNets& pinNets)
{
    const std::vector<Pin>& pins = instance.definition->pins;
    const int net = pins.empty() ? newNet() : pinNet(pinNets, instance.name, pins.front().name);
    switch (type)
    {
    case PeripheralType::Button:
    case PeripheralType::Switch:
        inputs[instanceIndex] = { net, false };
        break;
    case PeripheralType::SignalGenerator:
        generators.push_back({ net, instance.signal.value_or(SignalSettings{}), 0 });
        break;
    case PeripheralType::SignalReader:
        readers[instanceIndex] = { net, {} };
        break;
    case PeripheralType::Led:
    case PeripheralType::SevenSegment:
        break;
    }
}

void Simulator::resolveNets()
{
    auto resolve = [this](int& net) { if (net >= 0) net = netRoot(net); };
    for (int& net : wireNets) resolve(net);
    for (auto& [key, net] : topPinNets) resolve(net);
    for (GateCell& gate : gates)
    {
        for (int& net : gate.inputs) resolve(net);
        resolve(gate.output);
    }
    for (MachineCell& cell : machines)
    {
        resolve(cell.clock);
        resolve(cell.reset);
        for (int& net : cell.inputs) resolve(net);
        for (int& net : cell.outputs) resolve(net);
    }
    for (auto& [index, input] : inputs) resolve(input.net);
    for (Generator& generator : generators) resolve(generator.net);
    for (auto& [index, reader] : readers) resolve(reader.net);
}

void Simulator::buildFanout()
{
    gateFanout.assign(netParent.size(), {});
    for (int i = 0; i < static_cast<int>(gates.size()); ++i)
        for (int net : gates[i].inputs) gateFanout[net].push_back(i);
}

void Simulator::drive(int net, bool level, std::vector<int>& pending)
{
    if (net < 0 || levels[net] == level) return;
    levels[net] = level;
    pending.insert(pending.end(), gateFanout[net].begin(), gateFanout[net].end());
}

void Simulator::driveInitialLevels()
{
    std::vector<int> ignored;
    for (const MachineCell& cell : machines)
        for (size_t i = 0; i < cell.outputs.size(); ++i) drive(cell.outputs[i], cell.outputLevels[i], ignored);
    for (const Generator& generator : generators) drive(generator.net, generatorLevel(generator), ignored);
}

bool Simulator::evaluateGate(const GateCell& gate) const
{
    const auto high = [this](int net) { return static_cast<bool>(levels[net]); };
    const bool all = std::all_of(gate.inputs.begin(), gate.inputs.end(), high);
    const bool any = std::any_of(gate.inputs.begin(), gate.inputs.end(), high);
    const bool odd = std::count_if(gate.inputs.begin(), gate.inputs.end(), high) % 2 == 1;
    switch (gate.type)
    {
    case GateType::NOT:  return !any;
    case GateType::AND:  return all;
    case GateType::OR:   return any;
    case GateType::XOR:  return odd;
    case GateType::NAND: return !all;
    case GateType::NOR:  return !any;
    case GateType::XNOR: return !odd;
    }
    return false;
}

void Simulator::settle(std::vector<int> pending)
{
    std::vector<bool> queued(gates.size(), false);
    std::vector<int> queue;
    const auto enqueue = [&queued, &queue](const std::vector<int>& gateIndices) {
        for (int index : gateIndices)
            if (!queued[index])
            {
                queued[index] = true;
                queue.push_back(index);
            }
    };

    enqueue(pending);
    const size_t budget = maximumEvaluationsPerGate * (gates.size() + 1);
    for (size_t next = 0; next < queue.size() && next < budget; ++next)
    {
        const int index = queue[next];
        queued[index] = false;
        const GateCell& gate = gates[index];
        const bool level = evaluateGate(gate);
        if (levels[gate.output] == level) continue;
        levels[gate.output] = level;
        enqueue(gateFanout[gate.output]);
    }
}

void Simulator::settleAll()
{
    std::vector<int> everyGate(gates.size());
    for (int i = 0; i < static_cast<int>(gates.size()); ++i) everyGate[i] = i;
    settle(std::move(everyGate));
}

void Simulator::settleAndClock(std::vector<int> pending)
{
    settle(std::move(pending));
    for (int round = 0; round < maximumClockRounds; ++round)
    {
        std::vector<int> changed;
        if (!clockMachines(changed)) break;
        settle(std::move(changed));
    }
    recordReaders();
}

bool Simulator::clockMachines(std::vector<int>& pending)
{
    std::vector<std::pair<size_t, MachineStep>> steps;
    for (size_t i = 0; i < machines.size(); ++i)
    {
        MachineCell& cell = machines[i];
        const bool clock = levels[cell.clock];
        if (clock && !cell.lastClock) steps.emplace_back(i, nextStep(cell));
        cell.lastClock = clock;
    }

    for (auto& [index, step] : steps)
    {
        MachineCell& cell = machines[index];
        cell.state = step.state;
        cell.outputLevels = step.outputLevels;
        for (size_t i = 0; i < cell.outputs.size(); ++i) drive(cell.outputs[i], cell.outputLevels[i], pending);
    }
    return !steps.empty();
}

bool Simulator::conditionMatches(const MachineCell& cell, const std::string& condition) const
{
    for (size_t i = 0; i < condition.size() && i < cell.inputs.size(); ++i)
    {
        if (condition[i] == StateMachine::Unset) continue;
        if (levels[cell.inputs[i]] != (condition[i] == StateMachine::High)) return false;
    }
    return true;
}

Simulator::MachineStep Simulator::nextStep(const MachineCell& cell) const
{
    const StateMachine& machine = cell.machine;
    const int stateCount = static_cast<int>(machine.states.size());
    if (stateCount == 0) return { cell.state, cell.outputLevels };

    const int start = std::clamp(machine.startState, 0, stateCount - 1);
    if (levels[cell.reset]) return { start, resolvedOutputs(cell, machine.states[start].outputs, "", true) };

    const int current = cell.state >= 0 && cell.state < stateCount ? cell.state : start;
    for (const FsmTransition& transition : machine.transitions)
    {
        if (transition.from != current || transition.to < 0 || transition.to >= stateCount) continue;
        if (conditionMatches(cell, transition.condition))
            return { transition.to, resolvedOutputs(cell, transition.outputs, machine.states[transition.to].outputs, false) };
    }

    int fallback = machine.states[current].noMatch == NoMatchRule::GoToDefault ? machine.effectiveDefaultState() : current;
    if (fallback < 0 || fallback >= stateCount) fallback = current;
    return { fallback, resolvedOutputs(cell, machine.states[fallback].outputs, "", false) };
}

std::vector<bool> Simulator::resolvedOutputs(const MachineCell& cell, const std::string& primary, const std::string& fallback,
                                             bool unsetIsLow) const
{
    std::vector<bool> resolved(cell.outputs.size(), false);
    for (size_t i = 0; i < resolved.size(); ++i)
    {
        char value = StateMachine::Unset;
        if (i < primary.size() && primary[i] != StateMachine::Unset) value = primary[i];
        else if (i < fallback.size()) value = fallback[i];

        if (value != StateMachine::Unset) resolved[i] = value == StateMachine::High;
        else resolved[i] = !unsetIsLow && i < cell.outputLevels.size() && cell.outputLevels[i];
    }
    return resolved;
}

double Simulator::tickRate(const SignalSettings& settings)
{
    const double frequency = std::clamp(settings.frequency, MinimumFrequency, MaximumFrequency);
    return settings.mode == SignalMode::Clock ? 2.0 * frequency : frequency;
}

bool Simulator::generatorLevel(const Generator& generator)
{
    const SignalSettings& settings = generator.settings;
    if (settings.mode == SignalMode::Clock) return generator.tick % 2 == 1;
    if (settings.pattern.empty()) return false;
    return settings.pattern[static_cast<size_t>(generator.tick % static_cast<long long>(settings.pattern.size()))] == '1';
}

double Simulator::nextEdgeTime(const Generator& generator) const
{
    return static_cast<double>(generator.tick + 1) / tickRate(generator.settings);
}

void Simulator::recordReaders()
{
    for (auto& [index, reader] : readers)
    {
        const bool level = levels[reader.net];
        if (reader.history.empty() || reader.history.back().level != level) reader.history.push_back({ now, level });
    }
}

void Simulator::trimReaders()
{
    const double cutoff = now - ReaderWindowSeconds;
    for (auto& [index, reader] : readers)
    {
        std::vector<LevelChange>& history = reader.history;
        auto firstVisible = std::find_if(history.begin(), history.end(), [cutoff](const LevelChange& change) { return change.time >= cutoff; });
        if (firstVisible != history.begin()) history.erase(history.begin(), std::prev(firstVisible));
    }
}
