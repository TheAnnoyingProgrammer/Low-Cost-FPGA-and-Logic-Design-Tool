#pragma once

class QMenuBar;
class Project;

void buildFileMenu(QMenuBar* menuBar);
void buildEditMenu(QMenuBar* menuBar);
void buildToolsMenu(QMenuBar* menuBar, const Project& project);
void buildHelpMenu(QMenuBar* menuBar);

void buildMenuBar(QMenuBar* menuBar, const Project& project);
