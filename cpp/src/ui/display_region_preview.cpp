#include "ui/display_region_preview.h"

#include <cmath>
#include <limits>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QResizeEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "features/replica/statistics_coordinator.h"
#include "ui/display_region_selection.h"

namespace {
// The editor shares the capture scheduler but has no live replica. Replica IDs grow from 1.
constexpr ReplicaId previewRecipient = std::numeric_limits<ReplicaId>::max();
}

class DisplayRegionCanvas final : public QWidget {
public:
    explicit DisplayRegionCanvas(QLabel* status) : status_(status)
    {
        setObjectName(QStringLiteral("displayRegionCanvas"));
        setMinimumSize(320, 200);
        setMouseTracking(true);
        setCursor(Qt::OpenHandCursor);
    }

    void setFrame(const QImage& frame, const RegionPreset& preset)
    {
        frame_ = frame;
        const QRect monitor = preset.region.intersected(frame.rect());
        selection_ = DisplayRegionSelection(frame.size(), monitor,
            expandedDisplayRegion(monitor, preset.displayMargins, frame.size()));
        fitDisplay();
    }

    QRect displayRegion() const { return selection_.display(); }
    QRect monitorRegion() const { return selection_.monitor(); }

    void editMonitor(bool enabled)
    {
        selection_.editMonitor(enabled);
        panning_ = false;
        update();
    }

    void fitDisplay()
    {
        if (frame_.isNull()) { return; }
        const QRectF box(selection_.display());
        scale_ = qMin(32.0, qMin(width() * 0.68 / box.width(), height() * 0.68 / box.height()));
        origin_ = QPointF(width(), height()) / 2 - box.center() * scale_;
        refresh();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(19, 23, 29));
        if (frame_.isNull()) { return; }
        painter.drawImage(view(), frame_, frame_.rect());
        painter.setRenderHint(QPainter::Antialiasing);
        selection_.paint(painter, view());
    }

    void resizeEvent(QResizeEvent* event) override
    {
        if (frame_.isNull()) { return; }
        const QSize delta = event->size() - event->oldSize();
        origin_ += QPointF(delta.width(), delta.height()) / 2;
    }

    void wheelEvent(QWheelEvent* event) override
    {
        if (frame_.isNull() || panning_ || selection_.dragging()) { return; }
        const auto delta = event->angleDelta().y() != 0
            ? event->angleDelta().y() : event->pixelDelta().y();
        const qreal fit = qMin(width() / qreal(frame_.width()), height() / qreal(frame_.height()));
        const qreal next = qBound(qMin(1.0, fit * 0.5), scale_ * std::pow(1.25, delta / 120.0), 64.0);
        const QPointF anchor = event->position();
        origin_ = anchor - (anchor - origin_) * (next / scale_);
        scale_ = next;
        refresh();
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (frame_.isNull() || event->button() != Qt::LeftButton) { return; }
        if (!selection_.press(view(), event->position())) {
            panning_ = true;
            panOffset_ = event->position() - origin_;
            setCursor(Qt::ClosedHandCursor);
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (frame_.isNull()) { return; }
        if (selection_.dragging()) {
            selection_.drag(view(), event->position());
            refresh();
        } else if (panning_) {
            origin_ = event->position() - panOffset_;
            update();
        } else {
            setCursor(selection_.cursor(view(), event->position(), Qt::OpenHandCursor));
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton || frame_.isNull()) { return; }
        mouseMoveEvent(event);
        selection_.release();
        panning_ = false;
        setCursor(selection_.cursor(view(), event->position(), Qt::OpenHandCursor));
    }

private:
    QRectF view() const { return {origin_, QSizeF(frame_.size()) * scale_}; }

    void refresh()
    {
        const auto display = displayRegion();
        const auto monitor = monitorRegion();
        status_->setText(QStringLiteral("监控 %1 × %2    显示 %3 × %4    缩放 %5%")
            .arg(monitor.width()).arg(monitor.height())
            .arg(display.width()).arg(display.height()).arg(qRound(scale_ * 100)));
        update();
    }

    QLabel* status_;
    QImage frame_;
    DisplayRegionSelection selection_;
    QPointF origin_;
    QPointF panOffset_;
    qreal scale_{1};
    bool panning_{};
};

