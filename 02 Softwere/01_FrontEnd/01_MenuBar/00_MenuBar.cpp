#include "00_MenuBar.h"

void buildMenuBar(QMenuBar* menuBar, Workspace& workspace, Pipeline& pipeline)
{
    buildFileMenu(menuBar, workspace, pipeline);
    buildEditMenu(menuBar, workspace);
    buildToolsMenu(menuBar, pipeline);
    buildHelpMenu(menuBar);
}