#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "02_BackEnd/00_ClassStructures/00_Project.h"
#include "02_BackEnd/00_ClassStructures/08_Peripheral.h"

struct LevelChange
{
    double time;
    bool level;
};

class Simulator
{
public:
    static constexpr double ReaderWindowSeconds = 4.0;
    static constexpr double MaximumStepSeconds = 0.1;
    static constexpr double MinimumFrequency = 0.1;
    static constexpr double MaximumFrequency = 1000.0;

    explicit Simulator(const Project& project);

    double time() const;
    void advance(double seconds);
    void setInputLevel(int instanceIndex, bool level);
    bool inputLevel(int instanceIndex) const;
    bool wireLevel(int wireIndex) const;
    bool pinLevel(int instanceIndex, const std::string& pinName) const;
    const std::vector<LevelChange>& readerHistory(int instanceIndex) const;

private:
    using PinKey = std::pair<std::string, std::string>;
    using PinNets = std::map<PinKey, int>;

    struct GateCell
    {
        GateType type;
        std::vector<int> inputs;
        int output;
    };

    struct MachineCell
    {
        StateMachine machine;
        int clock;
        int reset;
        std::vector<int> inputs;
        std::vector<int> outputs;
        int state;
        bool lastClock;
        std::vector<bool> outputLevels;
    };

    struct MachineStep
    {
        int state;
        std::vector<bool> outputLevels;
    };

    struct InputSource
    {
        int net;
        bool level;
    };

    struct Generator
    {
        int net;
        SignalSettings settings;
        long long tick;
    };

    struct Reader
    {
        int net;
        std::vector<LevelChange> history;
    };

    double now = 0.0;
    std::vector<int> netParent;
    std::vector<bool> levels;
    std::vector<int> wireNets;
    std::map<std::pair<int, std::string>, int> topPinNets;
    std::vector<GateCell> gates;
    std::vector<MachineCell> machines;
    std::map<int, InputSource> inputs;
    std::vector<Generator> generators;
    std::map<int, Reader> readers;
    std::vector<std::vector<int>> gateFanout;

    int newNet();
    int netRoot(int net);
    void joinNets(int first, int second);
    int pinNet(PinNets& pinNets, const std::string& owner, const std::string& pin);
    PinNets connectCircuit(const std::vector<Instance>& instances, const std::vector<Wire>& wires,
                           const std::vector<Port>& ports, const std::map<std::string, int>& portNets,
                           std::vector<int>* circuitWireNets);
    void addInstance(const Instance& instance, PinNets& pinNets, int depth);
    void addGate(const Instance& instance, PinNets& pinNets);
    void addMachine(const Instance& instance, PinNets& pinNets);
    void addModule(const Instance& instance, PinNets& pinNets, int depth);
    void addPeripheral(int instanceIndex, const Instance& instance, PeripheralType type, PinNets& pinNets);
    void resolveNets();
    void buildFanout();

    void drive(int net, bool level, std::vector<int>& pending);
    void driveInitialLevels();
    bool evaluateGate(const GateCell& gate) const;
    void settle(std::vector<int> pending);
    void settleAll();
    void settleAndClock(std::vector<int> pending);
    bool clockMachines(std::vector<int>& pending);
    bool conditionMatches(const MachineCell& cell, const std::string& condition) const;
    MachineStep nextStep(const MachineCell& cell) const;
    std::vector<bool> resolvedOutputs(const MachineCell& cell, const std::string& primary, const std::string& fallback,
                                      bool unsetIsLow) const;

    static double tickRate(const SignalSettings& settings);
    static bool generatorLevel(const Generator& generator);
    double nextEdgeTime(const Generator& generator) const;
    void recordReaders();
    void trimReaders();
};
