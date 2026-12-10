#include "08_Peripheral.h"

namespace
{
const double pinSpacing = 40.0;
const double smallSize = 80.0;
const double generatorWidth = 160.0;
const double readerWidth = 320.0;
const double segmentWidth = 160.0;
const std::string segmentPinNames = "abcdefg";
const std::string inputPinName = "A";
const std::string outputPinName = "Y";

Definition makeShell(PeripheralType type, double width, double height)
{
    Definition peripheral = Definition::makeCustom(peripheralName(type));
    peripheral.symbol = { width, height, peripheral.name };
    return peripheral;
}

Definition makeSource(PeripheralType type, double width)
{
    Definition source = makeShell(type, width, smallSize);
    source.pins.push_back({ outputPinName, PinType::Output, { width, smallSize / 2 } });
    return source;
}

Definition makeSink(PeripheralType type, double width)
{
    Definition sink = makeShell(type, width, smallSize);
    sink.pins.push_back({ inputPinName, PinType::Input, { 0.0, smallSize / 2 } });
    return sink;
}

Definition makeSevenSegment()
{
    const double height = pinSpacing * static_cast<double>(segmentPinNames.size());
    Definition display = makeShell(PeripheralType::SevenSegment, segmentWidth, height);
    for (size_t i = 0; i < segmentPinNames.size(); ++i)
        display.pins.push_back({ std::string(1, segmentPinNames[i]), PinType::Input, { 0.0, pinSpacing / 2 + pinSpacing * static_cast<double>(i) } });
    return display;
}
}

const std::vector<PeripheralType>& allPeripheralTypes()
{
    static const std::vector<PeripheralType> types{ PeripheralType::Button, PeripheralType::Switch, PeripheralType::Led,
                                                    PeripheralType::SevenSegment, PeripheralType::SignalGenerator,
                                                    PeripheralType::SignalReader };
    return types;
}

std::string peripheralName(PeripheralType type)
{
    switch (type)
    {
    case PeripheralType::Button:          return "Button";
    case PeripheralType::Switch:          return "Switch";
    case PeripheralType::Led:             return "LED";
    case PeripheralType::SevenSegment:    return "7-Segment";
    case PeripheralType::SignalGenerator: return "Signal Generator";
    case PeripheralType::SignalReader:    return "Signal Reader";
    }
    return "Unknown";
}

std::optional<PeripheralType> peripheralTypeOf(const std::string& definitionId)
{
    for (PeripheralType type : allPeripheralTypes())
        if (definitionId == simulationLibraryName + ":" + peripheralName(type)) return type;
    return std::nullopt;
}

Definition makePeripheral(PeripheralType type)
{
    switch (type)
    {
    case PeripheralType::Button:          return makeSource(type, smallSize);
    case PeripheralType::Switch:          return makeSource(type, smallSize);
    case PeripheralType::Led:             return makeSink(type, smallSize);
    case PeripheralType::SevenSegment:    return makeSevenSegment();
    case PeripheralType::SignalGenerator: return makeSource(type, generatorWidth);
    case PeripheralType::SignalReader:    return makeSink(type, readerWidth);
    }
    return makeShell(type, smallSize, smallSize);
}
