#include "00_PipelineBar.h"
#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QPushButton>
#include <QToolBar>
#include "01_StageProgressBar.h"
#include "02_BackEnd/01_VerilogProcessing/00_Pipeline.h"

namespace
{
const QStringList progressSectionNames{ "Verilog", "Synthesis", "Implementation", "Bitstream" };

const int progressWidthDivisor = 4;
const int contentLeftMargin = 8;
const int contentRightMargin = 4;
const int contentSpacing = 10;
const int programButtonHeight = 26;
const int programButtonMinimumWidth = 110;

const QString programButtonStyle = R"(
QPushButton {
    background: #2563EB; color: white; border: none; border-radius: 7px;
    font-weight: 600; letter-spacing: 1px; padding: 0 16px;
}
QPushButton:hover { background: #1D4ED8; }
QPushButton:pressed { background: #1E40AF; }
QPushButton:disabled { background: #93B4F5; }
)";

class ProgressWidthTracker : public QObject
{
public:
    ProgressWidthTracker(QToolBar* bar, StageProgressBar* progressBar)
        : QObject(bar)
        , progressBar(progressBar)
    {
        bar->installEventFilter(this);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Resize)
            progressBar->setFixedWidth(static_cast<QWidget*>(watched)->width() / progressWidthDivisor);
        return false;
    }

private:
    StageProgressBar* progressBar;
};

QPushButton* makeProgramButton(QWidget* parent)
{
    auto* button = new QPushButton("PROGRAM", parent);
    button->setStyleSheet(programButtonStyle);
    button->setCursor(Qt::PointingHandCursor);
    button->setFixedHeight(programButtonHeight);
    button->setMinimumWidth(programButtonMinimumWidth);
    return button;
}

QWidget* makeBarContent(QWidget* parent, StageProgressBar* progressBar, QPushButton* programButton)
{
    auto* content = new QWidget(parent);
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* layout = new QHBoxLayout(content);
    layout->setContentsMargins(contentLeftMargin, 0, contentRightMargin, 0);
    layout->setSpacing(contentSpacing);
    layout->addStretch(1);
    layout->addWidget(progressBar, 0, Qt::AlignVCenter);
    layout->addWidget(programButton);
    return content;
}

void refreshPipelineBar(QAction* content, StageProgressBar* progressBar, QPushButton* programButton, const Pipeline& pipeline)
{
    content->setVisible(pipeline.isAvailable());
    for (int i = 0; i < static_cast<int>(progressSectionNames.size()); ++i)
        progressBar->setSectionStatus(i, pipeline.stageStatus(i));
    programButton->setEnabled(!pipeline.isRunning());
}
}

void buildPipelineBar(QToolBar* bar, Pipeline& pipeline)
{
    auto* progressBar = new StageProgressBar(progressSectionNames, bar);
    QPushButton* programButton = makeProgramButton(bar);
    QAction* content = bar->addWidget(makeBarContent(bar, progressBar, programButton));
    new ProgressWidthTracker(bar, progressBar);
    QObject::connect(programButton, &QPushButton::clicked, bar, [&pipeline]() { pipeline.runAll(); });

    refreshPipelineBar(content, progressBar, programButton, pipeline);
    pipeline.onStatusChanged([content, progressBar, programButton, &pipeline]() {
        refreshPipelineBar(content, progressBar, programButton, pipeline);
    });
}