#pragma once

#include <QStringList>
#include <QWidget>
#include <vector>
#include "02_BackEnd/01_VerilogProcessing/00_Pipeline.h"

class QTimer;

class StageProgressBar : public QWidget
{
public:
    explicit StageProgressBar(const QStringList& sectionNames, QWidget* parent = nullptr);

    void setSectionStatus(int sectionIndex, StageStatus status);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QStringList sectionNames;
    std::vector<StageStatus> sectionStatuses;
    QTimer* shimmerTimer;
    double shimmerPhase = 0.0;

    QRectF sectionRect(int sectionIndex) const;
    bool anySectionRunning() const;
    void updateShimmerTimer();
    void advanceShimmer();
    void paintSection(QPainter& painter, int sectionIndex) const;
    void paintShimmer(QPainter& painter, const QRectF& section) const;
};