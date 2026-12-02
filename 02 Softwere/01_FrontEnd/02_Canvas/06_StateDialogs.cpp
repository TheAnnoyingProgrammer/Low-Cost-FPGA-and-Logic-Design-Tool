#include "06_StateDialogs.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <vector>

namespace
{
struct ValueChoice
{
    QString text;
    char value;
};

const std::vector<ValueChoice> stateOutputChoices{ { "Hold", StateMachine::Unset }, { "0", StateMachine::Low }, { "1", StateMachine::High } };
const std::vector<ValueChoice> conditionChoices{ { "Don't care", StateMachine::Unset }, { "0", StateMachine::Low }, { "1", StateMachine::High } };
const std::vector<ValueChoice> arrowOutputChoices{ { "Use state's value", StateMachine::Unset }, { "0", StateMachine::Low }, { "1", StateMachine::High } };
const QString stayText = "Stay in this state";
const QString defaultText = "Go to the default state";

QComboBox* makeValueBox(QWidget* parent, const std::vector<ValueChoice>& choices, char current)
{
    auto* box = new QComboBox(parent);
    for (const ValueChoice& choice : choices)
    {
        box->addItem(choice.text, QChar(choice.value));
        if (choice.value == current) box->setCurrentIndex(box->count() - 1);
    }
    return box;
}

char valueAt(const std::string& pattern, int index)
{
    return index < static_cast<int>(pattern.size()) ? pattern[index] : StateMachine::Unset;
}

std::vector<QComboBox*> addValueRows(QWidget* parent, QFormLayout* form, const QStringList& names,
                                     const std::vector<ValueChoice>& choices, const std::string& pattern)
{
    std::vector<QComboBox*> boxes;
    for (int i = 0; i < names.size(); ++i)
    {
        boxes.push_back(makeValueBox(parent, choices, valueAt(pattern, i)));
        form->addRow(names[i], boxes.back());
    }
    return boxes;
}

std::string patternFrom(const std::vector<QComboBox*>& boxes)
{
    std::string pattern;
    for (const QComboBox* box : boxes) pattern += box->currentData().toChar().toLatin1();
    return pattern;
}

QFormLayout* addGroup(QWidget* parent, QFormLayout* outer, const QString& title)
{
    auto* group = new QGroupBox(title, parent);
    auto* form = new QFormLayout(group);
    outer->addRow(group);
    return form;
}

QDialogButtonBox* addButtons(QDialog& dialog, QFormLayout* form)
{
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    return buttons;
}
}

std::optional<StateEdit> editStateDialog(QWidget* parent, const FsmState& state, const QStringList& outputNames,
                                         bool isStart, bool isDefault)
{
    QDialog dialog(parent);
    dialog.setWindowTitle("Edit State");
    auto* form = new QFormLayout(&dialog);

    auto* name = new QLineEdit(QString::fromStdString(state.name), &dialog);
    form->addRow("State name", name);

    QFormLayout* outputs = addGroup(&dialog, form, "Outputs in this state");
    const std::vector<QComboBox*> outputBoxes = addValueRows(&dialog, outputs, outputNames, stateOutputChoices, state.outputs);

    auto* noMatch = new QComboBox(&dialog);
    noMatch->addItems({ stayText, defaultText });
    noMatch->setCurrentIndex(state.noMatch == NoMatchRule::Hold ? 0 : 1);
    form->addRow("When no arrow matches", noMatch);

    auto* start = new QCheckBox("Start state", &dialog);
    start->setChecked(isStart);
    start->setEnabled(!isStart);
    auto* fallback = new QCheckBox("Default state", &dialog);
    fallback->setChecked(isDefault);
    form->addRow(start);
    form->addRow(fallback);

    QDialogButtonBox* buttons = addButtons(dialog, form);
    QObject::connect(name, &QLineEdit::textChanged, &dialog, [buttons](const QString& text) {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!text.trimmed().isEmpty());
    });

    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return StateEdit{ name->text().trimmed().toStdString(), patternFrom(outputBoxes),
                      noMatch->currentIndex() == 0 ? NoMatchRule::Hold : NoMatchRule::GoToDefault,
                      start->isChecked(), fallback->isChecked() };
}

std::optional<TransitionEdit> editTransitionDialog(QWidget* parent, const FsmTransition& transition, const QString& title,
                                                   const QStringList& inputNames, const QStringList& outputNames)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    auto* form = new QFormLayout(&dialog);

    QFormLayout* inputs = addGroup(&dialog, form, "Take this arrow when");
    const std::vector<QComboBox*> inputBoxes = addValueRows(&dialog, inputs, inputNames, conditionChoices, transition.condition);
    if (inputNames.isEmpty()) inputs->addRow(new QLabel("No inputs: always taken", &dialog));

    QFormLayout* outputs = addGroup(&dialog, form, "Set outputs to");
    const std::vector<QComboBox*> outputBoxes = addValueRows(&dialog, outputs, outputNames, arrowOutputChoices, transition.outputs);

    addButtons(dialog, form);
    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return TransitionEdit{ patternFrom(inputBoxes), patternFrom(outputBoxes) };
}
