#include "ui/pages/replica_list/replica_list_page.h"
#include "ui/replica_row.h"
#include "ui/replica_window.h"
#include "ui/common/page_widgets.h"
#include <algorithm>
#include <utility>
#include <QLabel>
#include <QComboBox>
#include <QCheckBox>
#include <QFrame>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTimer>
#include <QMap>
#include <QMessageBox>
ReplicaListPage::ReplicaListPage(EstimateWorkload estimateWorkload, QWidget *parent)
    : QWidget(parent), estimateWorkload_(std::move(estimateWorkload))
{
    auto *page = this;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);
    layout->addWidget(PageWidgets::makeHeading(QStringLiteral("小窗列表")));

    emptyState_ = new QLabel(QStringLiteral("还没有小窗\n点击首页“生成小窗”开始"));
    emptyState_->setObjectName(QStringLiteral("muted"));
    emptyState_->setAlignment(Qt::AlignCenter);
    emptyState_->setMinimumHeight(150);

    auto *filterLayout = new QHBoxLayout;
    filterLayout->setContentsMargins(0, 0, 0, 0);
    filterLayout->setSpacing(8);
    filterLayout->addWidget(new QLabel(QStringLiteral("源窗口"), page));
    sourceFilterCombo_ = new QComboBox(page);
    sourceFilterCombo_->setObjectName(QStringLiteral("replicaSourceFilter"));
    sourceFilterCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    filterLayout->addWidget(sourceFilterCombo_, 1);
    filterLayout->addWidget(new QLabel(QStringLiteral("区域"), page));
    regionFilterCombo_ = new QComboBox(page);
    regionFilterCombo_->setObjectName(QStringLiteral("replicaRegionFilter"));
    regionFilterCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    filterLayout->addWidget(regionFilterCombo_, 1);
    layout->addLayout(filterLayout);

    auto *actions = new QHBoxLayout;
    lockReplicaSizeCheckBox_ = new QCheckBox(QStringLiteral("锁定已有小窗尺寸"), page);
    lockReplicaSizeCheckBox_->setObjectName(QStringLiteral("lockReplicaSize"));
    lockReplicaSizeCheckBox_->setToolTip(
        QStringLiteral("勾选时锁定已有小窗的滚轮缩放。新生成的小窗仍可用滚轮缩放，列表中的缩放系数仍可手动修改。"));
    actions->addWidget(lockReplicaSizeCheckBox_);
    actions->addStretch(1);
    auto *collapseAllButton = new QPushButton(QStringLiteral("折叠所有卡片"), page);
    collapseAllButton->setObjectName(QStringLiteral("collapseAllReplicas"));
    collapseAllButton->setToolTip(QStringLiteral("将全部小窗列表卡片按源窗口分组折叠"));
    actions->addWidget(collapseAllButton);
    auto *optimizeButton = new QPushButton(QStringLiteral("优化小窗布局"), page);
    optimizeButton->setObjectName(QStringLiteral("optimizeReplicaLayout"));
    optimizeButton->setToolTip(QStringLiteral("按截取区域将可见小窗贴边对齐。在预览中拖动整组，或拖动外框边角等比缩放。"));
    actions->addWidget(optimizeButton);
    connect(optimizeButton, &QPushButton::clicked, this, &ReplicaListPage::optimizeLayoutRequested);
    auto *hideCurrentButton = new QPushButton(QStringLiteral("隐藏筛选结果中的小窗"), page);
    hideCurrentButton->setObjectName(QStringLiteral("hideCurrentReplicas"));
    hideCurrentButton->setToolTip(QStringLiteral("隐藏符合当前源窗口和区域筛选条件的小窗"));
    actions->addWidget(hideCurrentButton);
    layout->addLayout(actions);

    connect(collapseAllButton, &QPushButton::clicked, this, [this] {
        for (auto *row : rows_) {
            const QSignalBlocker blocker(row);
            row->setCollapsed(true);
        }
        refreshReplicaGroups();
        emit persistRequested();
    });

    connect(lockReplicaSizeCheckBox_, &QCheckBox::toggled, this, &ReplicaListPage::sizeLockChanged);

    connect(hideCurrentButton, &QPushButton::clicked, this, [this] {
        QList<ReplicaId> matchingIds;
        for (auto *row : orderedRows()) {
            if (matchesCurrentFilters(row)) {
                matchingIds.append(row->replicaId());
            }
        }
        if (matchingIds.isEmpty()) {
            return;
        }
        auto *confirmation = new QMessageBox(
            QMessageBox::Question, QStringLiteral("隐藏当前小窗"),
            QStringLiteral("确定隐藏当前筛选条件下的 %1 个小窗吗？").arg(matchingIds.size()),
            QMessageBox::Yes | QMessageBox::No, this);
        confirmation->setAttribute(Qt::WA_DeleteOnClose);
        confirmation->setDefaultButton(QMessageBox::No);
        confirmation->button(QMessageBox::Yes)->setText(QStringLiteral("是"));
        confirmation->button(QMessageBox::No)->setText(QStringLiteral("否"));
        connect(confirmation, &QMessageBox::finished, this, [this, matchingIds](int result) {
            if (result != QMessageBox::Yes) {
                return;
            }
            for (const auto id : matchingIds) {
                if (auto *row = rows_.value(id)) {
                    row->setVisibilityChecked(false);
                    emit row->replicaVisibilityChanged(false);
                }
            }
        });
        confirmation->open();
    });

    connect(sourceFilterCombo_, &QComboBox::currentIndexChanged, this, [this] {
        refreshReplicaFilters();
        refreshReplicaGroups();
    });
    connect(regionFilterCombo_, &QComboBox::currentIndexChanged, this,
            &ReplicaListPage::refreshReplicaGroups);

    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("replicaListScroll"));
    scroll->setWidgetResizable(true);
    listScroll_ = scroll;
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *listHost = new QWidget;
    listLayout_ = new QVBoxLayout(listHost);
    listLayout_->setContentsMargins(0, 0, 0, 0);
    listLayout_->setSpacing(9);
    listLayout_->setSizeConstraint(QLayout::SetMinAndMaxSize);
    listLayout_->addWidget(emptyState_);
    listLayout_->addStretch(1);
    scroll->setWidget(listHost);
    layout->addWidget(scroll);
    refreshReplicaFilters();
}
QList<QList<ReplicaRow *>> ReplicaListPage::replicaGroups() const
{
    QList<QList<ReplicaRow *>> groups;
    QHash<QString, qsizetype> groupIndices;
    for (const ReplicaId id : orderedIds_) {
        const auto *window = windows_.value(id);
        QString key;
        if (window != nullptr && window->source().has_value()) {
            key = QStringLiteral("source:%1").arg(static_cast<qulonglong>(window->source()->hwnd));
        } else {
            key = QStringLiteral("unbound:%1").arg(id);
        }

        auto *row = rows_.value(id);
        if (row == nullptr) {
            continue;
        }
        const auto group = groupIndices.constFind(key);
        if (group == groupIndices.cend()) {
            groupIndices.insert(key, groups.size());
            groups.append(QList<ReplicaRow *>{row});
        } else {
            groups[group.value()].append(row);
        }
    }
    std::stable_sort(groups.begin(), groups.end(), [](const auto &left, const auto &right) {
        return QString::compare(left.front()->sourceCombo()->currentText(),
                                right.front()->sourceCombo()->currentText(),
                                Qt::CaseInsensitive) < 0;
    });
    return groups;
}
void ReplicaListPage::refreshCollapsedStatistics(const QList<ReplicaId> &members)
{
    if (members.isEmpty()) { return; }
    auto *representative = rows_.value(members.first());
    if (!representative) { return; }

    QStringList details;
    int active = 0;
    for (const auto id : members) {
        const auto *row = rows_.value(id);
        if (!row) { continue; }
        details.append(QStringLiteral("#%1  %2  %3")
                           .arg(id, 2, 10, QLatin1Char('0'))
                           .arg(row->currentRegionFilterName(),
                                row->samplingActive() ? QStringLiteral("统计中") : QStringLiteral("未统计")));
        if (row->samplingActive()) { ++active; }
    }
    const auto *window = windows_.value(members.first());
    const auto workload = window && window->source()
        ? estimateWorkload_(window->source()->hwnd)
        : StatisticsWorkloadEstimate{};
    representative->setCollapsedStatistics(active, members.size(), details.join(QLatin1Char('\n')),
                                             workload);
}

