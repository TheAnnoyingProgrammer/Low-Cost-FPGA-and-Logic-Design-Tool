#include "00_MenuBar.h"
#include <QAction>
#include <QMenu>
#include <QMenuBar>
#include <functional>
#include <vector>
#include "02_BackEnd/01_VerilogProcessing/00_Pipeline.h"

namespace
{
QAction* addPipelineAction(QMenu* menu, const QString& text, std::function<void()> handler)
{
    QAction* action = menu->addAction(text);
    QObject::connect(action, &QAction::triggered, menu, std::move(handler));
    return action;
}

void updatePipelineActions(const std::vector<QAction*>& actions, const Pipeline& pipeline)
{
    for (int i = 0; i < static_cast<int>(actions.size()); ++i)
        actions[i]->setEnabled(pipeline.canRun(i));
}
}

void buildToolsMenu(QMenuBar* menuBar, Pipeline& pipeline)
{
    QMenu* menu = menuBar->addMenu("Tools");

    std::vector<QAction*> actions;
    for (int stageIndex = 0; stageIndex < pipeline.stageCount(); ++stageIndex)
        actions.push_back(addPipelineAction(menu, pipeline.stageName(stageIndex),
                                            [&pipeline, stageIndex]() { pipeline.runStage(stageIndex); }));

    updatePipelineActions(actions, pipeline);
    pipeline.onStatusChanged([actions, &pipeline]() { updatePipelineActions(actions, pipeline); });
}