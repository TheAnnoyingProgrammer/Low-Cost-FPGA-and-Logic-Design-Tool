#include "00_Pipeline.h"
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QProcess>
#include <QStringList>
#include <QWidget>
#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>
#include "02_BackEnd/00_ClassStructures/00_Project.h"
#include "02_BackEnd/00_ClassStructures/06_Node.h"

namespace
{
const QString verilogOutputDirectory = "C:/Users/mahaq/Desktop/VerilogOut";

const QString toolchainEnvironment = "/opt/openxc7/export.sh";
const QString chipDatabase = "~/fpga/chipdb/xc7a100tcsg324.bin";
const QString constraintFile = "~/fpga/test/nexys_a7_100t.xdc";
const QString deviceDatabase = "~/nextpnr-xilinx/xilinx/external/prjxray-db/artix7";
const QString fpgaPart = "xc7a100tcsg324-1";
const QString boardName = "nexys_a7_100";
const QString boardUsbId = "0403:6010";
const int boardWaitAttempts = 20;
const int failureSummaryLines = 15;

struct VerilogResult
{
    std::string code;
    std::vector<std::string> warnings;
};

using PinKey = std::pair<std::string, std::string>;
const std::string indent = "    ";

std::string moduleName(const std::string& projectName)
{
    std::string name;
    for (char character : projectName)
        name += std::isalnum(static_cast<unsigned char>(character)) ? character : '_';
    if (name.empty() || std::isdigit(static_cast<unsigned char>(name.front()))) name = "m_" + name;
    return name;
}

std::string lowercase(std::string text)
{
    for (char& character : text)
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    return text;
}

std::string identifier(const std::string& text)
{
    return moduleName(text);
}

std::string unconnectedNetName(const Instance& instance, const Pin& pin)
{
    return identifier(instance.name + "_" + pin.name);
}

struct Circuit
{
    std::string name;
    const std::vector<Instance>& instances;
    const std::vector<Wire>& wires;
    const std::vector<Port>& ports;
    bool isTop;
};

int countPorts(const Circuit& circuit, PinType direction)
{
    int count = 0;
    for (const Port& port : circuit.ports)
        if (port.direction == direction) ++count;
    return count;
}

std::string portReference(const Circuit& circuit, const Port& port)
{
    return circuit.isTop ? port.name : identifier(port.name);
}

std::map<PinKey, const Node*> mapEndpointsToNodes(const std::vector<Node>& nodes)
{
    std::map<PinKey, const Node*> nodeOf;
    for (const Node& node : nodes)
        for (const Endpoint& endpoint : node.endpoints)
            nodeOf[{ endpoint.ownerName, endpoint.pinName }] = &node;
    return nodeOf;
}

const Node* findNode(const std::map<PinKey, const Node*>& nodeOf, const std::string& owner, const std::string& pin)
{
    auto found = nodeOf.find({ owner, pin });
    return found == nodeOf.end() ? nullptr : found->second;
}

void collectNodeWarnings(const std::vector<Node>& nodes, const std::string& prefix, std::vector<std::string>& warnings)
{
    for (const Node& node : nodes)
    {
        const std::vector<Endpoint> drivers = node.drivers();
        if (drivers.size() > 1)
        {
            std::string message = prefix + node.name + " has " + std::to_string(drivers.size()) + " drivers:";
            for (const Endpoint& driver : drivers) message += " " + driver.label();
            warnings.push_back(message);
        }
        if (!drivers.empty()) continue;
        for (const Endpoint& endpoint : node.endpoints)
            warnings.push_back(prefix + endpoint.label() + " is on " + node.name + ", which has no driver");
    }
}

void writeTopHeader(std::ostringstream& out, const Circuit& circuit)
{
    out << "module " << circuit.name << " (\n"
        << indent << "input  wire [" << countPorts(circuit, PinType::Input) - 1 << ":0] X,\n"
        << indent << "output wire [" << countPorts(circuit, PinType::Output) - 1 << ":0] Y\n"
        << ");\n\n";
}

void writeModuleHeader(std::ostringstream& out, const Circuit& circuit)
{
    out << "module " << circuit.name << " (\n";
    std::string separator;
    for (const Port& port : circuit.ports)
    {
        out << separator << indent << (port.direction == PinType::Input ? "input  wire " : "output wire ")
        << portReference(circuit, port);
        separator = ",\n";
    }
    out << "\n);\n\n";
}

void writeNetDeclarations(std::ostringstream& out, const Circuit& circuit, const std::vector<Node>& nodes,
                          const std::map<PinKey, const Node*>& nodeOf)
{
    for (const Node& node : nodes)
        out << indent << "wire " << node.name << ";\n";
    for (const Instance& instance : circuit.instances)
        if (instance.definition && (instance.definition->isBuiltIn() || instance.definition->isModule()))
            for (const Pin& pin : instance.definition->pins)
                if (!findNode(nodeOf, instance.name, pin.name))
                    out << indent << "wire " << unconnectedNetName(instance, pin) << ";\n";
    out << "\n";
}

std::string netFor(const Instance& instance, const Pin& pin, const std::map<PinKey, const Node*>& nodeOf,
                   const std::string& prefix, std::vector<std::string>& warnings)
{
    if (const Node* node = findNode(nodeOf, instance.name, pin.name)) return node->name;
    warnings.push_back(prefix + instance.name + "." + pin.name + " is not connected");
    return unconnectedNetName(instance, pin);
}

void writeGate(std::ostringstream& out, const Instance& instance, const std::map<PinKey, const Node*>& nodeOf,
               const std::string& prefix, std::vector<std::string>& warnings)
{
    std::vector<std::string> outputs;
    std::vector<std::string> inputs;
    for (const Pin& pin : instance.definition->pins)
        (pin.type == PinType::Output ? outputs : inputs).push_back(netFor(instance, pin, nodeOf, prefix, warnings));

    out << indent << lowercase(toString(*instance.definition->gateType)) << " " << identifier(instance.name) << " (";
    std::string separator;
    for (const std::string& net : outputs) { out << separator << net; separator = ", "; }
    for (const std::string& net : inputs) { out << separator << net; separator = ", "; }
    out << ");\n";
}

void writeModuleInstance(std::ostringstream& out, const Instance& instance, const std::map<PinKey, const Node*>& nodeOf,
                         const std::string& prefix, std::vector<std::string>& warnings)
{
    out << indent << moduleName(instance.definition->name) << " " << identifier(instance.name) << " (";
    std::string separator;
    for (const Pin& pin : instance.definition->pins)
    {
        out << separator << "." << identifier(pin.name) << "(" << netFor(instance, pin, nodeOf, prefix, warnings) << ")";
        separator = ", ";
    }
    out << ");\n";
}

void writeInstances(std::ostringstream& out, const Circuit& circuit, const std::map<PinKey, const Node*>& nodeOf,
                    const std::string& prefix, std::vector<std::string>& warnings)
{
    for (const Instance& instance : circuit.instances)
    {
        if (!instance.definition) continue;
        if (instance.definition->isBuiltIn()) writeGate(out, instance, nodeOf, prefix, warnings);
        else if (instance.definition->isModule()) writeModuleInstance(out, instance, nodeOf, prefix, warnings);
        else warnings.push_back(prefix + instance.name + " skipped: component has no pins");
    }
    out << "\n";
}

void writePortAssignments(std::ostringstream& out, const Circuit& circuit, const std::map<PinKey, const Node*>& nodeOf)
{
    for (const Port& port : circuit.ports)
    {
        const Node* node = findNode(nodeOf, port.name, "");
        if (!node) continue;
        if (port.direction == PinType::Input) out << indent << "assign " << node->name << " = " << portReference(circuit, port) << ";\n";
        else out << indent << "assign " << portReference(circuit, port) << " = " << node->name << ";\n";
    }
}

std::string generateCircuit(const Circuit& circuit, std::vector<std::string>& warnings)
{
    const std::vector<Node> nodes = Node::buildAll(circuit.instances, circuit.wires, circuit.ports);
    const std::map<PinKey, const Node*> nodeOf = mapEndpointsToNodes(nodes);
    const std::string prefix = circuit.isTop ? "" : circuit.name + ": ";

    std::ostringstream out;
    if (circuit.isTop) writeTopHeader(out, circuit);
    else writeModuleHeader(out, circuit);
    writeNetDeclarations(out, circuit, nodes, nodeOf);
    writeInstances(out, circuit, nodeOf, prefix, warnings);
    writePortAssignments(out, circuit, nodeOf);
    out << "\nendmodule\n\n";

    collectNodeWarnings(nodes, prefix, warnings);
    return out.str();
}

void collectUsedModules(const std::vector<Instance>& instances, std::vector<const Definition*>& ordered)
{
    for (const Instance& instance : instances)
    {
        const Definition* definition = instance.definition;
        if (!definition || !definition->isModule()) continue;
        if (std::find(ordered.begin(), ordered.end(), definition) != ordered.end()) continue;
        collectUsedModules(definition->instances, ordered);
        if (std::find(ordered.begin(), ordered.end(), definition) == ordered.end()) ordered.push_back(definition);
    }
}

std::vector<const Port*> portsWhere(const std::vector<Port>& ports, PinType direction, bool includeControl)
{
    std::vector<const Port*> found;
    for (const Port& port : ports)
        if (port.direction == direction && (includeControl || !isControlPortName(port.name))) found.push_back(&port);
    return found;
}

int stateBitWidth(size_t stateCount)
{
    int width = 1;
    while ((size_t(1) << width) < stateCount) ++width;
    return width;
}

std::string stateConstant(const FsmState& state)
{
    return "S_" + identifier(state.name);
}

std::string conditionExpression(const std::string& condition, const std::vector<const Port*>& inputs)
{
    std::string expression;
    for (size_t i = 0; i < condition.size() && i < inputs.size(); ++i)
    {
        if (condition[i] == StateMachine::Unset) continue;
        if (!expression.empty()) expression += " && ";
        expression += (condition[i] == StateMachine::Low ? "!" : "") + identifier(inputs[i]->name);
    }
    return expression.empty() ? "1'b1" : expression;
}

char resolvedOutput(const std::string& primary, const std::string& fallback, size_t index)
{
    if (index < primary.size() && primary[index] != StateMachine::Unset) return primary[index];
    if (index < fallback.size()) return fallback[index];
    return StateMachine::Unset;
}

void writeOutputAssignments(std::ostringstream& out, const std::string& indentation, const std::vector<const Port*>& outputs,
                            const std::string& primary, const std::string& fallback, char unsetValue)
{
    for (size_t i = 0; i < outputs.size(); ++i)
    {
        char value = resolvedOutput(primary, fallback, i);
        if (value == StateMachine::Unset) value = unsetValue;
        if (value == StateMachine::Unset) continue;
        out << indentation << identifier(outputs[i]->name) << " <= 1'b" << value << ";\n";
    }
}

void writeStateMachineHeader(std::ostringstream& out, const std::string& name, const std::vector<Port>& ports)
{
    out << "module " << name << " (\n";
    std::string separator;
    for (const Port& port : ports)
    {
        out << separator << indent << (port.direction == PinType::Input ? "input  wire " : "output reg  ") << identifier(port.name);
        separator = ",\n";
    }
    out << "\n);\n\n";
}

void writeStateConstants(std::ostringstream& out, const StateMachine& machine, int width)
{
    for (size_t i = 0; i < machine.states.size(); ++i)
        out << indent << "localparam [" << width - 1 << ":0] " << stateConstant(machine.states[i]) << " = " << width << "'d" << i << ";\n";
    out << indent << "reg [" << width - 1 << ":0] state;\n\n";
}

void writeStateCase(std::ostringstream& out, const StateMachine& machine, int stateIndex,
                    const std::vector<const Port*>& inputs, const std::vector<const Port*>& outputs)
{
    const std::string inner = std::string(indent) + indent + indent + indent;
    const std::string body = inner + indent;
    const FsmState& state = machine.states[stateIndex];
    out << inner << stateConstant(state) << ": begin\n";

    std::string branch = "if";
    for (const FsmTransition& transition : machine.transitions)
    {
        if (transition.from != stateIndex) continue;
        const FsmState& target = machine.states[transition.to];
        out << body << branch << " (" << conditionExpression(transition.condition, inputs) << ") begin\n";
        out << body << indent << "state <= " << stateConstant(target) << ";\n";
        writeOutputAssignments(out, body + indent, outputs, transition.outputs, target.outputs, StateMachine::Unset);
        out << body << "end\n";
        branch = "else if";
    }

    const int fallbackIndex = state.noMatch == NoMatchRule::GoToDefault ? machine.effectiveDefaultState() : stateIndex;
    const FsmState& fallback = machine.states[fallbackIndex < 0 ? stateIndex : fallbackIndex];
    const bool hasTransitions = branch != "if";
    const std::string fallbackIndent = hasTransitions ? body + indent : body;
    if (hasTransitions) out << body << "else begin\n";
    out << fallbackIndent << "state <= " << stateConstant(fallback) << ";\n";
    writeOutputAssignments(out, fallbackIndent, outputs, fallback.outputs, "", StateMachine::Unset);
    if (hasTransitions) out << body << "end\n";
    out << inner << "end\n";
}

std::string generateStateMachine(const Definition& module, std::vector<std::string>& warnings)
{
    const std::string name = moduleName(module.name);
    const StateMachine& machine = module.machine;
    const std::vector<const Port*> inputs = portsWhere(module.ports, PinType::Input, false);
    const std::vector<const Port*> outputs = portsWhere(module.ports, PinType::Output, true);

    std::ostringstream out;
    writeStateMachineHeader(out, name, module.ports);
    if (machine.states.empty())
    {
        warnings.push_back(name + ": state machine has no states");
        for (const Port* output : outputs) out << indent << "initial " << identifier(output->name) << " = 1'b0;\n";
        out << "\nendmodule\n\n";
        return out.str();
    }

    const int width = stateBitWidth(machine.states.size());
    const FsmState& start = machine.states[std::max(machine.startState, 0)];
    writeStateConstants(out, machine, width);

    out << indent << "initial begin\n" << indent << indent << "state = " << stateConstant(start) << ";\n";
    for (size_t i = 0; i < outputs.size(); ++i)
        out << indent << indent << identifier(outputs[i]->name) << " = 1'b"
            << (i < start.outputs.size() && start.outputs[i] != StateMachine::Unset ? start.outputs[i] : StateMachine::Low) << ";\n";
    out << indent << "end\n\n";

    const std::string twice = std::string(indent) + indent;
    out << indent << "always @(posedge " << identifier(clockPortName) << ") begin\n";
    out << twice << "if (" << identifier(resetPortName) << ") begin\n";
    out << twice << indent << "state <= " << stateConstant(start) << ";\n";
    writeOutputAssignments(out, twice + indent, outputs, start.outputs, "", StateMachine::Low);
    out << twice << "end\n" << twice << "else begin\n";
    out << twice << indent << "case (state)\n";
    for (int i = 0; i < static_cast<int>(machine.states.size()); ++i)
        writeStateCase(out, machine, i, inputs, outputs);
    out << twice << indent << indent << "default: state <= " << stateConstant(start) << ";\n";
    out << twice << indent << "endcase\n" << twice << "end\n" << indent << "end\n\nendmodule\n\n";
    return out.str();
}

VerilogResult generateVerilog(const Project& project)
{
    VerilogResult result;
    std::vector<const Definition*> modules;
    collectUsedModules(project.instances, modules);

    for (const Definition* module : modules)
        result.code += module->isStateMachine
                           ? generateStateMachine(*module, result.warnings)
                           : generateCircuit({ moduleName(module->name), module->instances, module->wires, module->ports, false },
                                             result.warnings);
    result.code += generateCircuit({ moduleName(project.name), project.instances, project.wires, project.ports, true },
                                   result.warnings);
    return result;
}

void showWarnings(const std::vector<std::string>& warnings, QWidget* parent)
{
    if (warnings.empty()) return;
    QStringList lines;
    for (const std::string& warning : warnings)
        lines << QString::fromStdString(warning);
    QMessageBox::warning(parent, "Verilog warnings", lines.join("\n"));
}

bool writeFile(const QString& path, const std::string& code)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    return file.write(QByteArray::fromStdString(code)) == static_cast<qint64>(code.size());
}

