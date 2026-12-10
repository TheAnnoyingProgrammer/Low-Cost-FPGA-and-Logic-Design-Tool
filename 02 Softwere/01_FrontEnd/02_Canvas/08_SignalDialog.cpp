#include "08_SignalDialog.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include "02_BackEnd/02_Simulation/00_Simulator.h"

namespace
{
const QString clockText = "Clock";
const QString patternText = "Custom pattern";
const QString clockRateText = "Frequency (Hz)";
const QString patternRateText = "Bits per second";
const QString patternRule = "[01]{1,64}";
const int frequencyDecimals = 1;

void showModeFields(SignalMode mode, QLabel* rateLabel, QLineEdit* pattern)
{
    const bool isPattern = mode == SignalMode::Pattern;
    rateLabel->setText(isPattern ? patternRateText : clockRateText);
    pattern->setEnabled(isPattern);
}

SignalMode selectedMode(const QComboBox* modeBox)
{
    return static_cast<SignalMode>(modeBox->currentData().toInt());
}

bool isComplete(const QComboBox* modeBox, const QLineEdit* pattern)
{
    return selectedMode(modeBox) == SignalMode::Clock || pattern->hasAcceptableInput();
}
}

std::optional<SignalSettings> editSignalDialog(QWidget* parent, const SignalSettings& current)
{
    QDialog dialog(parent);
    dialog.setWindowTitle("Signal Generator");
    auto* form = new QFormLayout(&dialog);

    auto* modeBox = new QComboBox(&dialog);
    modeBox->addItem(clockText, static_cast<int>(SignalMode::Clock));
    modeBox->addItem(patternText, static_cast<int>(SignalMode::Pattern));
    modeBox->setCurrentIndex(current.mode == SignalMode::Pattern ? 1 : 0);

    auto* frequency = new QDoubleSpinBox(&dialog);
    frequency->setDecimals(frequencyDecimals);
    frequency->setRange(Simulator::MinimumFrequency, Simulator::MaximumFrequency);
    frequency->setValue(current.frequency);

    auto* pattern = new QLineEdit(QString::fromStdString(current.pattern), &dialog);
    pattern->setValidator(new QRegularExpressionValidator(QRegularExpression(patternRule), pattern));
    pattern->setPlaceholderText("e.g. 1101");

    auto* rateLabel = new QLabel(&dialog);
    form->addRow("Signal", modeBox);
    form->addRow(rateLabel, frequency);
    form->addRow("Pattern", pattern);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    const auto refresh = [modeBox, rateLabel, pattern, buttons]() {
        showModeFields(selectedMode(modeBox), rateLabel, pattern);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(isComplete(modeBox, pattern));
    };
    QObject::connect(modeBox, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, refresh);
    QObject::connect(pattern, &QLineEdit::textChanged, &dialog, refresh);
    refresh();

    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    SignalSettings chosen = current;
    chosen.mode = selectedMode(modeBox);
    chosen.frequency = frequency->value();
    if (chosen.mode == SignalMode::Pattern) chosen.pattern = pattern->text().toStdString();
    return chosen;
}
