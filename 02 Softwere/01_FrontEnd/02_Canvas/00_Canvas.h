#pragma once

#include <QGraphicsView>
#include <QList>
#include <functional>
#include <string>
#include <vector>

class Project;
class GateItem;
class PinItem;
class WireItem;
class QGraphicsPathItem;
class QGraphicsRectItem;
class QAction;

namespace Board
{
constexpr double Width = 1920.0;
constexpr double Height = 1080.0;
constexpr double Grid = 20.0;
constexpr double PortZone = 6 * Grid;
constexpr double PortHeight = 2 * Grid;
constexpr double PortSpacing = 2 * Grid;
constexpr double FirstPortY = 12 * Grid;
constexpr int PortCount = 16;
constexpr double GateMargin = 1 * Grid;
constexpr double TextSize = 22.0;
constexpr double PinSnapDistance = 1 * Grid;
constexpr int HitPixels = 8;
constexpr double CornerRadius = 1 * Grid;
}

namespace Zoom
{
constexpr double Min = 0.5;
constexpr double Max = 4.0;
constexpr double Step = 1.15;
}

class Canvas : public QGraphicsView
{
public:
    enum class Tool { Select, Wire, Move, Copy, Delete, Place };
    using ToolChanged = std::function<void(Tool, const std::string&)>;
    using EditCallback = std::function<void()>;
    using DuplicateCallback = std::function<int(int)>;

    explicit Canvas(Project& project, QWidget* parent = nullptr);

    void setTool(Tool tool, const std::string& definitionId = {});
    Tool currentTool() const { return tool; }
    void onToolChanged(ToolChanged callback);

    void onBeforeChange(EditCallback callback);
    void onChangeCancelled(EditCallback callback);
    void onDeleteRequested(EditCallback callback);
    void onDuplicateRequested(DuplicateCallback callback);
    void setEditActions(const QList<QAction*>& actions);

    void cancelCurrentAction();
    void rebuild();
    std::vector<int> selectedGateIndices() const;
    std::vector<int> selectedWireIndices() const;
    void selectItems(const std::vector<int>& gateIndices, const std::vector<int>& wireIndices);
    void deleteSelection();
    void carrySelection(const QPointF& anchor);
    QPointF pastePosition() const;

    static QPointF snapToGrid(const QPointF& point);
    static QPointF constrainGatePosition(const QPointF& position, const QSizeF& size);
    static QPointF constrainWirePoint(const QPointF& point);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void drawBackground(QPainter* painter, const QRectF& rect) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;

private:
    void addPorts();
    void applyZoom();
    void zoomAt(const QPoint& viewPosition, double factor);
    void startPan(const QPoint& viewPosition);
    void panTo(const QPoint& viewPosition);
    void stopPan();
    bool panMoved() const;
    void updateCursor();
    void cancelAction();

    struct DraggedWireEnd
    {
        WireItem* wire;
        bool atStart;
        QPointF origin;
    };

    struct CarriedGate
    {
        GateItem* gate;
        QPointF origin;
    };

    struct CarriedWire
    {
        WireItem* wire;
        QPointF startOrigin;
        QPointF endOrigin;
    };

    struct CarriedWireEnd
    {
        WireItem* wire;
        bool atStart;
        QPointF movingOrigin;
        QPointF otherOrigin;
        QPointF otherFollow;
        std::vector<DraggedWireEnd> neighbours;
    };

    PinItem* nearestPinWithin(const QPointF& scenePosition, double distance) const;
    QPointF snapPoint(const QPointF& scenePosition) const;
    bool pinSitsAt(const QPointF& scenePosition) const;
    int wiresTouching(const QPointF& scenePosition) const;
    bool wireMiddleAt(const QPointF& scenePosition) const;
    QPointF connectionPointAt(const QPoint& viewPosition) const;
    bool isConnectionPoint(const QPointF& scenePosition) const;
    bool drawingWire() const;
    void wireClick(const QPoint& viewPosition);
    void startWire(const QPointF& point);
    void addWirePoint(const QPointF& point);
    void finishWire();
    std::vector<QPointF> wireRoute(const std::vector<QPointF>& points) const;
    void createWire(const QPointF& start, const QPointF& end);
    void updatePreview(const QPointF& cursor);
    void cancelWire();