bool exportVerilog(const Project& project, QWidget* parent)
{
    const VerilogResult result = generateVerilog(project);
    showWarnings(result.warnings, parent);

    QDir().mkpath(verilogOutputDirectory);
    const QString path = verilogOutputDirectory + "/" + QString::fromStdString(project.name) + ".v";
    if (writeFile(path, result.code)) return true;

    QMessageBox::critical(parent, "Save failed", "Could not write " + path);
    return false;
}

QString toWslPath(const QString& windowsPath)
{
    const QString drive = windowsPath.left(1).toLower();
    return "/mnt/" + drive + windowsPath.mid(2);
}

QString inOutputDirectory(const QString& command)
{
    return "cd '" + toWslPath(verilogOutputDirectory) + "' && " + command;
}

QString withToolchain(const QString& command)
{
    return "source " + toolchainEnvironment + " && " + inOutputDirectory(command);
}

QString synthesizeScript(const Project& project)
{
    const QString topModule = QString::fromStdString(moduleName(project.name));
    const QString verilogFile = QString::fromStdString(project.name) + ".v";
    return withToolchain("yosys -Q -p 'synth_xilinx -flatten -abc9 -arch xc7 -top " + topModule
                         + "; write_json top.json' '" + verilogFile + "'");
}

QString implementScript(const Project&)
{
    return withToolchain("nextpnr-xilinx --chipdb " + chipDatabase + " --xdc " + constraintFile
                         + " --json top.json --fasm top.fasm");
}

