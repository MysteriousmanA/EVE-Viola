#pragma once
#include <cstdint>
#include <functional>

#include <QWidget>
#include <QHash>
#include <QPointer>
#include "features/replica/replica_manager.h"
#include "features/replica_list/statistics_workload_estimator.h"
#include "ui/replica_registry.h"
class ReplicaRow;
class QLabel;
class QComboBox;
class QCheckBox;
class QPushButton;
class QScrollArea;
class QVBoxLayout;
class ReplicaListPage final : public QWidget
{
    Q_OBJECT
  public:
    using EstimateWorkload = std::function<StatisticsWorkloadEstimate(std::uintptr_t)>;

    explicit ReplicaListPage(EstimateWorkload estimateWorkload, QWidget *parent = nullptr);
    void refreshSourceWorkload(std::uintptr_t hwnd);
    void setEntries(const QList<ReplicaId> &order, const ReplicaRegistry &registry);
    void addRow(ReplicaRow *row);
    void ensureRowVisible(ReplicaRow *row);
    void setSizeLocked(bool locked);
    void refreshReplicaGroups();
    void refreshReplicaFilters();
    void refreshReplicaListSize();
    void synchronizeReplicaGroupCollapse(ReplicaId id, bool collapsed);
  signals:
    void optimizeLayoutRequested();
    void sizeLockChanged(bool locked);
    void persistRequested();

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    void updateStickyHeader();
    QList<QList<ReplicaRow *>> replicaGroups() const;
    QList<ReplicaRow *> orderedRows() const;
    bool matchesCurrentFilters(const ReplicaRow *row) const;
    void refreshCollapsedStatistics(const QList<ReplicaId> &members);
    EstimateWorkload estimateWorkload_;
    QHash<ReplicaId, QList<ReplicaId>> collapsedGroups_;
    QList<ReplicaId> orderedIds_;
    ReplicaRegistry registry_;
    QVBoxLayout *listLayout_{};
    QScrollArea *listScroll_{};
    QLabel *emptyState_{};
    QComboBox *sourceFilterCombo_{};
    QComboBox *regionFilterCombo_{};
    QCheckBox *lockReplicaSizeCheckBox_{};
    QList<QPointer<QPushButton>> groupHeaders_;
    QPointer<QPushButton> pinnedHeader_;
    QPushButton *stickyHeader_{};
    bool synchronizingReplicaGroupCollapse_{};
};
