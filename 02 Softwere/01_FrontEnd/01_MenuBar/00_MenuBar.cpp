#include "00_MenuBar.h"

void buildMenuBar(QMenuBar* menuBar, Project& project, Canvas* canvas)
{
    buildFileMenu(menuBar);
    buildEditMenu(menuBar, project, canvas);
    buildToolsMenu(menuBar, project);
    buildHelpMenu(menuBar);
}