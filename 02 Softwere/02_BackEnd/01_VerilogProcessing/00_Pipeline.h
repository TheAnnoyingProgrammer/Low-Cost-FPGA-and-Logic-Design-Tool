#pragma once

#include <QString>
#include <functional>
#include <vector>

class QWidget;
class Project;

enum class StageStatus
{
    Pending,
    Running,
    Succeeded,
    Failed
};

class Pipeline
{
public:
    using StatusChanged = std::function<void()>;
    using StageFinished = std::function<void(bool succeeded)>;

    Pipeline(const Project& project, QWidget* window);

    int stageCount() const;
    QString stageName(int stageIndex) const;
    StageStatus stageStatus(int stageIndex) const;
    bool isRunning() const;
    bool isAvailable() const;
    bool canRun(int stageIndex) const;

    void runStage(int stageIndex, StageFinished onFinished = {});
    void runAll();
    void reset();

    void onStatusChanged(StatusChanged callback);
    void onBeforeRun(StatusChanged callback);

private:
    const Project& project;
    QWidget* window;
    std::vector<StageStatus> statuses;
    std::vector<StatusChanged> statusChangedCallbacks;
    StatusChanged beforeRun;

    void startStage(int stageIndex);
    void finishStage(int stageIndex, bool succeeded, const QString& output, const StageFinished& onFinished);
    void runVerilogStage(const StageFinished& onFinished);
    void runToolStage(int stageIndex, const StageFinished& onFinished);
    void runWslStage(int stageIndex, const QString& earlierOutput, const StageFinished& onFinished);
    void runAllFrom(int stageIndex);
    void notifyStatusChanged();
};