#pragma once

#include <optional>
#include "02_BackEnd/00_ClassStructures/05_Support.h"

class QWidget;

std::optional<SignalSettings> editSignalDialog(QWidget* parent, const SignalSettings& current);