DisplayRegionPreview::DisplayRegionPreview(StatisticsCoordinator& frames, std::uintptr_t source,
                                         QSize sourceSize, const RegionPreset& preset, QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("displayRegionPreview"));
    setWindowTitle(QStringLiteral("调整区域 · %1").arg(preset.name));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(680, 480);
    auto* layout = new QVBoxLayout(this);
    auto* modes = new QHBoxLayout;
    auto* display = new QRadioButton(QStringLiteral("显示区域（蓝色外框）"));
    auto* monitor = new QRadioButton(QStringLiteral("监控区域（橙色内框）"));
    display->setObjectName(QStringLiteral("editDisplayRegion"));
    monitor->setObjectName(QStringLiteral("editMonitorRegion"));
    display->setChecked(true);
    display->setEnabled(false);
    monitor->setEnabled(false);
    modes->addWidget(display);
    modes->addWidget(monitor);
    modes->addStretch();
    layout->addLayout(modes);
    auto* hint = new QLabel(QStringLiteral("拖动所选框的边或角调整大小。编辑监控区域时，拖动框内可移动监控框，外框会按需扩大。滚轮缩放，拖动框外平移。"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* status = new QLabel(QStringLiteral("正在获取定格画面…"));
    status->setTextFormat(Qt::PlainText);
    canvas_ = new DisplayRegionCanvas(status);
    connect(monitor, &QRadioButton::toggled, canvas_, &DisplayRegionCanvas::editMonitor);
    layout->addWidget(canvas_, 1);
    auto* actions = new QHBoxLayout;
    layout->addLayout(actions);
    actions->addWidget(status, 1);
    auto* fit = new QPushButton(QStringLiteral("居中适配"));
    fit->setAutoDefault(false);
    fit->setEnabled(false);
    actions->addWidget(fit);
    connect(fit, &QPushButton::clicked, canvas_, &DisplayRegionCanvas::fitDisplay);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto* confirm = buttons->button(QDialogButtonBox::Ok);
    confirm->setText(QStringLiteral("确定"));
    confirm->setDefault(true);
    confirm->setEnabled(false);
    auto* cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setText(QStringLiteral("取消"));
    // While the frame loads, Cancel is the only enabled button. Keep Enter for confirmation.
    cancel->setAutoDefault(false);
    actions->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(&frames, &StatisticsCoordinator::frameReady, this,
        [this, sourceSize, preset, status, fit, confirm, display, monitor](ReplicaId id, quint64 token, const QImage& frame) {
            if (id != previewRecipient || token != request_) { return; }
            request_ = 0;
            if (frame.size() != sourceSize) {
                status->setText(QStringLiteral("游戏画面尺寸已变化，请重新打开。"));
                return;
            }
            canvas_->setFrame(frame, preset);
            display->setEnabled(true);
            monitor->setEnabled(true);
            fit->setEnabled(true);
            confirm->setEnabled(true);
            confirm->setDefault(true);
            confirm->setFocus(Qt::OtherFocusReason);
        });
    connect(&frames, &StatisticsCoordinator::frameUnavailable, this,
        [this, status](ReplicaId id, quint64 token, const QString& error) {
            if (id != previewRecipient || token != request_) { return; }
            request_ = 0;
            status->setText(QStringLiteral("无法获取定格画面，请重新打开。"));
            status->setToolTip(error);
        });

    // A statistics batch may already own this source. Retry admission only until one frame is queued.
    auto* retry = new QTimer(this);
    retry->setInterval(50);
    connect(retry, &QTimer::timeout, this, [this, &frames, source, retry, status, attempts = 0]() mutable {
        request_ = frames.requestFrame(previewRecipient, source);
        if (request_) {
            retry->stop();
        } else if (++attempts >= 40) {
            retry->stop();
            status->setText(QStringLiteral("截图服务繁忙，请稍后重新打开。"));
        }
    });
    connect(this, &QDialog::finished, &frames, [this, &frames, retry] {
        retry->stop();
        if (request_) {
            frames.cancelFrame(previewRecipient);
            request_ = 0;
        }
    });
    retry->start();
}

QRect DisplayRegionPreview::displayRegion() const
{
    return canvas_->displayRegion();
}

QRect DisplayRegionPreview::monitorRegion() const
{
    return canvas_->monitorRegion();
}
