#include "00_SimulationBar.h"
#include <QAction>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QToolBar>
#include <memory>
#include <optional>
#include "01_FrontEnd/00_MainWindow/01_Workspace.h"
#include "01_FrontEnd/02_Canvas/00_Canvas.h"
#include "02_BackEnd/02_Simulation/00_Simulator.h"

namespace
{
const int frameMilliseconds = 16;
const double millisecondsPerSecond = 1000.0;
const int contentLeftMargin = 8;
const int contentRightMargin = 4;
const int contentSpacing = 10;
const int runButtonHeight = 26;
const int runButtonMinimumWidth = 110;
const int timeDecimals = 1;
const QString runText = "RUN";
const QString stopText = "STOP";

const QString runButtonStyle = R"(
QPushButton {
    background: #16A34A; color: white; border: none; border-radius: 7px;
    font-weight: 600; letter-spacing: 1px; padding: 0 16px;
}
QPushButton:hover { background: #15803D; }
QPushButton:pressed { background: #166534; }
)";

const QString stopButtonStyle = R"(
QPushButton {
    background: #DC2626; color: white; border: none; border-radius: 7px;
    font-weight: 600; letter-spacing: 1px; padding: 0 16px;
}
QPushButton:hover { background: #B91C1C; }
QPushButton:pressed { background: #991B1B; }
)";

struct SimulationState
{
    Workspace& workspace;
    QAction* content = nullptr;
    QPushButton* runButton = nullptr;
    QLabel* timeLabel = nullptr;
    QTimer* timer = nullptr;
    QElapsedTimer clock;
    std::unique_ptr<Simulator> simulator;
    Canvas* canvas = nullptr;
};

bool isRunning(const SimulationState& state)
{
    return state.simulator != nullptr;
}

void showRunState(SimulationState& state)
{
    const bool running = isRunning(state);
    state.runButton->setText(running ? stopText : runText);
    state.runButton->setStyleSheet(running ? stopButtonStyle : runButtonStyle);
    state.timeLabel->setText(running ? QString::number(state.simulator->time(), 'f', timeDecimals) + " s" : QString());
}

void handlePress(SimulationState& state, int instanceIndex, bool pressed)
{
    if (!isRunning(state)) return;
    const Project& project = state.canvas->editedProject();
    if (instanceIndex < 0 || instanceIndex >= static_cast<int>(project.instances.size())) return;

    const std::optional<PeripheralType> type = peripheralTypeOf(project.instances[instanceIndex].definitionId);
    if (type == PeripheralType::Button)
        state.simulator->setInputLevel(instanceIndex, pressed);
    else if (type == PeripheralType::Switch && pressed)
        state.simulator->setInputLevel(instanceIndex, !state.simulator->inputLevel(instanceIndex));
    state.canvas->refreshSimulation();
}

void startSimulation(const std::shared_ptr<SimulationState>& state)
{
    state->workspace.commitLevels();
    state->workspace.dropModuleLevels();
    state->canvas = state->workspace.mainCanvas();
    state->simulator = std::make_unique<Simulator>(state->canvas->editedProject());
    state->canvas->onInstancePressed([state](int instanceIndex, bool pressed) { handlePress(*state, instanceIndex, pressed); });
    state->canvas->showSimulation(state->simulator.get());
    state->clock.start();
    state->timer->start();
    showRunState(*state);
}

void stopSimulation(SimulationState& state)
{
    state.timer->stop();
    if (state.canvas)
    {
        state.canvas->showSimulation(nullptr);
        state.canvas->onInstancePressed({});
    }
    state.canvas = nullptr;
    state.simulator.reset();
    showRunState(state);
}

void advanceSimulation(SimulationState& state)
{
    if (!isRunning(state)) return;
    state.simulator->advance(static_cast<double>(state.clock.restart()) / millisecondsPerSecond);
    state.canvas->refreshSimulation();
    showRunState(state);
}

void toggleSimulation(const std::shared_ptr<SimulationState>& state)
{
    if (isRunning(*state)) stopSimulation(*state);
    else startSimulation(state);
}

void followDocument(SimulationState& state)
{
    if (isRunning(state)) stopSimulation(state);
    state.content->setVisible(state.workspace.mainProject().isSimulation());
}

QPushButton* makeRunButton(QWidget* parent)
{
    auto* button = new QPushButton(runText, parent);
    button->setStyleSheet(runButtonStyle);
    button->setCursor(Qt::PointingHandCursor);
    button->setFixedHeight(runButtonHeight);
    button->setMinimumWidth(runButtonMinimumWidth);
    return button;
}

QWidget* makeBarContent(QWidget* parent, QLabel* timeLabel, QPushButton* runButton)
{
    auto* content = new QWidget(parent);
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* layout = new QHBoxLayout(content);
    layout->setContentsMargins(contentLeftMargin, 0, contentRightMargin, 0);
    layout->setSpacing(contentSpacing);
    layout->addStretch(1);
    layout->addWidget(timeLabel, 0, Qt::AlignVCenter);
    layout->addWidget(runButton);
    return content;
}
}

void buildSimulationBar(QToolBar* bar, Workspace& workspace)
{
    auto state = std::make_shared<SimulationState>(SimulationState{ workspace });
    state->timeLabel = new QLabel(bar);
    state->runButton = makeRunButton(bar);
    state->content = bar->addWidget(makeBarContent(bar, state->timeLabel, state->runButton));
    state->timer = new QTimer(bar);
    state->timer->setTimerType(Qt::PreciseTimer);
    state->timer->setInterval(frameMilliseconds);

    QObject::connect(state->timer, &QTimer::timeout, bar, [state]() { advanceSimulation(*state); });
    QObject::connect(state->runButton, &QPushButton::clicked, bar, [state]() { toggleSimulation(state); });
    workspace.onCurrentChanged([state]() { followDocument(*state); });
    followDocument(*state);
}
