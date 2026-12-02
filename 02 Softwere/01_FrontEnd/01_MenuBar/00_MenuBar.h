#pragma once

class QMenuBar;
class Project;
class Canvas;
class Pipeline;

void buildFileMenu(QMenuBar* menuBar, Project& project, Canvas* canvas, Pipeline& pipeline);
void buildEditMenu(QMenuBar* menuBar, Project& project, Canvas* canvas);
void buildToolsMenu(QMenuBar* menuBar, Pipeline& pipeline);
void buildHelpMenu(QMenuBar* menuBar);

void buildMenuBar(QMenuBar* menuBar, Project& project, Canvas* canvas, Pipeline& pipeline);