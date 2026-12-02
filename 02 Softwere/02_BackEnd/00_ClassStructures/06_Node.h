#pragma once

#include <string>
#include <vector>
#include "03_Instance.h"
#include "04_Wire.h"
#include "05_Support.h"

class Project;

enum class EndpointKind
{
    GatePin,
    BoardPort
};

struct Endpoint
{
    EndpointKind kind = EndpointKind::GatePin;
    std::string ownerName;
    std::string pinName;
    PinType type = PinType::Input;

    bool isDriver() const;
    std::string label() const;
};

class Node
{
public:
    static std::vector<Node> buildAll(const Project& project);
    static std::vector<Node> buildAll(const std::vector<Instance>& instances, const std::vector<Wire>& wires,
                                      const std::vector<Port>& ports);

    std::string name;
    std::vector<int> wireIndices;
    std::vector<Endpoint> endpoints;

    std::vector<Endpoint> drivers() const;
};