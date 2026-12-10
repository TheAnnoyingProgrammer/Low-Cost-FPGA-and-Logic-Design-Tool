#include "00_Project.h"
#include <algorithm>

namespace
{
const char idSeparator = ':';
const std::string defaultSimulationName = "Simulation";

std::string libraryPart(const std::string& definitionId)
{
    return definitionId.substr(0, definitionId.find(idSeparator));
}

std::string namePart(const std::string& definitionId)
{
    const auto separator = definitionId.find(idSeparator);
    return separator == std::string::npos ? "" : definitionId.substr(separator + 1);
}

std::string defaultPortName(PinType direction, int index)
{
    return std::string(direction == PinType::Input ? "X" : "Y") + "[" + std::to_string(index) + "]";
}
}

Project::Project()
    : name("Untitled")
{
    addLibrary(Library::makePrimitive());
    setDefaultPorts(BoardLayout::ProjectPortCount, BoardLayout::ProjectPortCount);
    storedHeight = autoBoardHeight(ports);
}

Project Project::makeModule(const std::string& name, int inputCount, int outputCount)
{
    Project module;
    module.kind = DocumentKind::Module;
    module.name = name;
    module.boardWidth = BoardLayout::ModuleWidth;
    module.setDefaultPorts(inputCount, outputCount);
    module.storedHeight = autoBoardHeight(module.ports);
    return module;
}

Project Project::makeStateMachine(const std::string& name, int inputCount, int outputCount)
{
    Project machine = makeModule(name, inputCount, outputCount);
    machine.kind = DocumentKind::StateMachine;
    machine.ports.insert(machine.ports.begin(), { resetPortName, PinType::Input, {} });
    machine.ports.insert(machine.ports.begin(), { clockPortName, PinType::Input, {} });
    ::layoutPorts(machine.ports, machine.boardWidth, false);
    machine.storedHeight = std::max(autoBoardHeight(machine.ports), BoardLayout::StateMachineMinimumHeight);
    return machine;
}

Project Project::makeSimulation()
{
    Project simulation;
    simulation.kind = DocumentKind::Simulation;
    simulation.name = defaultSimulationName;
    simulation.ports.clear();
    simulation.addLibrary(Library::makeSimulation());
    return simulation;
}

Project Project::fromDefinition(const Definition& module, const Project& parent)
{
    Project editable;
    editable.kind = module.isStateMachine ? DocumentKind::StateMachine : DocumentKind::Module;
    editable.machine = module.machine;
    editable.name = module.name;
    editable.boardWidth = module.boardWidth > 0.0 ? module.boardWidth : BoardLayout::ModuleWidth;
    editable.libraryPaths = parent.libraryPaths;
    editable.libraries = parent.libraries;
    auto modulesLibrary = editable.libraries.find(modulesLibraryName);
    if (modulesLibrary != editable.libraries.end()) modulesLibrary->second.getDefinitions().erase(module.name);
    editable.ports = module.ports;
    editable.storedHeight = module.boardHeight > 0.0 ? module.boardHeight : autoBoardHeight(module.ports);
    editable.instances = module.instances;
    editable.wires = module.wires;
    editable.layoutPorts();
    editable.resolveDefinitions();
    editable.syncInstanceCounters();
    return editable;
}

double Project::boardHeight() const
{
    return std::max(storedHeight, minimumBoardHeight());
}

double Project::minimumBoardHeight() const
{
    if (isStateMachine()) return 2 * BoardLayout::PortMargin;
    return std::max(2 * BoardLayout::PortMargin, lowestPortY(ports) + BoardLayout::PortClearance);
}


double Project::minimumBoardWidth() const
{
    return 2 * BoardLayout::PortZone + BoardLayout::MinimumInnerWidth;
}

int Project::portCount(PinType direction) const
{
    return static_cast<int>(std::count_if(ports.begin(), ports.end(),
                                          [direction](const Port& port) { return port.direction == direction; }));
}

