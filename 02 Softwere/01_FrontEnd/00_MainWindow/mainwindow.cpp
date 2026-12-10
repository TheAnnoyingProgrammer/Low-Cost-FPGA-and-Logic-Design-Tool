#include "mainwindow.h"
#include "01_Workspace.h"
#include "../01_MenuBar/00_MenuBar.h"
#include "../03_ComponentBar/00_ComponentBar.h"
#include "../04_PipelineBar/00_PipelineBar.h"
#include "../05_SimulationBar/00_SimulationBar.h"
#include <QToolBar>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , workspace(std::make_unique<Workspace>(project, this))
    , pipeline(project, this)
{
    setWindowTitle("BuddyBoard IDE");
    setCentralWidget(workspace->widget());
    pipeline.onBeforeRun([this]() { workspace->commitLevels(); });

    QToolBar* componentBar = addToolBar("Components");
    buildComponentBar(componentBar, *workspace);
    buildPipelineBar(componentBar, pipeline);
    buildSimulationBar(componentBar, *workspace);

    buildMenuBar(menuBar(), *workspace, pipeline);
}

MainWindow::~MainWindow()
{
    workspace.reset();
}