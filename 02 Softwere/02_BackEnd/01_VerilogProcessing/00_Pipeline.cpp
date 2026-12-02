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

std::string unconnectedNetName(const Instance& instance, const Pin& pin)
{
    return instance.name + "_" + pin.name;
}

int countPorts(const Project& project, PinType direction)
{
    int count = 0;
    for (const Port& port : project.ports)
        if (port.direction == direction) ++count;
    return count;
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

void collectNodeWarnings(const std::vector<Node>& nodes, std::vector<std::string>& warnings)
{
    for (const Node& node : nodes)
    {
        const std::vector<Endpoint> drivers = node.drivers();
        if (drivers.size() > 1)
        {
            std::string message = node.name + " has " + std::to_string(drivers.size()) + " drivers:";
            for (const Endpoint& driver : drivers) message += " " + driver.label();
            warnings.push_back(message);
        }
        if (!drivers.empty()) continue;
        for (const Endpoint& endpoint : node.endpoints)
            warnings.push_back(endpoint.label() + " is on " + node.name + ", which has no driver");
    }
}

void writeHeader(std::ostringstream& out, const Project& project)
{
    out << "module " << moduleName(project.name) << " (\n"
        << indent << "input  wire [" << countPorts(project, PinType::Input) - 1 << ":0] X,\n"
        << indent << "output wire [" << countPorts(project, PinType::Output) - 1 << ":0] Y\n"
        << ");\n\n";
}

void writeNetDeclarations(std::ostringstream& out, const Project& project, const std::vector<Node>& nodes,
                          const std::map<PinKey, const Node*>& nodeOf)
{
    for (const Node& node : nodes)
        out << indent << "wire " << node.name << ";\n";
    for (const Instance& instance : project.instances)
        if (instance.definition && instance.definition->isBuiltIn())
            for (const Pin& pin : instance.definition->pins)
                if (!findNode(nodeOf, instance.name, pin.name))
                    out << indent << "wire " << unconnectedNetName(instance, pin) << ";\n";
    out << "\n";
}

std::string netFor(const Instance& instance, const Pin& pin, const std::map<PinKey, const Node*>& nodeOf,
                   std::vector<std::string>& warnings)
{
    if (const Node* node = findNode(nodeOf, instance.name, pin.name)) return node->name;
    warnings.push_back(instance.name + "." + pin.name + " is not connected");
    return unconnectedNetName(instance, pin);
}

void writeGate(std::ostringstream& out, const Instance& instance, const std::map<PinKey, const Node*>& nodeOf,
               std::vector<std::string>& warnings)
{
    std::vector<std::string> outputs;
    std::vector<std::string> inputs;
    for (const Pin& pin : instance.definition->pins)
        (pin.type == PinType::Output ? outputs : inputs).push_back(netFor(instance, pin, nodeOf, warnings));

    out << indent << lowercase(toString(*instance.definition->gateType)) << " " << instance.name << " (";
    std::string separator;
    for (const std::string& net : outputs) { out << separator << net; separator = ", "; }
    for (const std::string& net : inputs) { out << separator << net; separator = ", "; }
    out << ");\n";
}

void writeGates(std::ostringstream& out, const Project& project, const std::map<PinKey, const Node*>& nodeOf,
                std::vector<std::string>& warnings)
{
    for (const Instance& instance : project.instances)
    {
        if (!instance.definition) continue;
        if (instance.definition->isBuiltIn()) writeGate(out, instance, nodeOf, warnings);
        else warnings.push_back(instance.name + " skipped: custom components are not supported yet");
    }
    out << "\n";
}

void writePortAssignments(std::ostringstream& out, const Project& project, const std::map<PinKey, const Node*>& nodeOf)
{
    for (const Port& port : project.ports)
    {
        const Node* node = findNode(nodeOf, port.name, "");
        if (!node) continue;
        if (port.direction == PinType::Input) out << indent << "assign " << node->name << " = " << port.name << ";\n";
        else out << indent << "assign " << port.name << " = " << node->name << ";\n";
    }
}

VerilogResult generateVerilog(const Project& project)
{
    VerilogResult result;
    const std::vector<Node> nodes = Node::buildAll(project);
    const std::map<PinKey, const Node*> nodeOf = mapEndpointsToNodes(nodes);

    std::ostringstream out;
    writeHeader(out, project);
    writeNetDeclarations(out, project, nodes, nodeOf);
    writeGates(out, project, nodeOf, result.warnings);
    writePortAssignments(out, project, nodeOf);
    out << "\nendmodule\n";

    collectNodeWarnings(nodes, result.warnings);
    result.code = out.str();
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

bool Pipeline::canRun(int stageIndex) const
{
    if (isRunning()) return false;
    return std::all_of(statuses.begin(), statuses.begin() + stageIndex,
                       [](StageStatus status) { return status == StageStatus::Succeeded; });
}

void Pipeline::runStage(int stageIndex, StageFinished onFinished)
{
    if (!canRun(stageIndex)) return;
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