void Project::setDefaultPorts(int inputCount, int outputCount)
{
    ports.clear();
    for (int i = 0; i < inputCount; ++i) ports.push_back({ defaultPortName(PinType::Input, i), PinType::Input, {} });
    for (int i = 0; i < outputCount; ++i) ports.push_back({ defaultPortName(PinType::Output, i), PinType::Output, {} });
    ::layoutPorts(ports, boardWidth, false);
}

bool Project::isModuleLike() const
{
    return kind == DocumentKind::Module || kind == DocumentKind::StateMachine;
}

bool Project::isStateMachine() const
{
    return kind == DocumentKind::StateMachine;
}

bool Project::isSimulation() const
{
    return kind == DocumentKind::Simulation;
}

int Project::dataInputCount() const
{
    return static_cast<int>(std::count_if(ports.begin(), ports.end(), [](const Port& port) {
        return port.direction == PinType::Input && !isControlPortName(port.name);
    }));
}

void Project::syncMachineSignals()
{
    if (isStateMachine()) machine.resizeSignals(dataInputCount(), portCount(PinType::Output));
}

bool Project::addPort(PinType direction)
{
    if (!isModuleLike()) return false;
    int index = portCount(direction);
    while (hasPortNamed(defaultPortName(direction, index))) ++index;
    ports.push_back({ defaultPortName(direction, index), direction, {} });
    layoutPorts();
    storedHeight = std::max(storedHeight, minimumBoardHeight());
    syncMachineSignals();
    return true;
}

bool Project::removePort(PinType direction)
{
    if (!isModuleLike()) return false;
    const int removable = direction == PinType::Input ? dataInputCount() : portCount(direction);
    if (removable <= BoardLayout::MinimumPortCount) return false;
    for (auto port = ports.rbegin(); port != ports.rend(); ++port)
        if (port->direction == direction && !isControlPortName(port->name))
        {
            ports.erase(std::next(port).base());
            break;
        }
    layoutPorts();
    syncMachineSignals();
    return true;
}

bool Project::renamePort(int portIndex, const std::string& newName)
{
    if (!isModuleLike() || newName.empty()) return false;
    if (portIndex < 0 || portIndex >= static_cast<int>(ports.size())) return false;
    if (isStateMachine() && (isControlPortName(ports[portIndex].name) || isControlPortName(newName))) return false;
    if (ports[portIndex].name == newName) return true;
    if (hasPortNamed(newName)) return false;
    ports[portIndex].name = newName;
    return true;
}

bool Project::hasPortNamed(const std::string& portName) const
{
    return std::any_of(ports.begin(), ports.end(), [&portName](const Port& port) { return port.name == portName; });
}

void Project::layoutPorts()
{
    ::layoutPorts(ports, boardWidth, true);
}

Definition Project::toModuleDefinition() const
{
    Definition module = Definition::makeModule(name, boardWidth, ports, instances, wires);
    module.boardHeight = boardHeight();
    module.isStateMachine = isStateMachine();
    module.machine = machine;
    return module;
}

void Project::storeModule(const Definition& module)
{
    Library& modulesLibrary = libraries.try_emplace(modulesLibraryName, Library(modulesLibraryName)).first->second;
    modulesLibrary.add(module);
    resolveDefinitions();
}

void Project::mergeModulesFrom(const Project& other)
{
    for (const Definition* module : other.modules())
        if (!(isModuleLike() && module->name == name)) storeModule(*module);
}

bool Project::isModuleNameTaken(const std::string& moduleName) const
{
    if (isModuleLike() && moduleName == name) return true;
    return findDefinition(modulesLibraryName + ":" + moduleName) != nullptr;
}

std::string Project::uniqueModuleName(const std::string& baseName) const
{
    for (int suffix = 2;; ++suffix)
    {
        const std::string candidate = baseName + "_" + std::to_string(suffix);
        if (!isModuleNameTaken(candidate)) return candidate;
    }
}