    void drawJunctions(QPainter* painter) const;
    void drawDanglingEnds(QPainter* painter) const;

    QList<QGraphicsItem*> itemsNear(const QPoint& viewPosition) const;
    QGraphicsItem* topItemNear(const QPoint& viewPosition) const;
    void selectAt(const QPoint& viewPosition, bool addToSelection);
    void startBox(const QPointF& scenePosition);
    void updateBox(const QPointF& scenePosition);
    void finishBox(const QPointF& scenePosition);
    void removeBox();
    void requestDelete();
    void showEditMenu(const QPoint& viewPosition);
    void copyAt(const QPoint& viewPosition);
    void notifyBeforeChange();
    void notifyChangeCancelled();

    void pickUp(const QPoint& viewPosition);
    void startCarry(const std::vector<GateItem*>& gateItems, const std::vector<WireItem*>& wireItems, const QPointF& scenePosition);
    void carrySelected(const QPointF& scenePosition);
    bool carrying() const;
    std::vector<QPointF> movingPoints() const;
    bool isMovingPoint(const QPointF& scenePosition) const;
    bool isCarriedWire(const WireItem* wire) const;
    void applyCarry(const QPointF& delta);
    QPointF clampCarryDelta(const QPointF& delta) const;
    WireItem* wireAt(const QPoint& viewPosition) const;
    void startWireDrag(WireItem* wire, const QPointF& scenePosition);
    void addDraggedEnd(WireItem* wire, bool atStart);
    void moveWireDrag(const QPointF& scenePosition);
    void stopWireDrag();
    void cancelWireDrag();
    void buildWireDragEnds();

    PinItem* pinAt(const QPoint& viewPosition) const;
    static QPointF clampWirePoint(const QPointF& point);
    static QPointF middleOf(const QPointF& start, const QPointF& end);
    static void setWireEnd(WireItem* wire, bool atStart, const QPointF& point);
    bool canStretchAt(const QPointF& point, const WireItem* wire) const;
    std::vector<DraggedWireEnd> endsAt(const QPointF& point, const WireItem* exclude) const;
    DraggedWireEnd jointAt(const QPointF& point);
    void removeJoints();

    void collectCarriedWireEnds();
    CarriedWireEnd makeCarriedWireEnd(WireItem* wire, bool atStart, const QPointF& movingPoint);
    void drop();
    bool draggedSincePress(const QPoint& viewPosition) const;
    void cancelCarry();

    void createGhost(const std::string& definitionId);
    void moveGhost(const QPointF& scenePosition);
    void removeGhost();
    void addGateAt(const std::string& definitionId, const QPointF& position);

    void deleteAt(const QPoint& viewPosition);
    void deleteGate(GateItem* gate);
    void deleteWire(WireItem* wire);

    Project& project;
    QGraphicsScene* graphicsScene;
    Tool tool = Tool::Select;

    double zoomLevel = 1.0;
    bool panning = false;
    QPoint panLast;
    QPoint panStart;
    ToolChanged toolChanged;

    std::vector<GateItem*> gates;
    std::vector<WireItem*> wires;

    std::vector<QPointF> wirePoints;
    QGraphicsPathItem* previewPath = nullptr;

    std::vector<CarriedGate> carriedGates;
    std::vector<CarriedWire> carriedWires;
    QPointF carryPressScene;
    std::vector<CarriedWireEnd> carriedWireEnds;
    bool dragCarry = false;
    QPoint carryPressPoint;
    bool carriedEndsReady = false;
    bool carryIsCopy = false;

    QGraphicsRectItem* selectionBox = nullptr;
    QPointF boxStart;

    EditCallback beforeChange;
    EditCallback changeCancelled;
    EditCallback deleteRequested;
    DuplicateCallback duplicateRequested;
    QList<QAction*> editActions;
    bool contextMenuActive = false;
    QPointF contextScenePosition;

    WireItem* draggingWire = nullptr;
    QPointF wireDragStart;
    std::vector<DraggedWireEnd> draggedWireEnds;
    std::vector<WireItem*> joints;

    std::string placeDefinitionId;
    QGraphicsRectItem* ghost = nullptr;
};