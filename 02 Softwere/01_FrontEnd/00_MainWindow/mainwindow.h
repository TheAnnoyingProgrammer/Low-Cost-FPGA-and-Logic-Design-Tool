#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <memory>
#include "02_BackEnd/00_ClassStructures/00_Project.h"
#include "02_BackEnd/01_VerilogProcessing/00_Pipeline.h"

class Workspace;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private:
    Project project;
    std::unique_ptr<Workspace> workspace;
    Pipeline pipeline;
};

#endif // MAINWINDOW_H