QString bitstreamScript(const Project&)
{
    return withToolchain("fasm2frames --part " + fpgaPart + " --db-root " + deviceDatabase + " top.fasm > top.frames"
                         + " && xc7frames2bit --part_file " + deviceDatabase + "/" + fpgaPart + "/part.yaml"
                         + " --part_name " + fpgaPart + " --frm_file top.frames --output_file top.bit");
}

QString waitForBoardScript()
{
    return "for attempt in $(seq " + QString::number(boardWaitAttempts) + "); do lsusb -d " + boardUsbId
           + " > /dev/null && break; sleep 0.5; done";
}

QString programScript(const Project&)
{
    return waitForBoardScript() + "; " + inOutputDirectory("openFPGALoader -b " + boardName + " top.bit");
}

struct ToolStage
{
    QString name;
    std::function<QString(const Project&)> script;
    bool runAsRoot;
    bool attachesBoard;
};

const std::vector<ToolStage>& toolStages()
{
    static const std::vector<ToolStage> stages{
        { "Synthesize", synthesizeScript, false, false },
        { "Implement", implementScript, false, false },
        { "Generate Bitstream", bitstreamScript, false, false },
        { "Program", programScript, true, true },
        };
    return stages;
}

const QString verilogStageName = "Generate Verilog";

