#pragma once

#include <QStringList>
#include <optional>
#include <string>
#include "02_BackEnd/00_ClassStructures/07_StateMachine.h"

class QWidget;

struct StateEdit
{
    std::string name;
    std::string outputs;
    NoMatchRule noMatch;
    bool isStart;
    bool isDefault;
};

struct TransitionEdit
{
    std::string condition;
    std::string outputs;
};

std::optional<StateEdit> editStateDialog(QWidget* parent, const FsmState& state, const QStringList& outputNames,
                                         bool isStart, bool isDefault);
std::optional<TransitionEdit> editTransitionDialog(QWidget* parent, const FsmTransition& transition, const QString& title,
                                                   const QStringList& inputNames, const QStringList& outputNames);
