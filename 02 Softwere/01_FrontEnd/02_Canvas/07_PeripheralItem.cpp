#include "07_PeripheralItem.h"
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <array>
#include "01_GateItem.h"
#include "02_BackEnd/00_ClassStructures/00_Project.h"
#include "02_BackEnd/02_Simulation/00_Simulator.h"

namespace
{
const QColor fillColour(238, 243, 255);
const QColor edgeColour(70, 85, 110);
const QColor selectedColour(47, 125, 246);
const QColor textColour(35, 50, 77);
const QColor litColour(239, 68, 68);
const QColor unlitLedColour(127, 29, 29);
const QColor unlitSegmentColour(226, 232, 240);
const QColor buttonColour(248, 113, 113);
const QColor pressedButtonColour(185, 28, 28);
const QColor onColour(34, 197, 94);
const QColor offColour(203, 213, 225);
const QColor knobColour(255, 255, 255);
const QColor panelColour(15, 23, 42);
const QColor traceColour(34, 197, 94);
const QColor idleTraceColour(71, 85, 105);
const double cornerRadius = 4.0;
const double ledRadius = 22.0;
const double glowRadius = 32.0;
const double buttonRadius = 24.0;
const double pressedButtonRadius = 21.0;
const QSizeF switchTrack(52.0, 26.0);
const double panelInset = 14.0;
const double traceWidth = 2.5;
const int smallTextSize = 14;
const int labelTextSize = 16;
const std::string segmentNames = "abcdefg";
const std::string outputPinName = "Y";
const std::string inputPinName = "A";

QFont pixelFont(int size)
{
    QFont font;
    font.setPixelSize(size);
    return font;
}

QString frequencyText(double frequency)
{
    return QString::number(frequency, 'g', 4) + " Hz";
}

std::array<QRectF, 7> segmentRects(const QRectF& digit, double thickness)
{
    const double left = digit.left();
    const double right = digit.right();
    const double top = digit.top();
    const double bottom = digit.bottom();
    const double middle = digit.center().y();
    const double span = right - left - 2 * thickness;
    const double upper = middle - thickness / 2 - (top + thickness);
    const double lower = bottom - thickness - (middle + thickness / 2);
    return { QRectF(left + thickness, top, span, thickness),
             QRectF(right - thickness, top + thickness, thickness, upper),
             QRectF(right - thickness, middle + thickness / 2, thickness, lower),
             QRectF(left + thickness, bottom - thickness, span, thickness),
             QRectF(left, middle + thickness / 2, thickness, lower),
             QRectF(left, top + thickness, thickness, upper),
             QRectF(left + thickness, middle - thickness / 2, span, thickness) };
}

void drawSquareWave(QPainter* painter, const QRectF& box)
{
    QPainterPath wave;
    const double step = box.width() / 4;
    wave.moveTo(box.left(), box.bottom());
    for (int i = 0; i < 4; ++i)
    {
        const double x = box.left() + step * i;
        const double y = i % 2 == 0 ? box.bottom() : box.top();
        wave.lineTo(x, y);
        wave.lineTo(x + step, y);
    }
    painter->drawPath(wave);
}
}

PeripheralItem::PeripheralItem(PeripheralType peripheral, const Project& project, GateSymbolItem* body)
    : QGraphicsItem(body)
    , peripheral(peripheral)
    , project(project)
    , area(body->rect())
{
    body->hideLabel();
    setZValue(-1);
    setAcceptedMouseButtons(Qt::NoButton);
}

void PeripheralItem::showFrom(const Simulator* source)
{
    simulator = source;
    update();
}

QRectF PeripheralItem::boundingRect() const
{
    return area;
}

int PeripheralItem::instanceIndex() const
{
    auto* gate = qgraphicsitem_cast<GateItem*>(parentItem());
    return gate ? gate->index() : -1;
}

SignalSettings PeripheralItem::signal() const
{
    const int index = instanceIndex();
    if (index < 0 || index >= static_cast<int>(project.instances.size())) return {};
    return project.instances[index].signal.value_or(SignalSettings{});
}

bool PeripheralItem::pinLevel(const std::string& pinName) const
{
    return simulator && simulator->pinLevel(instanceIndex(), pinName);
}

bool PeripheralItem::inputLevel() const
{
    return simulator && simulator->inputLevel(instanceIndex());
}

void PeripheralItem::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*)
{
    painter->setRenderHint(QPainter::Antialiasing);
    paintBody(painter);
    switch (peripheral)
    {
    case PeripheralType::Button:          paintButton(painter); break;
    case PeripheralType::Switch:          paintSwitch(painter); break;
    case PeripheralType::Led:             paintLed(painter); break;
    case PeripheralType::SevenSegment:    paintSevenSegment(painter); break;
    case PeripheralType::SignalGenerator: paintGenerator(painter); break;
    case PeripheralType::SignalReader:    paintReader(painter); break;
    }
}

void PeripheralItem::paintBody(QPainter* painter) const
{
    const bool selected = parentItem() && parentItem()->isSelected();
    painter->setBrush(fillColour);
    painter->setPen(selected ? QPen(selectedColour, 2.5) : QPen(edgeColour, 1.5));
    painter->drawRoundedRect(area, cornerRadius, cornerRadius);
}

