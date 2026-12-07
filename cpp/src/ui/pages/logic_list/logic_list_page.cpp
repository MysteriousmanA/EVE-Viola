#include "ui/common/editor_dialogs.h"
#include "ui/pages/logic_list/logic_list_page.h"
#include "config/logic_binding_keys.h"
#include "features/color_rule/logic_binding_source.h"
#include "ui/common/page_widgets.h"
#include "ui/replica_row/scroll_passthrough_controls.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QString sourceDisplayName(const QString& title)
{
    return title.startsWith(QStringLiteral("EVE - "), Qt::CaseInsensitive)
        ? title.mid(6) : title;
}
}

LogicListPage::LogicListPage(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("logicListPage"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);
    layout->addWidget(PageWidgets::makeHeading(QStringLiteral("逻辑列表")));
    layout->addWidget(PageWidgets::makeDescription(QStringLiteral(
        "为一个或多个账号启用已创建的图色规则。每个账号的同一规则只需添加一次，停用后仍保留。")));
    auto* actions = new QHBoxLayout;
    auto* add = new QPushButton(QStringLiteral("＋ 添加逻辑"));
    add->setObjectName(QStringLiteral("addLogicBinding"));
    add->setProperty("accent", true);
    add->setToolTip(QStringLiteral("选择图色逻辑和账号"));
    auto* refresh = new QPushButton(QStringLiteral("刷新源窗口"));
    refresh->setObjectName(QStringLiteral("refreshLogicSources"));
    actions->addWidget(add);
    actions->addWidget(refresh);
    actions->addStretch(1);
    auto* filters = new QHBoxLayout;
    sourceFilter_ = new ReplicaRowUi::ScrollPassthroughCombo;
    sourceFilter_->setObjectName(QStringLiteral("logicSourceFilter"));
    sourceFilter_->addItem(QStringLiteral("全部源窗口"));
    sourceFilter_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    logicFilter_ = new ReplicaRowUi::ScrollPassthroughCombo;
    logicFilter_->setObjectName(QStringLiteral("logicNameFilter"));
    logicFilter_->addItem(QStringLiteral("全部逻辑"), 0);
    logicFilter_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    auto* resetFilters = new QPushButton(QStringLiteral("重置筛选"));
    resetFilters->setObjectName(QStringLiteral("resetLogicFilters"));
    filters->addWidget(new QLabel(QStringLiteral("源窗口")));
    filters->addWidget(sourceFilter_, 1);
    filters->addWidget(new QLabel(QStringLiteral("逻辑名")));
    filters->addWidget(logicFilter_, 1);
    filters->addWidget(resetFilters);
    auto* collapseAll = new QPushButton(QStringLiteral("全部折叠"));
    collapseAll->setObjectName(QStringLiteral("collapseAllLogicGroups"));
    auto* expandAll = new QPushButton(QStringLiteral("全部展开"));
    expandAll->setObjectName(QStringLiteral("expandAllLogicGroups"));
    actions->addWidget(collapseAll);
    actions->addWidget(expandAll);
    connect(collapseAll, &QPushButton::clicked, this, [this] {
        for (const auto& group : groups_) { collapsedGroups_.insert(group.key); }
        applyFilters();
    });
    connect(expandAll, &QPushButton::clicked, this, [this] {
        collapsedGroups_.clear();
        applyFilters();
    });
    layout->addLayout(actions);
    layout->addLayout(filters);
    connect(sourceFilter_, &QComboBox::currentIndexChanged, this, &LogicListPage::applyFilters);
    connect(logicFilter_, &QComboBox::currentIndexChanged, this, &LogicListPage::applyFilters);
    connect(resetFilters, &QPushButton::clicked, this, [this] {
        sourceFilter_->setCurrentIndex(0);
        logicFilter_->setCurrentIndex(0);
    });
    table_ = new QTableWidget(0, 5);
    table_->setObjectName(QStringLiteral("logicBindingTable"));
    table_->setHorizontalHeaderLabels({QStringLiteral("启用"), QStringLiteral("图色逻辑"),
        QStringLiteral("源窗口（全部条件槽共用）"), QStringLiteral("状态"), QStringLiteral("操作")});
    PageWidgets::configureTable(table_);
    table_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    auto* header = table_->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    header->setSectionResizeMode(2, QHeaderView::Stretch);
    header->setSectionResizeMode(4, QHeaderView::Fixed);
    header->resizeSection(4, 80);
    emptyState_ = PageWidgets::makeDescription({});
    layout->addWidget(emptyState_);
    layout->addWidget(table_, 1);
    applyFilters();
    connect(add, &QPushButton::clicked, this, &LogicListPage::chooseLogicAndSources);
    connect(refresh, &QPushButton::clicked, this, &LogicListPage::refreshRequested);
}

