#pragma once

#include <optional>
#include <string>
#include <vector>
#include "02_Definition.h"

inline const std::string simulationLibraryName = "Simulation";

enum class PeripheralType
{
    Button,
    Switch,
    Led,
    SevenSegment,
    SignalGenerator,
    SignalReader
};

const std::vector<PeripheralType>& allPeripheralTypes();
std::string peripheralName(PeripheralType type);
std::optional<PeripheralType> peripheralTypeOf(const std::string& definitionId);
Definition makePeripheral(PeripheralType type);