QString lastLines(const QString& output, int count)
{
    const QStringList lines = output.trimmed().split('\n');
    return lines.mid(std::max(0, static_cast<int>(lines.size()) - count)).join('\n');
}

void showStageFailure(QWidget* parent, const QString& stageName, const QString& output)
{
    QMessageBox box(QMessageBox::Critical, stageName + " failed", lastLines(output, failureSummaryLines),
                    QMessageBox::Ok, parent);
    box.setDetailedText(output);
    box.exec();
}

QStringList wslArguments(const ToolStage& stage, const Project& project)
{
    QStringList arguments;
    if (stage.runAsRoot) arguments << "-u" << "root";
    arguments << "-e" << "bash" << "-lc" << stage.script(project);
    return arguments;
}

QStringList attachBoardArguments()
{
    return { "attach", "--wsl", "--hardware-id", boardUsbId };
}

using ProcessFinished = std::function<void(bool succeeded, const QString& output)>;

void runProcess(QObject* owner, const QString& program, const QStringList& arguments, ProcessFinished onFinished)
{
    auto* process = new QProcess(owner);
    process->setProcessChannelMode(QProcess::MergedChannels);

    QObject::connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), owner,
                     [process, onFinished](int exitCode, QProcess::ExitStatus exitStatus) {
                         onFinished(exitStatus == QProcess::NormalExit && exitCode == 0, QString::fromLocal8Bit(process->readAll()));
                         process->deleteLater();
                     });

    QObject::connect(process, &QProcess::errorOccurred, owner,
                     [process, program, onFinished](QProcess::ProcessError error) {
                         if (error != QProcess::FailedToStart) return;
                         onFinished(false, program + ": " + process->errorString());
                         process->deleteLater();
                     });

    process->start(program, arguments);
}