void LogicListPage::chooseLogicAndSources()
{
    EditorDialogs::Dialog dialog(this);
    dialog.setObjectName(QStringLiteral("logicSourceSelectionDialog"));
    dialog.setWindowTitle(QStringLiteral("添加逻辑"));
    dialog.resize(420, 360);
    auto* layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(QStringLiteral("图色逻辑")));
    auto* rules = new QComboBox;
    rules->setObjectName(QStringLiteral("logicDefinitionChoice"));
    for (const auto& rule : lastRules_) {
        rules->addItem(QStringLiteral("#%1 %2").arg(rule.number).arg(rule.note), rule.number);
    }
    if (rules->count()) {
        rules->setCurrentIndex(qMax(0, rules->findData(lastAddedRule_)));
    } else {
        rules->setPlaceholderText(QStringLiteral("请先在“图色逻辑”页创建逻辑"));
        rules->setEnabled(false);
    }
    layout->addWidget(rules);
    layout->addWidget(new QLabel(QStringLiteral("账号（可多选）")));
    auto* choices = new QListWidget;
    choices->setObjectName(QStringLiteral("logicSourceChoices"));
    QSet<QString> seen;
    for (const auto& source : lastSources_) {
        const auto key = logicAccountKey(source.title, source.processName);
        if (source.title.isEmpty() || seen.contains(key)) { continue; }
        seen.insert(key);
        auto* item = new QListWidgetItem(sourceDisplayName(source.title), choices);
        item->setData(Qt::UserRole, QVariant::fromValue(source));
        item->setCheckState(Qt::Unchecked);
    }
    if (choices->count() == 0) {
        layout->addWidget(new QLabel(QStringLiteral("未找到可用账号，请关闭后刷新源窗口。")));
    }
    layout->addWidget(choices, 1);
    auto* selectAll = new QCheckBox(QStringLiteral("全选可用账号"));
    selectAll->setObjectName(QStringLiteral("selectAllLogicSources"));
    layout->addWidget(selectAll);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto* confirm = buttons->button(QDialogButtonBox::Ok);
    confirm->setText(QStringLiteral("添加"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);

    const auto updateSelection = [choices, selectAll, confirm] {
        int available = 0, checked = 0;
        for (int i = 0; i < choices->count(); ++i) {
            const auto* item = choices->item(i);
            if (!(item->flags() & Qt::ItemIsEnabled)) { continue; }
            ++available;
            if (item->checkState() == Qt::Checked) { ++checked; }
        }
        const QSignalBlocker blocker(selectAll);
        selectAll->setEnabled(available > 0);
        selectAll->setChecked(available > 0 && checked == available);
        confirm->setEnabled(checked > 0);
    };
    const auto updateAccounts = [this, rules, choices, updateSelection] {
        const QSignalBlocker blocker(choices);
        const int number = rules->currentData().toInt();
        const auto owners = logicBindingOwners(lastBindings_);
        for (int i = 0; i < choices->count(); ++i) {
            auto* item = choices->item(i);
            const auto source = item->data(Qt::UserRole).value<WindowInfo>();
            const bool taken = owners.contains({number, logicAccountKey(source.title, source.processName)});
            const bool available = number > 0 && !taken;
            item->setText(sourceDisplayName(source.title) + (taken ? QStringLiteral("（已添加）") : QString{}));
            item->setFlags(item->flags().setFlag(Qt::ItemIsEnabled, available));
            if (!available) { item->setCheckState(Qt::Unchecked); }
        }
        updateSelection();
    };
    connect(rules, &QComboBox::currentIndexChanged, &dialog, updateAccounts);
    connect(choices, &QListWidget::itemChanged, &dialog, updateSelection);
    connect(selectAll, &QCheckBox::toggled, &dialog, [choices, updateSelection](bool checked) {
        const QSignalBlocker blocker(choices);
        for (int i = 0; i < choices->count(); ++i) {
            auto* item = choices->item(i);
            if (item->flags() & Qt::ItemIsEnabled) {
                item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
            }
        }
        updateSelection();
    });
    updateAccounts();
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) { return; }
    QList<WindowInfo> selected;
    for (int i = 0; i < choices->count(); ++i) {
        const auto* item = choices->item(i);
        if ((item->flags() & Qt::ItemIsEnabled) && item->checkState() == Qt::Checked) {
            selected.append(item->data(Qt::UserRole).value<WindowInfo>());
        }
    }
    if (!selected.isEmpty()) {
        lastAddedRule_ = rules->currentData().toInt();
        emit addForSourcesRequested(lastAddedRule_, selected);
    }
}
void LogicListPage::setConfiguration(const QList<ColorRule>& rules,
    const QList<LogicBindingConfig>& bindings, const QList<WindowInfo>& sources,
    const QHash<QString, QString>& statuses)
{
    if (lastRules_ == rules && lastBindings_ == bindings && lastSources_ == sources && lastStatuses_ == statuses) { return; }
    lastRules_ = rules; lastBindings_ = bindings; lastSources_ = sources; lastStatuses_ = statuses;
    const auto owners = logicBindingOwners(bindings);
    QHash<int, QString> labels;
    for (const auto& rule : rules) {
        labels.insert(rule.number, QStringLiteral("#%1 %2").arg(rule.number).arg(rule.note));
    }
    const auto selectedSourceFilter = sourceFilter_->currentData();
    const int selectedLogicFilter = logicFilter_->currentData().toInt();
    const QSignalBlocker sourceFilterBlocker(sourceFilter_);
    const QSignalBlocker logicFilterBlocker(logicFilter_);
    sourceFilter_->clear();
    sourceFilter_->addItem(QStringLiteral("全部源窗口"));
    logicFilter_->clear();
    logicFilter_->addItem(QStringLiteral("全部逻辑"), 0);
    QSet<QString> sourceTitles;
    QSet<int> ruleNumbers;
    for (const auto& binding : bindings) {
        if (!sourceTitles.contains(binding.sourceTitle)) {
            sourceTitles.insert(binding.sourceTitle);
            sourceFilter_->addItem(binding.sourceTitle.isEmpty() ? QStringLiteral("未选择源窗口")
                : sourceDisplayName(binding.sourceTitle), binding.sourceTitle);
        }
        if (!ruleNumbers.contains(binding.ruleNumber)) {
            ruleNumbers.insert(binding.ruleNumber);
            logicFilter_->addItem(labels.value(binding.ruleNumber,
                QStringLiteral("已删除逻辑 #%1").arg(binding.ruleNumber)), binding.ruleNumber);
        }
    }
    sourceFilter_->setCurrentIndex(qMax(0, sourceFilter_->findData(selectedSourceFilter)));
    logicFilter_->setCurrentIndex(qMax(0, logicFilter_->findData(selectedLogicFilter)));
    groups_.clear();
    QHash<QString, int> groupIndices;
    for (int index = 0; index < bindings.size(); ++index) {
        const auto& binding = bindings[index];
        // Keep the group stable when a source disappears or restarts.
        const auto key = logicAccountKey(binding.sourceTitle, binding.sourceProcessName);
        auto groupIndex = groupIndices.value(key, -1);
        if (groupIndex < 0) {
            groupIndex = groups_.size();
            groupIndices.insert(key, groupIndex);
            groups_.append({key, binding.sourceTitle, {}});
        }
        groups_[groupIndex].bindings.append(index);
    }
    std::stable_sort(groups_.begin(), groups_.end(), [](const auto& left, const auto& right) {
        if (left.title.isEmpty() != right.title.isEmpty()) { return !left.title.isEmpty(); }
        return QString::compare(sourceDisplayName(left.title), sourceDisplayName(right.title),
            Qt::CaseInsensitive) < 0;
    });
    table_->clearSpans();
    table_->setRowCount(0);
    table_->setRowCount(bindings.size() + groups_.size());
    bindingRows_.resize(bindings.size());
    int nextRow = 0;
    for (auto& group : groups_) {
        group.headerRow = nextRow++;
        table_->setSpan(group.headerRow, 0, 1, table_->columnCount());
        group.toggle = new QPushButton;
        group.toggle->setObjectName(QStringLiteral("logicSourceGroupToggle"));
        group.toggle->setProperty("sourceTitle", group.title);
        group.toggle->setProperty("groupKey", group.key);
        group.toggle->setStyleSheet(QStringLiteral("text-align: left; font-weight: bold; padding: 6px 10px;"));
        table_->setCellWidget(group.headerRow, 0, group.toggle);
        connect(group.toggle, &QPushButton::clicked, this, [this, key = group.key] {
            if (collapsedGroups_.contains(key)) { collapsedGroups_.remove(key); }
            else { collapsedGroups_.insert(key); }
            applyFilters();
        });
        for (const int index : group.bindings) { bindingRows_[index] = nextRow++; }
    }
    for (int index = 0; index < bindings.size(); ++index) {
        const int row = bindingRows_[index];
        const auto binding = bindings[index];
        auto* enabled = new QCheckBox;
        enabled->setObjectName(QStringLiteral("logicBindingEnabled_%1").arg(binding.id));
        enabled->setChecked(binding.enabled);
        table_->setCellWidget(row, 0, enabled);
        table_->setItem(row, 1, PageWidgets::item(labels.value(binding.ruleNumber,
            QStringLiteral("已删除逻辑 #%1").arg(binding.ruleNumber))));
        auto* source = new ReplicaRowUi::ScrollPassthroughCombo;
        source->setObjectName(QStringLiteral("logicBindingSource_%1").arg(binding.id));
        source->addItem(QStringLiteral("选择源窗口…"), QVariant::fromValue(WindowInfo{}));
        int selectedSource = 0;
        const auto* resolved = resolveLogicBindingSource(binding, sources);
        for (const auto& window : sources) {
            const int owner = owners.value({binding.ruleNumber, logicAccountKey(window.title, window.processName)}, -1);
            const bool taken = owner >= 0 && owner != index;
            source->addItem(sourceDisplayName(window.title) + (taken ? QStringLiteral("（已添加）") : QString{}),
                QVariant::fromValue(window));
            if (taken) {
                auto* model = qobject_cast<QStandardItemModel*>(source->model());
                model->item(source->count() - 1)->setEnabled(false);
            }
            if (&window == resolved) {
                selectedSource = source->count() - 1;
            }
        }
        if (!selectedSource && !binding.sourceTitle.isEmpty()) {
            source->addItem(QStringLiteral("暂未找到 · %1").arg(sourceDisplayName(binding.sourceTitle)),
                QVariant::fromValue(WindowInfo{0, binding.sourceTitle}));
            selectedSource = source->count() - 1;
        }
        source->setCurrentIndex(selectedSource);
        table_->setCellWidget(row, 2, source);
        table_->setItem(row, 3, PageWidgets::item(statuses.value(binding.id, QStringLiteral("待绑定"))));
        auto* remove = new QPushButton(QStringLiteral("移除"));
        table_->setCellWidget(row, 4, remove);
        connect(enabled, &QCheckBox::toggled, this, [this, id = binding.id](bool value) { emit enabledChanged(id, value); });
        connect(source, &QComboBox::activated, this, [this, source, id = binding.id] {
            emit sourceChanged(id, source->currentData().value<WindowInfo>());
        });
        connect(remove, &QPushButton::clicked, this, [this, id = binding.id] { emit removeRequested(id); });
    }
    table_->resizeRowsToContents();
    applyFilters();
}

