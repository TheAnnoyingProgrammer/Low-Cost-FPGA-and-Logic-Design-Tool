#pragma once

#include <map>
#include <string>
#include <vector>
#include "01_Library.h"
#include "03_Instance.h"
#include "04_Wire.h"
#include "07_StateMachine.h"

inline const std::string modulesLibraryName = "Modules";

class Project
{
public:
    Project();

    static Project makeModule(const std::string& name, int inputCount, int outputCount);
    static Project makeStateMachine(const std::string& name, int inputCount, int outputCount);
    static Project makeSimulation();
    static Project fromDefinition(const Definition& module, const Project& parent);

    std::string name;
    std::string filePath;
    DocumentKind kind = DocumentKind::Project;
    double boardWidth = BoardLayout::ProjectWidth;
    double storedHeight = 0.0;
    StateMachine machine;

    std::vector<std::string> libraryPaths;
    std::map<std::string, Library> libraries;
    std::vector<Instance> instances;
    std::vector<Wire> wires;
    std::vector<Port> ports;

    void addLibrary(const Library& library);
    const Definition* findDefinition(const std::string& definitionId) const;
    Instance* place(const std::string& definitionId, Point position);
    void addWire(Point start, Point end);
    void resolveDefinitions();
    void syncInstanceCounters();

    bool isModuleLike() const;
    bool isStateMachine() const;
    bool isSimulation() const;
    int dataInputCount() const;
    void syncMachineSignals();
    double boardHeight() const;
    double minimumBoardWidth() const;
    double minimumBoardHeight() const;
    int portCount(PinType direction) const;
    void setDefaultPorts(int inputCount, int outputCount);
    bool addPort(PinType direction);
    bool removePort(PinType direction);
    bool renamePort(int portIndex, const std::string& newName);
    bool hasPortNamed(const std::string& portName) const;
    void layoutPorts();

    Definition toModuleDefinition() const;
    void storeModule(const Definition& module);
    void mergeModulesFrom(const Project& other);
    std::vector<const Definition*> modules() const;
    bool isModuleNameTaken(const std::string& moduleName) const;
    std::string uniqueModuleName(const std::string& baseName) const;
    bool renameModule(const std::string& oldName, const std::string& newName);
    bool createVariant(int instanceIndex, const std::string& variantName);

private:
    void resolve(std::vector<Instance>& targets) const;
    std::string nextInstanceName(const std::string& definitionName);

    std::map<std::string, int> instanceCounters;
};