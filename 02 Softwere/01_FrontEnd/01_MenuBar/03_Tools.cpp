#include "00_MenuBar.h"
#include <QAction>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStringList>
#include <cctype>
#include <map>
#include <sstream>
#include "02_BackEnd/00_ClassStructures/00_Project.h"
#include "02_BackEnd/00_ClassStructures/06_Node.h"

namespace
{
const QString verilogOutputDirectory = "C:/Users/mahaq/Desktop/VerilogOut";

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

void exportVerilog(const Project& project, QWidget* parent)
{
    const VerilogResult result = generateVerilog(project);
    showWarnings(result.warnings, parent);

    QDir().mkpath(verilogOutputDirectory);
    const QString path = verilogOutputDirectory + "/" + QString::fromStdString(project.name) + ".v";
    if (!writeFile(path, result.code))
        QMessageBox::critical(parent, "Save failed", "Could not write " + path);
}
}

void buildToolsMenu(QMenuBar* menuBar, const Project& project)
{
    QMenu* menu = menuBar->addMenu("Tools");
    QAction* generateVerilogAction = menu->addAction("Generate Verilog");
    QObject::connect(generateVerilogAction, &QAction::triggered, menuBar, [&project, menuBar]() {
        exportVerilog(project, menuBar->window());
    });
}
