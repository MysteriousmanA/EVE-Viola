#include "ui/main_window.h"

#include <QComboBox>
#include <QGuiApplication>
#include <QMap>
#include <QScreen>
#include <QStatusBar>
#include "features/replica_list/replica_layout.h"
#include "ui/pages/replica_list/replica_list_page.h"
#include "ui/replica_layout_preview.h"
#include "ui/replica_restore_coordinator.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"

namespace {
struct LayoutMember {
    ReplicaId id;
    QRect geometry;
    ReplicaSizeConstraint constraint;
    QString label;
    bool operator==(const LayoutMember&) const = default;
};

QString layoutGroupKey(const ReplicaRow& row, const ReplicaWindow& window)
{
    const auto id = row.currentRegionPresetId();
    if (!id.isEmpty()) { return QStringLiteral("preset/") + id; }
    const auto region = window.capturedRegion().value_or(QRect{});
    return QStringLiteral("rect/%1/%2/%3/%4")
        .arg(region.x()).arg(region.y()).arg(region.width()).arg(region.height());
}
} // namespace

void MainWindow::previewReplicaLayout()
{
    if (services_.restore.inProgress()) {
        statusBar()->showMessage(QStringLiteral("请等待小窗恢复完成后再整理。"), 4000);
        return;
    }
    const auto visibleGroups = [this] {
        QHash<QScreen*, QMap<QString, QList<LayoutMember>>> groups;
        for (const auto id : services_.replicas.ids()) {
            const auto* window = registry().window(id);
            const auto* row = registry().row(id);
            if (!window || !row || window->isClosing() || !window->isVisible() || window->isMinimized()) {
                continue;
            }
            auto* screen = QGuiApplication::screenAt(window->geometry().center());
            if (!screen) { screen = window->screen(); }
            const QString label = QStringLiteral("%1  #%2  %3")
                .arg(row->currentRegionFilterName()).arg(id).arg(row->sourceCombo()->currentText());
            const ReplicaSizeConstraint constraint{window->minimumSize(), window->contentAspectRatio()};
            groups[screen][layoutGroupKey(*row, *window)].append({id, window->geometry(), constraint, label});
        }
        return groups;
    };
    const auto groups = visibleGroups();
    if (groups.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("当前没有显示的小窗。"), 4000);
        return;
    }
    QList<ReplicaLayoutPreviewGroup> preview;
    QHash<QString, QColor> colors;
    QList<QList<ReplicaId>> ids;
    for (auto screen = groups.cbegin(); screen != groups.cend(); ++screen) {
        ReplicaLayout original;
        QList<QList<ReplicaSizeConstraint>> constraints;
        const qsizetype firstGroup = preview.size();
        for (auto group = screen->cbegin(); group != screen->cend(); ++group) {
            if (!colors.contains(group.key())) {
                colors.insert(group.key(), QColor::fromHsv((185 + 137 * colors.size()) % 360, 160, 255));
            }
            ReplicaLayoutPreviewGroup item;
            item.color = colors.value(group.key());
            QList<ReplicaId> members;
            for (const auto& member : group.value()) {
                members.append(member.id);
                item.windows.append(member.geometry);
                item.constraints.append(member.constraint);
                item.labels.append(member.label);
            }
            original.append(item.windows);
            constraints.append(item.constraints);
            ids.append(members);
            preview.append(item);
        }
        const auto layout = optimizeReplicaLayout(original, screen.key()->availableGeometry(), constraints);
        if (!layout) {
            statusBar()->showMessage(QStringLiteral("当前屏幕无法排下所有小窗，请隐藏部分小窗后重试。"), 6000);
            return;
        }
        for (qsizetype i = 0; i < layout->size(); ++i) {
            preview[firstGroup + i].windows = layout->at(i);
        }
    }
    const auto apply = [this, visibleGroups, groups, ids](const ReplicaLayout& targets) {
        if (shutdown_.closing() || services_.restore.inProgress() || visibleGroups() != groups) {
            statusBar()->showMessage(QStringLiteral("小窗已变化，请重新预览布局。"), 4000);
            return;
        }
        qsizetype count = 0;
        for (qsizetype group = 0; group < ids.size(); ++group) {
            for (qsizetype i = 0; i < ids[group].size(); ++i) {
                registry().window(ids[group][i])->setGeometry(targets[group][i]);
                ++count;
            }
        }
        statusBar()->showMessage(QStringLiteral("已整理 %1 个小窗。").arg(count), 3000);
    };
    if (!showReplicaLayoutPreview(this, preview, apply)) {
        statusBar()->showMessage(QStringLiteral("无法获取屏幕画面，请重试。"), 4000);
    }
}

void MainWindow::reorderReplicaRow(ReplicaId sourceId, ReplicaId targetId, bool insertAfter)
{
    if (!services_.replicas.reorder(sourceId, targetId, insertAfter)) { return; }
    refreshReplicaGroups();
    schedulePersistReplicas();
}

QWidget* MainWindow::buildReplicaListPage()
{
    replicaListPage_ = new ReplicaListPage([statistics = &services_.statistics](std::uintptr_t hwnd) {
        return statistics->estimateSourceWorkload(hwnd);
    });
    connect(&services_.statistics, &StatisticsCoordinator::workloadChanged,
        replicaListPage_, &ReplicaListPage::refreshSourceWorkload);
    connect(replicaListPage_, &ReplicaListPage::persistRequested, this, &MainWindow::schedulePersistReplicas);
    connect(replicaListPage_, &ReplicaListPage::optimizeLayoutRequested, this, &MainWindow::previewReplicaLayout);
    connect(replicaListPage_, &ReplicaListPage::sizeLockChanged, this, [this](bool locked) {
        services_.config.lockReplicaSize = locked;
        services_.config.lockedReplicaSizeIds.clear();
        if (locked) {
            for (const auto& replica : services_.replicas.snapshot()) {
                services_.config.lockedReplicaSizeIds.insert(replica.id);
            }
        }
        for (auto* window : registry().windows()) { window->setWheelZoomLocked(locked); }
        persistConfiguration();
    });
    return replicaListPage_;
}

void MainWindow::refreshReplicaGroups()
{
    replicaListPage_->setEntries(services_.replicas.ids(), registry());
    replicaListPage_->refreshReplicaGroups();
}

void MainWindow::refreshReplicaFilters()
{
    replicaListPage_->setEntries(services_.replicas.ids(), registry());
    replicaListPage_->refreshReplicaFilters();
}

void MainWindow::refreshReplicaListSize() { replicaListPage_->refreshReplicaListSize(); }

void MainWindow::synchronizeReplicaGroupCollapse(ReplicaId id, bool collapsed)
{
    replicaListPage_->setEntries(services_.replicas.ids(), registry());
    replicaListPage_->synchronizeReplicaGroupCollapse(id, collapsed);
}
