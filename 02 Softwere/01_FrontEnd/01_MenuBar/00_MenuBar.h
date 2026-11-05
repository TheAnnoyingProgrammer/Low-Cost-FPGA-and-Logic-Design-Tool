#pragma once

class QMenuBar;
class Project;
class Canvas;

void buildFileMenu(QMenuBar* menuBar);
void buildEditMenu(QMenuBar* menuBar, Project& project, Canvas* canvas);
void buildToolsMenu(QMenuBar* menuBar, const Project& project);
void buildHelpMenu(QMenuBar* menuBar);

void buildMenuBar(QMenuBar* menuBar, Project& project, Canvas* canvas);