void ReplicaListPage::refreshSourceWorkload(std::uintptr_t hwnd)
{
    for (auto group = collapsedGroups_.cbegin(); group != collapsedGroups_.cend(); ++group) {
        if (group.key() != group.value().first()) { continue; }
        const auto *window = windows_.value(group.key());
        if (hwnd == 0 || (window && window->source() && window->source()->hwnd == hwnd)) {
            refreshCollapsedStatistics(group.value());
        }
    }
}

void ReplicaListPage::refreshReplicaGroups()
{
    if (listLayout_ == nullptr) {
        return;
    }
    int matchingRowCount = 0;
    collapsedGroups_.clear();
    const auto groups = replicaGroups();
    int layoutIndex = 1;
    for (const auto &group : groups) {
        for (auto *row : group) {
            listLayout_->removeWidget(row);
            listLayout_->insertWidget(layoutIndex++, row);
        }
    }
    synchronizingReplicaGroupCollapse_ = true;
    for (const auto &group : groups) {
        const bool collapsed = std::any_of(group.cbegin(), group.cend(),
                                           [](const ReplicaRow *row) { return row->collapsed(); });
        for (auto *row : group) {
            if (row->collapsed() != collapsed) {
                row->setCollapsed(collapsed);
            }
        }
        QList<ReplicaRow *> matchingRows;
        for (auto *row : group) {
            if (matchesCurrentFilters(row)) {
                matchingRows.append(row);
            } else {
                row->setCollapsedMembers({});
                row->setVisible(false);
            }
        }
        matchingRowCount += matchingRows.size();
        if (matchingRows.isEmpty()) {
            continue;
        }
        if (collapsed) {
            // A hidden member can change the visible summary without regrouping the list.
            QList<ReplicaId> members;
            for (const auto *row : matchingRows) { members.append(row->replicaId()); }
            for (const auto id : std::as_const(members)) { collapsedGroups_.insert(id, members); }
            refreshCollapsedStatistics(members);
        }
        const int representativeIndex = collapsed ? 0 : matchingRows.size() / 2;
        for (int index = 0; index < matchingRows.size(); ++index) {
            auto *row = matchingRows[index];
            const bool representative = index == representativeIndex;
            row->setCollapsedMembers(collapsed && representative ? matchingRows : QList<ReplicaRow *>{});
            row->setVisible(!collapsed || representative);
            row->setGroupPresentation(index, matchingRows.size(), representative);
        }
    }
    synchronizingReplicaGroupCollapse_ = false;
    const bool noReplicas = rows_.isEmpty();
    emptyState_->setText(noReplicas ? QStringLiteral("还没有小窗\n点击首页“生成小窗”开始")
                                    : QStringLiteral("没有符合筛选条件的小窗"));
    emptyState_->setVisible(noReplicas || matchingRowCount == 0);
    refreshReplicaListSize();
    QTimer::singleShot(0, this, &ReplicaListPage::refreshReplicaGroupBars);
}
bool ReplicaListPage::matchesCurrentFilters(const ReplicaRow *row) const
{
    const QString sourceFilter = sourceFilterCombo_->currentData().toString();
    const QString regionFilter = regionFilterCombo_->currentData().toString();
    return (sourceFilter.isEmpty() ||
            row->sourceCombo()->currentText().compare(sourceFilter, Qt::CaseInsensitive) == 0) &&
           (regionFilter.isEmpty() ||
            row->currentRegionFilterName().compare(regionFilter, Qt::CaseInsensitive) == 0);
}
void ReplicaListPage::refreshReplicaFilters()
{
    if (sourceFilterCombo_ == nullptr || regionFilterCombo_ == nullptr) {
        return;
    }

    const QString selectedSource = sourceFilterCombo_->currentIndex() > 0
                                       ? sourceFilterCombo_->currentData().toString()
                                       : QString();
    const QString selectedRegion = regionFilterCombo_->currentIndex() > 0
                                       ? regionFilterCombo_->currentData().toString()
                                       : QString();
    const QSignalBlocker sourceBlocker(sourceFilterCombo_);
    const QSignalBlocker regionBlocker(regionFilterCombo_);

    QStringList sourceNames;
    for (auto *row : orderedRows()) {
        const QString sourceName = row->sourceCombo()->currentText().trimmed();
        if (!sourceName.isEmpty() && !sourceNames.contains(sourceName, Qt::CaseInsensitive)) {
            sourceNames.append(sourceName);
        }
    }
    std::sort(sourceNames.begin(), sourceNames.end(),
              [](const QString &left, const QString &right) {
                  return QString::compare(left, right, Qt::CaseInsensitive) < 0;
              });
    sourceFilterCombo_->clear();
    sourceFilterCombo_->addItem(QStringLiteral("全部源窗口"), QString());
    for (const auto &sourceName : sourceNames) {
        sourceFilterCombo_->addItem(sourceName, sourceName);
    }
    const int sourceIndex =
        selectedSource.isEmpty() ? 0 : sourceFilterCombo_->findData(selectedSource);
    sourceFilterCombo_->setCurrentIndex(sourceIndex >= 0 ? sourceIndex : 0);

    const QString activeSource = sourceFilterCombo_->currentIndex() > 0
                                     ? sourceFilterCombo_->currentData().toString()
                                     : QString();
    QStringList regionNames;
    for (auto *row : orderedRows()) {
        if (!activeSource.isEmpty() &&
            row->sourceCombo()->currentText().compare(activeSource, Qt::CaseInsensitive) != 0) {
            continue;
        }
        const QString regionName = row->currentRegionFilterName();
        if (!regionNames.contains(regionName, Qt::CaseInsensitive)) {
            regionNames.append(regionName);
        }
    }
    std::sort(regionNames.begin(), regionNames.end(),
              [](const QString &left, const QString &right) {
                  return QString::compare(left, right, Qt::CaseInsensitive) < 0;
              });
    regionFilterCombo_->clear();
    regionFilterCombo_->addItem(QStringLiteral("全部区域"), QString());
    for (const auto &regionName : regionNames) {
        regionFilterCombo_->addItem(regionName, regionName);
    }
    const int regionIndex =
        selectedRegion.isEmpty() ? 0 : regionFilterCombo_->findData(selectedRegion);
    regionFilterCombo_->setCurrentIndex(regionIndex >= 0 ? regionIndex : 0);
}
void ReplicaListPage::refreshReplicaGroupBars()
{
    qDeleteAll(replicaGroupBars_);
    replicaGroupBars_.clear();
    if (listScroll_ == nullptr || listScroll_->widget() == nullptr) {
        return;
    }
    auto *host = listScroll_->widget();
    for (const auto &group : replicaGroups()) {
        if (group.size() < 2) {
            continue;
        }
        ReplicaRow *firstVisible = nullptr;
        ReplicaRow *lastVisible = nullptr;
        for (auto *row : group) {
            if (!row->isHidden()) {
                if (firstVisible == nullptr) {
                    firstVisible = row;
                }
                lastVisible = row;
            }
        }
        if (firstVisible == nullptr || lastVisible == nullptr) {
            continue;
        }
        auto *bar = new QFrame(host);
        bar->setObjectName(QStringLiteral("sourceGroupBar"));
        bar->setAttribute(Qt::WA_TransparentForMouseEvents);
        const QRect firstGeometry = firstVisible->geometry();
        const QRect lastGeometry = lastVisible->geometry();
        bar->setGeometry(firstGeometry.left() + 15, firstGeometry.top(), 4,
                         lastGeometry.bottom() - firstGeometry.top() + 1);
        bar->show();
        bar->raise();
        replicaGroupBars_.append(bar);
    }
}
void ReplicaListPage::synchronizeReplicaGroupCollapse(ReplicaId id, bool collapsed)
{
    if (synchronizingReplicaGroupCollapse_) {
        return;
    }
    for (const auto &group : replicaGroups()) {
        const bool contains =
            std::any_of(group.cbegin(), group.cend(),
                        [id](const ReplicaRow *row) { return row->replicaId() == id; });
        if (!contains) {
            continue;
        }
        synchronizingReplicaGroupCollapse_ = true;
        for (auto *row : group) {
            row->setCollapsed(collapsed);
        }
        synchronizingReplicaGroupCollapse_ = false;
        refreshReplicaGroups();
        emit persistRequested();
        return;
    }
}
void ReplicaListPage::refreshReplicaListSize()
{
    if (listScroll_ == nullptr) {
        return;
    }
    QWidget *host = listScroll_->widget();
    if (host == nullptr) {
        return;
    }
    host->setMinimumHeight(host->sizeHint().height());
    host->adjustSize();
    listScroll_->verticalScrollBar()->setRange(
        0, qMax(0, host->height() - listScroll_->viewport()->height()));
}

