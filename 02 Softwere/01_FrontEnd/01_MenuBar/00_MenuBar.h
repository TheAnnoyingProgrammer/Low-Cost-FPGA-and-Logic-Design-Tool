#pragma once

class QMenuBar;
class Pipeline;
class Workspace;

void buildFileMenu(QMenuBar* menuBar, Workspace& workspace, Pipeline& pipeline);
void buildEditMenu(QMenuBar* menuBar, Workspace& workspace);
void buildToolsMenu(QMenuBar* menuBar, Pipeline& pipeline);
void buildHelpMenu(QMenuBar* menuBar);

void buildMenuBar(QMenuBar* menuBar, Workspace& workspace, Pipeline& pipeline);