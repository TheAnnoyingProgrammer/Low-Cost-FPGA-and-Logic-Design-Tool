#include "01_StageProgressBar.h"
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <algorithm>

namespace
{
const QColor pendingColor(0xE5, 0xE7, 0xEB);
const QColor runningColor(0x3B, 0x82, 0xF6);
const QColor succeededColor(0x22, 0xA0, 0x5B);
const QColor failedColor(0xE5, 0x48, 0x4D);

const double sectionGap = 4.0;
const int barHeight = 8;
const int minimumSectionWidth = 120;
const int shimmerIntervalMs = 16;
const double shimmerStep = 0.012;
const double shimmerWidthRatio = 0.35;

QColor colorFor(StageStatus status)
{
    switch (status)
    {
    case StageStatus::Running:   return runningColor;
    case StageStatus::Succeeded: return succeededColor;
    case StageStatus::Failed:    return failedColor;
    case StageStatus::Pending:   break;
    }
    return pendingColor;
}
}

StageProgressBar::StageProgressBar(const QStringList& sectionNames, QWidget* parent)
    : QWidget(parent)
    , sectionNames(sectionNames)
    , sectionStatuses(sectionNames.size(), StageStatus::Pending)
    , shimmerTimer(new QTimer(this))
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(barHeight);
    shimmerTimer->setInterval(shimmerIntervalMs);
    connect(shimmerTimer, &QTimer::timeout, this, [this]() { advanceShimmer(); });
}

void StageProgressBar::setSectionStatus(int sectionIndex, StageStatus status)
{
    if (sectionStatuses[sectionIndex] == status) return;
    sectionStatuses[sectionIndex] = status;
    updateShimmerTimer();
    update();
}

QSize StageProgressBar::sizeHint() const
{
    return { minimumSectionWidth * static_cast<int>(sectionNames.size()), barHeight };
}

QRectF StageProgressBar::sectionRect(int sectionIndex) const
{
    const int count = static_cast<int>(sectionNames.size());
    const double sectionWidth = (width() - sectionGap * (count - 1)) / count;
    return { (sectionWidth + sectionGap) * sectionIndex, 0.0, sectionWidth, static_cast<double>(height()) };
}

bool StageProgressBar::anySectionRunning() const
{
    return std::find(sectionStatuses.begin(), sectionStatuses.end(), StageStatus::Running) != sectionStatuses.end();
}

void StageProgressBar::updateShimmerTimer()
{
    if (anySectionRunning()) shimmerTimer->start();
    else shimmerTimer->stop();
}

void StageProgressBar::advanceShimmer()
{
    shimmerPhase += shimmerStep;
    if (shimmerPhase > 1.0) shimmerPhase -= 1.0;
    update();
}

void StageProgressBar::paintShimmer(QPainter& painter, const QRectF& section) const
{
    const double shimmerWidth = section.width() * shimmerWidthRatio;
    const double travel = section.width() + shimmerWidth;
    const double left = section.left() - shimmerWidth + travel * shimmerPhase;

    QLinearGradient gradient(left, 0.0, left + shimmerWidth, 0.0);
    gradient.setColorAt(0.0, QColor(255, 255, 255, 0));
    gradient.setColorAt(0.5, QColor(255, 255, 255, 90));
    gradient.setColorAt(1.0, QColor(255, 255, 255, 0));
    painter.fillRect(section, gradient);
}

void StageProgressBar::paintSection(QPainter& painter, int sectionIndex) const
{
    const QRectF section = sectionRect(sectionIndex);
    const double cornerRadius = section.height() / 2.0;

    QPainterPath shape;
    shape.addRoundedRect(section, cornerRadius, cornerRadius);

    painter.save();
    painter.setClipPath(shape);
    painter.fillPath(shape, colorFor(sectionStatuses[sectionIndex]));
    if (sectionStatuses[sectionIndex] == StageStatus::Running) paintShimmer(painter, section);
    painter.restore();
}

void StageProgressBar::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < static_cast<int>(sectionNames.size()); ++i)
        paintSection(painter, i);
}
