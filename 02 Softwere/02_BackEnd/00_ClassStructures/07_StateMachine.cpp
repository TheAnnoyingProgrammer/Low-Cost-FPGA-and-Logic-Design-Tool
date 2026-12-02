#include "07_StateMachine.h"
#include <algorithm>

namespace
{
const std::string stateNamePrefix = "S";

void resizePattern(std::string& pattern, int length)
{
    pattern.resize(static_cast<size_t>(std::max(length, 0)), StateMachine::Unset);
}

int shiftedIndex(int index, int removedIndex)
{
    if (index == removedIndex) return -1;
    return index > removedIndex ? index - 1 : index;
}
}

int StateMachine::addState(const Point& position, int outputCount)
{
    states.push_back({ uniqueStateName(), position, std::string(static_cast<size_t>(outputCount), Unset), NoMatchRule::Hold });
    const int stateIndex = static_cast<int>(states.size()) - 1;
    if (startState < 0) startState = stateIndex;
    return stateIndex;
}

void StateMachine::removeState(int stateIndex)
{
    if (stateIndex < 0 || stateIndex >= static_cast<int>(states.size())) return;

    transitions.erase(std::remove_if(transitions.begin(), transitions.end(),
                                     [stateIndex](const FsmTransition& transition) {
                                         return transition.from == stateIndex || transition.to == stateIndex;
                                     }),
                      transitions.end());
    for (FsmTransition& transition : transitions)
    {
        transition.from = shiftedIndex(transition.from, stateIndex);
        transition.to = shiftedIndex(transition.to, stateIndex);
    }

    states.erase(states.begin() + stateIndex);
    startState = shiftedIndex(startState, stateIndex);
    defaultState = shiftedIndex(defaultState, stateIndex);
    if (startState < 0 && !states.empty()) startState = 0;
}

int StateMachine::addTransition(int from, int to, int inputCount, int outputCount)
{
    transitions.push_back({ from, to, std::string(static_cast<size_t>(inputCount), Unset),
                           std::string(static_cast<size_t>(outputCount), Unset) });
    return static_cast<int>(transitions.size()) - 1;
}

void StateMachine::removeTransition(int transitionIndex)
{
    if (transitionIndex < 0 || transitionIndex >= static_cast<int>(transitions.size())) return;
    transitions.erase(transitions.begin() + transitionIndex);
}

int StateMachine::effectiveDefaultState() const
{
    return defaultState >= 0 ? defaultState : startState;
}

bool StateMachine::isStateNameTaken(const std::string& stateName) const
{
    return std::any_of(states.begin(), states.end(), [&stateName](const FsmState& state) { return state.name == stateName; });
}

std::string StateMachine::uniqueStateName() const
{
    for (int number = static_cast<int>(states.size());; ++number)
    {
        const std::string candidate = stateNamePrefix + std::to_string(number);
        if (!isStateNameTaken(candidate)) return candidate;
    }
}

StateMachine StateMachine::extract(const std::vector<int>& stateIndices) const
{
    StateMachine piece;
    std::vector<int> mapping(states.size(), -1);
    for (int stateIndex : stateIndices)
    {
        if (stateIndex < 0 || stateIndex >= static_cast<int>(states.size()) || mapping[stateIndex] >= 0) continue;
        mapping[stateIndex] = static_cast<int>(piece.states.size());
        piece.states.push_back(states[stateIndex]);
    }
    for (const FsmTransition& transition : transitions)
        if (mapping[transition.from] >= 0 && mapping[transition.to] >= 0)
            piece.transitions.push_back({ mapping[transition.from], mapping[transition.to], transition.condition, transition.outputs });
    return piece;
}

std::vector<int> StateMachine::insert(const StateMachine& piece, const Point& offset)
{
    std::vector<int> added;
    for (const FsmState& state : piece.states)
    {
        FsmState copy = state;
        if (isStateNameTaken(copy.name)) copy.name = uniqueStateName();
        copy.position = { state.position.x + offset.x, state.position.y + offset.y };
        states.push_back(copy);
        added.push_back(static_cast<int>(states.size()) - 1);
    }
    for (const FsmTransition& transition : piece.transitions)
        transitions.push_back({ added[transition.from], added[transition.to], transition.condition, transition.outputs });
    if (startState < 0 && !states.empty()) startState = 0;
    return added;
}

void StateMachine::resizeSignals(int inputCount, int outputCount)
{
    for (FsmState& state : states) resizePattern(state.outputs, outputCount);
    for (FsmTransition& transition : transitions)
    {
        resizePattern(transition.condition, inputCount);
        resizePattern(transition.outputs, outputCount);
    }
}