const ToolStage& toolStageAt(int stageIndex)
{
    return toolStages()[stageIndex - 1];
}
}

Pipeline::Pipeline(const Project& project, QWidget* window)
    : project(project)
    , window(window)
    , statuses(toolStages().size() + 1, StageStatus::Pending)
{
}

int Pipeline::stageCount() const
{
    return static_cast<int>(statuses.size());
}

QString Pipeline::stageName(int stageIndex) const
{
    return stageIndex == 0 ? verilogStageName : toolStageAt(stageIndex).name;
}

StageStatus Pipeline::stageStatus(int stageIndex) const
{
    return statuses[stageIndex];
}

bool Pipeline::isRunning() const
{
    return std::find(statuses.begin(), statuses.end(), StageStatus::Running) != statuses.end();
}

bool Pipeline::isAvailable() const
{
    return !project.isSimulation();
}

bool Pipeline::canRun(int stageIndex) const
{
    if (isRunning() || !isAvailable()) return false;
    return std::all_of(statuses.begin(), statuses.begin() + stageIndex,
                       [](StageStatus status) { return status == StageStatus::Succeeded; });
}

void Pipeline::runStage(int stageIndex, StageFinished onFinished)
{
    if (!canRun(stageIndex)) return;
    if (stageIndex == 0 && beforeRun) beforeRun();
    startStage(stageIndex);
    if (stageIndex == 0) runVerilogStage(onFinished);
    else runToolStage(stageIndex, onFinished);
}

