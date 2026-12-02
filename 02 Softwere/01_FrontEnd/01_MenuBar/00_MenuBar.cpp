#include "00_MenuBar.h"

void buildMenuBar(QMenuBar* menuBar, Project& project, Canvas* canvas, Pipeline& pipeline)
{
    buildFileMenu(menuBar, project, canvas, pipeline);
    buildEditMenu(menuBar, project, canvas);
    buildToolsMenu(menuBar, pipeline);
    buildHelpMenu(menuBar);
}