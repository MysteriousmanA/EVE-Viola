#pragma once

#include <QList>
#include <QHash>
#include <QStringList>
#include <QPoint>
#include <QRect>
#include <QWidget>

#include <functional>

#include "platform/native_gateway.h"

class QKeyEvent;
class QMouseEvent;

class RadialSwitchOverlay final : public QWidget {
public:
    explicit RadialSwitchOverlay(QWidget* parent = nullptr);

    [[nodiscard]] bool showForClients(
        const QList<WindowInfo>& clients,
        const QPoint& globalAnchor,
        bool interactivePreview = false,
        std::function<void(int)> previewSelectionHandler = {});
    void updateCursorPosition(const QPoint& globalPosition);
    [[nodiscard]] int selectedIndex() const noexcept;
    void setTriggerLabels(const QHash<quintptr, QStringList>& labels);
    QStringList triggerLabels(quintptr hwnd) const { return triggerLabels_.value(hwnd); }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    [[nodiscard]] int indexAt(const QPoint& globalPosition) const noexcept;
    void updateRadii();

    QList<WindowInfo> clients_;
    QHash<quintptr, QStringList> triggerLabels_;
    QRect monitorGeometry_;
    QPoint anchorGlobal_;
    QPoint centerGlobal_;
    QPoint cursorGlobal_;
    qreal outerRadius_{};
    qreal innerRadius_{};
    int selectedIndex_{-1};
    bool interactivePreview_{};
    std::function<void(int)> previewSelectionHandler_;
};