void LogicListPage::applyFilters()
{
    const auto source = sourceFilter_->currentData();
    const int ruleNumber = logicFilter_->currentData().toInt();
    bool hasMatches = false;
    for (const auto& group : groups_) {
        const bool collapsed = collapsedGroups_.contains(group.key);
        int matching = 0;
        for (const int index : group.bindings) {
            const auto& binding = lastBindings_[index];
            const bool matches = (!source.isValid() || binding.sourceTitle == source.toString())
                && (ruleNumber <= 0 || binding.ruleNumber == ruleNumber);
            if (matches) { ++matching; }
            table_->setRowHidden(bindingRows_[index], !matches || collapsed);
        }
        table_->setRowHidden(group.headerRow, matching == 0);
        hasMatches |= matching > 0;
        group.toggle->setText(QStringLiteral("%1 %2 · %3 条逻辑")
            .arg(collapsed ? QStringLiteral("▶") : QStringLiteral("▼"),
                group.title.isEmpty() ? QStringLiteral("未选择源窗口") : sourceDisplayName(group.title))
            .arg(matching));
        group.toggle->setToolTip(collapsed ? QStringLiteral("展开该源窗口的逻辑")
            : QStringLiteral("折叠该源窗口的逻辑"));
    }
    emptyState_->setText(lastRules_.isEmpty()
        ? QStringLiteral("请先在“图色逻辑”页新增规则。")
        : lastBindings_.isEmpty()
            ? QStringLiteral("还没有为账号添加规则。点击“添加逻辑”开始。")
            : QStringLiteral("没有符合条件的逻辑，可点击“重置筛选”。"));
    emptyState_->setVisible(!hasMatches);
}