void Pipeline::runAll()
{
    runAllFrom(0);
}

void Pipeline::reset()
{
    std::fill(statuses.begin(), statuses.end(), StageStatus::Pending);
    notifyStatusChanged();
}

void Pipeline::onBeforeRun(StatusChanged callback)
{
    beforeRun = std::move(callback);
}

void Pipeline::onStatusChanged(StatusChanged callback)
{
    statusChangedCallbacks.push_back(std::move(callback));
}

void Pipeline::startStage(int stageIndex)
{
    std::fill(statuses.begin() + stageIndex, statuses.end(), StageStatus::Pending);
    statuses[stageIndex] = StageStatus::Running;
    notifyStatusChanged();
}

void Pipeline::finishStage(int stageIndex, bool succeeded, const QString& output, const StageFinished& onFinished)
{
    statuses[stageIndex] = succeeded ? StageStatus::Succeeded : StageStatus::Failed;
    notifyStatusChanged();
    if (!succeeded && stageIndex > 0) showStageFailure(window, stageName(stageIndex), output);
    if (onFinished) onFinished(succeeded);
}

void Pipeline::runVerilogStage(const StageFinished& onFinished)
{
    finishStage(0, exportVerilog(project, window), QString(), onFinished);
}

void Pipeline::runToolStage(int stageIndex, const StageFinished& onFinished)
{
    if (!toolStageAt(stageIndex).attachesBoard)
    {
        runWslStage(stageIndex, QString(), onFinished);
        return;
    }
    runProcess(window, "usbipd", attachBoardArguments(),
               [this, stageIndex, onFinished](bool, const QString& attachOutput) {
                   runWslStage(stageIndex, attachOutput, onFinished);
               });
}

void Pipeline::runWslStage(int stageIndex, const QString& earlierOutput, const StageFinished& onFinished)
{
    runProcess(window, "wsl", wslArguments(toolStageAt(stageIndex), project),
               [this, stageIndex, earlierOutput, onFinished](bool succeeded, const QString& output) {
                   finishStage(stageIndex, succeeded, earlierOutput + output, onFinished);
               });
}

void Pipeline::runAllFrom(int stageIndex)
{
    runStage(stageIndex, [this, stageIndex](bool succeeded) {
        if (succeeded && stageIndex + 1 < stageCount()) runAllFrom(stageIndex + 1);
    });
}

void Pipeline::notifyStatusChanged()
{
    for (const StatusChanged& callback : statusChangedCallbacks)
        callback();
}