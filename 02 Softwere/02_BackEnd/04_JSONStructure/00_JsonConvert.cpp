#include "00_JsonConvert.h"

namespace
{
std::string pinTypeToString(PinType type)
{
    return type == PinType::Output ? "output" : "input";
}

PinType pinTypeFromString(const std::string& text)
{
    return text == "output" ? PinType::Output : PinType::Input;
}

const std::string clockModeText = "clock";
const std::string patternModeText = "pattern";

Json toJson(const SignalSettings& signal)
{
    return { {"mode", signal.mode == SignalMode::Pattern ? patternModeText : clockModeText},
            {"frequency", signal.frequency}, {"pattern", signal.pattern} };
}

SignalSettings signalFromJson(const Json& json)
{
    SignalSettings signal;
    signal.mode = json.value("mode", clockModeText) == patternModeText ? SignalMode::Pattern : SignalMode::Clock;
    signal.frequency = json.value("frequency", signal.frequency);
    signal.pattern = json.value("pattern", signal.pattern);
    return signal;
}
}

Json toJson(const Pin& pin)
{
    return { {"name", pin.name}, {"type", pinTypeToString(pin.type)},
            {"x", pin.offset.x}, {"y", pin.offset.y} };
}

Json toJson(const Symbol& symbol)
{
    return { {"width", symbol.width}, {"height", symbol.height}, {"shape", symbol.shape} };
}

Json toJson(const Wire& wire)
{
    return { {"x1", wire.start.x}, {"y1", wire.start.y},
            {"x2", wire.end.x},   {"y2", wire.end.y} };
}

Json toJson(const Instance& instance)
{
    Json json = { {"name", instance.name}, {"definition", instance.definitionId},
                 {"x", instance.position.x}, {"y", instance.position.y} };
    if (instance.signal) json["signal"] = toJson(*instance.signal);
    return json;
}

Json toJson(const Port& port)
{
    return { {"name", port.name}, {"direction", pinTypeToString(port.direction)}, {"y", port.position.y} };
}

Port portFromJson(const Json& json)
{
    return { json.at("name"), pinTypeFromString(json.value("direction", "input")), { 0.0, json.value("y", 0.0) } };
}

namespace
{
const std::string holdRuleText = "hold";
const std::string defaultRuleText = "default";

Json toJson(const FsmState& state)
{
    return { {"name", state.name}, {"x", state.position.x}, {"y", state.position.y}, {"outputs", state.outputs},
            {"else", state.noMatch == NoMatchRule::Hold ? holdRuleText : defaultRuleText} };
}

FsmState stateFromJson(const Json& json)
{
    return { json.value("name", ""), { json.value("x", 0.0), json.value("y", 0.0) }, json.value("outputs", ""),
            json.value("else", holdRuleText) == defaultRuleText ? NoMatchRule::GoToDefault : NoMatchRule::Hold };
}

Json toJson(const FsmTransition& transition)
{
    return { {"from", transition.from}, {"to", transition.to}, {"condition", transition.condition}, {"outputs", transition.outputs} };
}

FsmTransition transitionFromJson(const Json& json)
{
    return { json.value("from", 0), json.value("to", 0), json.value("condition", ""), json.value("outputs", "") };
}
}

Json toJson(const StateMachine& machine)
{
    Json states = Json::array();
    for (const FsmState& state : machine.states) states.push_back(toJson(state));
    Json transitions = Json::array();
    for (const FsmTransition& transition : machine.transitions) transitions.push_back(toJson(transition));
    return { {"states", states}, {"transitions", transitions}, {"start", machine.startState}, {"default", machine.defaultState} };
}

StateMachine stateMachineFromJson(const Json& json)
{
    StateMachine machine;
    for (const Json& state : json.value("states", Json::array())) machine.states.push_back(stateFromJson(state));
    for (const Json& transition : json.value("transitions", Json::array())) machine.transitions.push_back(transitionFromJson(transition));
    machine.startState = json.value("start", machine.states.empty() ? -1 : 0);
    machine.defaultState = json.value("default", -1);
    return machine;
}

Json toJson(const Definition& definition)
{
    return { {"name", definition.name},
            {"pins", toJsonArray(definition.pins)},
            {"symbol", toJson(definition.symbol)},
            {"instances", toJsonArray(definition.instances)},
            {"wires", toJsonArray(definition.wires)},
            {"ports", toJsonArray(definition.ports)},
            {"width", definition.boardWidth},
            {"height", definition.boardHeight},
            {"machine", definition.isStateMachine ? toJson(definition.machine) : Json(nullptr)} };
}

Pin pinFromJson(const Json& json)
{
    return { json.at("name"), pinTypeFromString(json.at("type")),
            { json.value("x", 0.0), json.value("y", 0.0) } };
}

Symbol symbolFromJson(const Json& json)
{
    return { json.value("width", 0.0), json.value("height", 0.0), json.value("shape", "") };
}

Wire wireFromJson(const Json& json)
{
    return { { json.at("x1"), json.at("y1") }, { json.at("x2"), json.at("y2") } };
}

Instance instanceFromJson(const Json& json)
{
    Instance instance(json.at("name"), json.at("definition"), nullptr, { json.at("x"), json.at("y") });
    if (json.contains("signal") && json.at("signal").is_object()) instance.signal = signalFromJson(json.at("signal"));
    return instance;
}

Definition definitionFromJson(const Json& json)
{
    Definition definition = Definition::makeCustom(json.at("name"));
    definition.pins = fromJsonArray<Pin>(json.value("pins", Json::array()), pinFromJson);
    definition.symbol = symbolFromJson(json.value("symbol", Json::object()));
    definition.instances = fromJsonArray<Instance>(json.value("instances", Json::array()), instanceFromJson);
    definition.wires = fromJsonArray<Wire>(json.value("wires", Json::array()), wireFromJson);
    definition.ports = fromJsonArray<Port>(json.value("ports", Json::array()), portFromJson);
    definition.boardWidth = json.value("width", 0.0);
    definition.boardHeight = json.value("height", 0.0);
    definition.isStateMachine = json.contains("machine") && json.at("machine").is_object();
    if (definition.isStateMachine) definition.machine = stateMachineFromJson(json.at("machine"));
    layoutPorts(definition.ports, definition.boardWidth, true);
    return definition;
}