void PeripheralItem::paintButton(QPainter* painter) const
{
    const bool pressed = inputLevel();
    const double radius = pressed ? pressedButtonRadius : buttonRadius;
    painter->setPen(QPen(edgeColour, 1.5));
    painter->setBrush(pressed ? pressedButtonColour : buttonColour);
    painter->drawEllipse(area.center(), radius, radius);
}

void PeripheralItem::paintSwitch(QPainter* painter) const
{
    const bool on = inputLevel();
    QRectF track(QPointF(0, 0), switchTrack);
    track.moveCenter(area.center());
    const double knobRadius = track.height() / 2 - 3;
    const double knobX = on ? track.right() - track.height() / 2 : track.left() + track.height() / 2;

    painter->setPen(Qt::NoPen);
    painter->setBrush(on ? onColour : offColour);
    painter->drawRoundedRect(track, track.height() / 2, track.height() / 2);
    painter->setBrush(knobColour);
    painter->drawEllipse(QPointF(knobX, track.center().y()), knobRadius, knobRadius);
}

void PeripheralItem::paintLed(QPainter* painter) const
{
    const bool lit = pinLevel(inputPinName);
    painter->setPen(Qt::NoPen);
    if (lit)
    {
        QColor glow = litColour;
        glow.setAlpha(70);
        painter->setBrush(glow);
        painter->drawEllipse(area.center(), glowRadius, glowRadius);
    }
    painter->setPen(QPen(edgeColour, 1.5));
    painter->setBrush(lit ? litColour : unlitLedColour);
    painter->drawEllipse(area.center(), ledRadius, ledRadius);
}

void PeripheralItem::paintSevenSegment(QPainter* painter) const
{
    painter->setFont(pixelFont(smallTextSize));
    painter->setPen(textColour);
    const double pinSpacing = area.height() / static_cast<double>(segmentNames.size());
    for (size_t i = 0; i < segmentNames.size(); ++i)
    {
        const QRectF labelBox(area.left() + 12, area.top() + pinSpacing * static_cast<double>(i), 20, pinSpacing);
        painter->drawText(labelBox, Qt::AlignVCenter | Qt::AlignLeft, QString(QChar(segmentNames[i])));
    }

    const QRectF digit(area.left() + area.width() * 0.35, area.top() + area.height() * 0.1,
                       area.width() * 0.5, area.height() * 0.8);
    const double thickness = digit.width() * 0.16;
    const std::array<QRectF, 7> segments = segmentRects(digit, thickness);
    painter->setPen(Qt::NoPen);
    for (size_t i = 0; i < segments.size(); ++i)
    {
        painter->setBrush(pinLevel(std::string(1, segmentNames[i])) ? litColour : unlitSegmentColour);
        painter->drawRoundedRect(segments[i], thickness / 2, thickness / 2);
    }
}

void PeripheralItem::paintGenerator(QPainter* painter) const
{
    const SignalSettings settings = signal();
    const QRectF icon(area.left() + 14, area.center().y() - 12, 40, 24);
    painter->setPen(QPen(simulator && pinLevel(outputPinName) ? onColour : edgeColour, 2.0));
    painter->setBrush(Qt::NoBrush);
    drawSquareWave(painter, icon);

    const QString mode = settings.mode == SignalMode::Clock ? "Clock" : QString::fromStdString(settings.pattern);
    const QRectF textBox(icon.right() + 8, area.top(), area.right() - icon.right() - 16, area.height());
    painter->setPen(textColour);
    painter->setFont(pixelFont(labelTextSize));
    painter->drawText(textBox, Qt::AlignVCenter | Qt::AlignLeft, mode + "\n" + frequencyText(settings.frequency));
}

void PeripheralItem::paintReader(QPainter* painter) const
{
    const QRectF panel = area.adjusted(panelInset, panelInset / 2, -panelInset / 2, -panelInset / 2);
    painter->setPen(Qt::NoPen);
    painter->setBrush(panelColour);
    painter->drawRoundedRect(panel, cornerRadius, cornerRadius);

    const QRectF trace = panel.adjusted(6, 8, -6, -8);
    painter->setBrush(Qt::NoBrush);
    if (!simulator)
    {
        painter->setPen(QPen(idleTraceColour, traceWidth));
        painter->drawLine(QPointF(trace.left(), trace.bottom()), QPointF(trace.right(), trace.bottom()));
        return;
    }

    const std::vector<LevelChange>& history = simulator->readerHistory(instanceIndex());
    if (history.empty()) return;

    const double now = simulator->time();
    const double windowStart = now - Simulator::ReaderWindowSeconds;
    const auto xAt = [&](double time) {
        return trace.left() + (std::max(time, windowStart) - windowStart) / Simulator::ReaderWindowSeconds * trace.width();
    };
    const auto yFor = [&](bool level) { return level ? trace.top() : trace.bottom(); };

    QPainterPath path;
    path.moveTo(xAt(history.front().time), yFor(history.front().level));
    for (size_t i = 1; i < history.size(); ++i)
    {
        const double x = xAt(history[i].time);
        path.lineTo(x, yFor(history[i - 1].level));
        path.lineTo(x, yFor(history[i].level));
    }
    path.lineTo(xAt(now), yFor(history.back().level));
    painter->setPen(QPen(traceColour, traceWidth));
    painter->drawPath(path);
}