void ReplicaListPage::setEntries(const QList<ReplicaId> &order,
                                 const QHash<ReplicaId, ReplicaRow *> &rows,
                                 const QHash<ReplicaId, ReplicaWindow *> &windows)
{
    orderedIds_ = order;
    rows_ = rows;
    windows_ = windows;
}
QList<ReplicaRow *> ReplicaListPage::orderedRows() const
{
    QList<ReplicaRow *> result;
    for (const auto id : orderedIds_) {
        if (auto *row = rows_.value(id)) {
            result.append(row);
        }
    }
    return result;
}
void ReplicaListPage::addRow(ReplicaRow *row)
{
    connect(row, &ReplicaRow::samplingActiveChanged, this, [this, id = row->replicaId()] {
        refreshCollapsedStatistics(collapsedGroups_.value(id));
    });
    listLayout_->insertWidget(listLayout_->count() - 1, row);
}
void ReplicaListPage::ensureRowVisible(ReplicaRow *row)
{
    if (row) {
        listScroll_->ensureWidgetVisible(row, 0, 0);
    }
}
void ReplicaListPage::setSizeLocked(bool locked)
{
    const QSignalBlocker blocker(lockReplicaSizeCheckBox_);
    lockReplicaSizeCheckBox_->setChecked(locked);
}