bool Project::renameModule(const std::string& oldName, const std::string& newName)
{
    auto modulesLibrary = libraries.find(modulesLibraryName);
    if (newName.empty() || modulesLibrary == libraries.end() || isModuleNameTaken(newName)) return false;
    auto& definitions = modulesLibrary->second.getDefinitions();
    auto found = definitions.find(oldName);
    if (found == definitions.end()) return false;

    Definition renamed = found->second;
    definitions.erase(found);
    renamed.name = newName;
    renamed.symbol.shape = newName;
    modulesLibrary->second.add(renamed);

    const std::string oldId = modulesLibraryName + ":" + oldName;
    const std::string newId = modulesLibraryName + ":" + newName;
    auto retarget = [&](std::vector<Instance>& targets) {
        for (Instance& instance : targets)
            if (instance.definitionId == oldId) instance.definitionId = newId;
    };
    retarget(instances);
    for (auto& [libraryName, library] : libraries)
        for (auto& [definitionName, definition] : library.getDefinitions())
            retarget(definition.instances);
    resolveDefinitions();
    return true;
}

bool Project::createVariant(int instanceIndex, const std::string& variantName)
{
    if (instanceIndex < 0 || instanceIndex >= static_cast<int>(instances.size())) return false;
    const Definition* original = instances[instanceIndex].definition;
    if (!original || !original->isModule() || variantName.empty() || isModuleNameTaken(variantName)) return false;

    Definition variant = *original;
    variant.name = variantName;
    variant.symbol.shape = variantName;
    storeModule(variant);
    instances[instanceIndex].definitionId = modulesLibraryName + ":" + variantName;
    resolveDefinitions();
    return true;
}

std::vector<const Definition*> Project::modules() const
{
    std::vector<const Definition*> found;
    auto modulesLibrary = libraries.find(modulesLibraryName);
    if (modulesLibrary == libraries.end()) return found;
    for (const auto& [definitionName, definition] : modulesLibrary->second.getDefinitions())
        found.push_back(&definition);
    return found;
}

void Project::addLibrary(const Library& library)
{
    libraries.insert_or_assign(library.name, library);
}

const Definition* Project::findDefinition(const std::string& definitionId) const
{
    auto library = libraries.find(libraryPart(definitionId));
    return library == libraries.end() ? nullptr : library->second.find(namePart(definitionId));
}

Instance* Project::place(const std::string& definitionId, Point position)
{
    const Definition* definition = findDefinition(definitionId);
    if (!definition) return nullptr;
    instances.emplace_back(nextInstanceName(definition->name), definitionId, definition, position);
    return &instances.back();
}

void Project::addWire(Point start, Point end)
{
    wires.push_back({ start, end });
}

std::string Project::nextInstanceName(const std::string& definitionName)
{
    const int number = ++instanceCounters[definitionName];
    return definitionName + "_" + std::to_string(number);
}

void Project::syncInstanceCounters()
{
    instanceCounters.clear();
    for (const Instance& instance : instances)
    {
        if (!instance.definition) continue;
        const std::string prefix = instance.definition->name + "_";
        if (instance.name.rfind(prefix, 0) != 0) continue;
        const std::string suffix = instance.name.substr(prefix.size());
        if (suffix.empty() || suffix.find_first_not_of("0123456789") != std::string::npos) continue;
        int& counter = instanceCounters[instance.definition->name];
        counter = std::max(counter, std::stoi(suffix));
    }
}

void Project::resolveDefinitions()
{
    resolve(instances);
    for (auto& [libraryName, library] : libraries)
        for (auto& [definitionName, definition] : library.getDefinitions())
            resolve(definition.instances);
}

void Project::resolve(std::vector<Instance>& targets) const
{
    for (Instance& instance : targets)
        instance.definition = findDefinition(instance.definitionId);
}