#include "00_MenuBar.h"

void buildMenuBar(QMenuBar* menuBar, const Project& project)
{
    buildFileMenu(menuBar);
    buildEditMenu(menuBar);
    buildToolsMenu(menuBar, project);
    buildHelpMenu(menuBar);
}
