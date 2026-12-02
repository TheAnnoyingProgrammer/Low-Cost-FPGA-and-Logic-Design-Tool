#pragma once

#include <string>
#include <vector>
#include "05_Support.h"

enum class NoMatchRule
{
    Hold,
    GoToDefault
};

struct FsmState
{
    std::string name;
    Point position;
    std::string outputs;
    NoMatchRule noMatch = NoMatchRule::Hold;
};

struct FsmTransition
{
    int from = 0;
    int to = 0;
    std::string condition;
    std::string outputs;
};

class StateMachine
{
public:
    static constexpr char Low = '0';
    static constexpr char High = '1';
    static constexpr char Unset = '-';
    static constexpr double StateRadius = 40.0;

    std::vector<FsmState> states;
    std::vector<FsmTransition> transitions;
    int startState = -1;
    int defaultState = -1;

    int addState(const Point& position, int outputCount);
    void removeState(int stateIndex);
    int addTransition(int from, int to, int inputCount, int outputCount);
    void removeTransition(int transitionIndex);

    int effectiveDefaultState() const;
    bool isStateNameTaken(const std::string& stateName) const;
    std::string uniqueStateName() const;
    void resizeSignals(int inputCount, int outputCount);

    StateMachine extract(const std::vector<int>& stateIndices) const;
    std::vector<int> insert(const StateMachine& piece, const Point& offset);
};