#include "06_Node.h"
#include <numeric>
#include "00_Project.h"

namespace
{
struct Terminal
{
    Endpoint endpoint;
    Point position;
};

class WireGroups
{
public:
    explicit WireGroups(int count)
        : parent(count)
    {
        std::iota(parent.begin(), parent.end(), 0);
    }

    int root(int index)
    {
        while (parent[index] != index)
            index = parent[index] = parent[parent[index]];
        return index;
    }

    void join(int a, int b)
    {
        parent[root(a)] = root(b);
    }

private:
    std::vector<int> parent;
};

WireGroups groupConnectedWires(const std::vector<Wire>& wires)
{
    const int count = static_cast<int>(wires.size());
    WireGroups groups(count);
    for (int a = 0; a < count; ++a)
        for (int b = a + 1; b < count; ++b)
            if (wires[a].connectsTo(wires[b])) groups.join(a, b);
    return groups;
}

std::vector<Terminal> collectTerminals(const std::vector<Instance>& instances, const std::vector<Port>& ports)
{
    std::vector<Terminal> terminals;
    for (const Instance& instance : instances)
    {
        if (!instance.definition) continue;
        for (const Pin& pin : instance.definition->pins)
            terminals.push_back({ { EndpointKind::GatePin, instance.name, pin.name, pin.type },
                                 instance.position + pin.offset });
    }
    for (const Port& port : ports)
        terminals.push_back({ { EndpointKind::BoardPort, port.name, "", port.direction }, port.position });
    return terminals;
}

int wireEndingAt(const std::vector<Wire>& wires, Point position)
{
    for (int i = 0; i < static_cast<int>(wires.size()); ++i)
        if (wires[i].endsAt(position)) return i;
    return -1;
}
}

bool Endpoint::isDriver() const
{
    if (kind == EndpointKind::BoardPort) return type == PinType::Input;
    return type == PinType::Output;
}

std::string Endpoint::label() const
{
    return kind == EndpointKind::BoardPort ? ownerName : ownerName + "." + pinName;
}

std::vector<Endpoint> Node::drivers() const
{
    std::vector<Endpoint> found;
    for (const Endpoint& endpoint : endpoints)
        if (endpoint.isDriver()) found.push_back(endpoint);
    return found;
}

std::vector<Node> Node::buildAll(const Project& project)
{
    return buildAll(project.instances, project.wires, project.ports);
}

std::vector<Node> Node::buildAll(const std::vector<Instance>& instances, const std::vector<Wire>& wires,
                                 const std::vector<Port>& ports)
{
    WireGroups groups = groupConnectedWires(wires);

    std::vector<Node> nodes;
    std::vector<int> nodeOfRoot(wires.size(), -1);
    for (int i = 0; i < static_cast<int>(wires.size()); ++i)
    {
        int& nodeIndex = nodeOfRoot[groups.root(i)];
        if (nodeIndex < 0)
        {
            nodeIndex = static_cast<int>(nodes.size());
            nodes.emplace_back();
            nodes.back().name = "N" + std::to_string(nodes.size());
        }
        nodes[nodeIndex].wireIndices.push_back(i);
    }

    for (const Terminal& terminal : collectTerminals(instances, ports))
    {
        const int wireIndex = wireEndingAt(wires, terminal.position);
        if (wireIndex >= 0) nodes[nodeOfRoot[groups.root(wireIndex)]].endpoints.push_back(terminal.endpoint);
    }
    return nodes;
}