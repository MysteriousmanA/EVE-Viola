#include "ui/pages/quick_switch/quick_switch_page.h"
#include "features/quick_switch/account_order.h"
#include "ui/common/page_widgets.h"
#include "ui/replica_row/scroll_passthrough_controls.h"

#include <algorithm>
#include <QEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

using namespace PageWidgets;

namespace
{
class MembershipDelegate final : public QStyledItemDelegate
{
  public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        option->features.setFlag(QStyleOptionViewItem::HasCheckIndicator, false);
        option->features.setFlag(QStyleOptionViewItem::HasDisplay);
        option->displayAlignment = Qt::AlignCenter;
        if (option->checkState == Qt::Checked) {
            option->text = QStringLiteral("✓");
            option->backgroundBrush = QColor(11, 116, 102);
            option->palette.setColor(QPalette::Text, Qt::white);
        } else {
            option->text.clear();
        }
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override
    {
        if (event->type() == QEvent::KeyPress) {
            return QStyledItemDelegate::editorEvent(event, model, option, index);
        }
        if (event->type() != QEvent::MouseButtonRelease || !(index.flags() & Qt::ItemIsEnabled)
            || !(index.flags() & Qt::ItemIsUserCheckable)) {
            return false;
        }
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton || !option.rect.contains(mouse->position().toPoint())) {
            return false;
        }
        const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        return model->setData(index, checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
    }
};

void fitAccountRows(QTableWidget *table)
{
    table->ensurePolished();
    // QTableWidget::item in theme.h reserves 8 px horizontally and 6 px vertically
    // on each side. Embedded widgets also need room for the grid line.
    constexpr int cellWidthExtra = 2 * 8 + 1;
    constexpr int cellHeightExtra = 2 * 6 + 1;
    if (table->rowCount() > 0) {
        for (int column = 0; column < table->columnCount(); ++column) {
            auto *editor = table->cellWidget(0, column);
            if (!editor) {
                continue;
            }
            editor->ensurePolished();
            table->verticalHeader()->setMinimumSectionSize(editor->sizeHint().height() + cellHeightExtra);
            if (qobject_cast<QPushButton *>(editor)) {
                table->horizontalHeader()->setSectionResizeMode(column, QHeaderView::Fixed);
                table->setColumnWidth(column, editor->sizeHint().width() + cellWidthExtra);
            }
        }
    }
    table->resizeRowsToContents();
    fitTableHeightToRows(table);
}

// The page owns scrolling. Refit when the window stylesheet or the display font changes.
class AccountTable final : public QTableWidget
{
  public:
    AccountTable(const QString &name, const QStringList &headers, QWidget *parent)
        : QTableWidget(0, headers.size(), parent)
    {
        setObjectName(name);
        configureTable(this);
        setHorizontalHeaderLabels(headers);
        setSelectionMode(NoSelection);
        setWordWrap(false);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        horizontalHeader()->setStretchLastSection(false);
        horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    }

  protected:
    void showEvent(QShowEvent *event) override
    {
        QTableWidget::showEvent(event);
        fitAccountRows(this);
    }

    void changeEvent(QEvent *event) override
    {
        QTableWidget::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
            fitAccountRows(this);
        }
    }

    void wheelEvent(QWheelEvent *event) override { event->ignore(); }
};

QComboBox *groupSelector(const QString &name, QWidget *parent)
{
    auto *combo = new ReplicaRowUi::ScrollPassthroughCombo(parent);
    combo->setObjectName(name);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(10);
    return combo;
}

QString defaultGroupName(int index)
{
    return QStringLiteral("循环组 %1").arg(index + 1);
}
} // namespace

void QuickSwitchPage::buildAccountControls(QVBoxLayout *layout)
{
    auto *panel = new QGroupBox(QStringLiteral("循环组"), this);
    auto *body = new QVBoxLayout(panel);
    layout->addWidget(panel);

    auto *selectors = new QGridLayout;
    activeGroup_ = groupSelector(QStringLiteral("activeCycleGroup"), panel);
    activeGroup_->addItem(QStringLiteral("不启用（全部客户端）"), -1);
    editGroup_ = groupSelector(QStringLiteral("editCycleGroup"), panel);
    for (int index = 0; index < kMaxCycleGroups; ++index) {
        activeGroup_->addItem(defaultGroupName(index), index);
        editGroup_->addItem(defaultGroupName(index), index);
    }
    groupName_ = new QLineEdit(panel);
    groupName_->setObjectName(QStringLiteral("cycleGroupName"));
    auto *activeLabel = new QLabel(QStringLiteral("启用组"), panel);
    auto *editLabel = new QLabel(QStringLiteral("编辑组"), panel);
    auto *nameLabel = new QLabel(QStringLiteral("组名"), panel);
    activeLabel->setBuddy(activeGroup_);
    editLabel->setBuddy(editGroup_);
    nameLabel->setBuddy(groupName_);
    selectors->addWidget(activeLabel, 0, 0);
    selectors->addWidget(activeGroup_, 0, 1, 1, 3);
    selectors->addWidget(makeDescription(QStringLiteral(
        "启用后，上一个和下一个只在组内在线账号之间循环。前台账号不在组内时，按键不切换。"
        "编辑其他组不会改变当前启用的组。")), 1, 0, 1, 4);
    selectors->addWidget(editLabel, 2, 0);
    selectors->addWidget(editGroup_, 2, 1);
    selectors->addWidget(nameLabel, 2, 2);
    selectors->addWidget(groupName_, 2, 3);
    selectors->setColumnStretch(1, 1);
    selectors->setColumnStretch(3, 1);
    body->addLayout(selectors);

    connect(activeGroup_, &QComboBox::currentIndexChanged, this,
            [this] { emit activeCycleGroupChanged(activeGroup_->currentData().toInt()); });
    connect(editGroup_, &QComboBox::currentIndexChanged, this, &QuickSwitchPage::refreshGroupEditor);
    connect(groupName_, &QLineEdit::editingFinished, this, [this] {
        const auto name = groupName_->text().trimmed();
        groupName_->setText(name);
        if (name == editedGroup().name) {
            return;
        }
        editedGroup().name = name;
        refreshGroupNames();
        emit cycleGroupChanged(editGroup_->currentIndex(), editedGroup());
    });

    auto *toolbar = new QHBoxLayout;
    accountsSummary_ = makeDescription({});
    accountsSummary_->setObjectName(QStringLiteral("accountsSummary"));
    toolbar->addWidget(accountsSummary_, 1);
    auto *refresh = new QPushButton(QStringLiteral("刷新账号"), panel);
    refresh->setObjectName(QStringLiteral("refreshAccounts"));
    toolbar->addWidget(refresh);
    body->addLayout(toolbar);
    connect(refresh, &QPushButton::clicked, this, &QuickSwitchPage::accountsRefreshRequested);

    accountsTable_ = new AccountTable(QStringLiteral("accountsTable"),
        {QStringLiteral("加入本组"), QStringLiteral("账号名"), QStringLiteral("昵称（所有组共用）")}, panel);
    accountsTable_->setItemDelegateForColumn(0, new MembershipDelegate(accountsTable_));
    accountsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    accountsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    body->addWidget(accountsTable_);
    connect(accountsTable_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *cell) {
        if (cell->column() == 0) {
            setMembership(cell->data(Qt::UserRole).toString(), cell->checkState() == Qt::Checked);
        }
    });

    auto *orderBar = new QHBoxLayout;
    orderSummary_ = makeDescription({});
    orderSummary_->setObjectName(QStringLiteral("cycleOrderSummary"));
    orderBar->addWidget(orderSummary_, 1);
    resetOrder_ = new QPushButton(QStringLiteral("恢复默认顺序"), panel);
    resetOrder_->setObjectName(QStringLiteral("resetCycleOrder"));
    orderBar->addWidget(resetOrder_);
    body->addLayout(orderBar);
    connect(resetOrder_, &QPushButton::clicked, this, [this] {
        auto &group = editedGroup();
        group.customOrder = false;
        group.members = orderedCycleMembers(group, accounts_);
        refreshMembers();
        emit cycleGroupChanged(editGroup_->currentIndex(), group);
    });

    membersTable_ = new AccountTable(QStringLiteral("cycleMembersTable"),
        {QStringLiteral("循环顺序"), QStringLiteral("上移"), QStringLiteral("下移"), QStringLiteral("移除")}, panel);
    membersTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    body->addWidget(membersTable_);
    setAccounts({}, {});
}

CycleGroup &QuickSwitchPage::editedGroup()
{
    return groups_.at(editGroup_->currentIndex());
}

void QuickSwitchPage::refreshGroupNames()
{
    for (int index = 0; index < kMaxCycleGroups; ++index) {
        const auto &name = groups_.at(index).name;
        const auto label = name.isEmpty() ? defaultGroupName(index)
                                         : QStringLiteral("%1 · %2").arg(index + 1).arg(name);
        activeGroup_->setItemText(index + 1, label);
        editGroup_->setItemText(index, label);
    }
}

void QuickSwitchPage::setAccounts(const QStringList &liveWindowTitles, const QuickSwitchConfig &config)
{
    accounts_ = config.accounts;
    groups_ = config.cycleGroups;
    const QSignalBlocker activeBlocker(activeGroup_);
    refreshGroupNames();
    activeGroup_->setCurrentIndex(qMax(0, activeGroup_->findData(config.activeCycleGroup)));

    CycleGroup online;
    QSet<QString> seen;
    for (const auto &title : liveWindowTitles) {
        if (!title.trimmed().isEmpty() && !seen.contains(title)) {
            online.members.append(title);
            seen.insert(title);
        }
    }
    const auto titles = orderedCycleMembers(online, {});
    accountsSummary_->setText(titles.isEmpty()
        ? QStringLiteral("未检测到在线账号。启动客户端后点击“刷新账号”。")
        : QStringLiteral("%1 个在线账号。点击“加入本组”列可加入或移出当前编辑组，同一账号可以加入多个组。昵称留空时使用账号名。")
              .arg(titles.size()));

    const QSignalBlocker tableBlocker(accountsTable_);
    accountsTable_->setRowCount(titles.size());
    for (int row = 0; row < titles.size(); ++row) {
        const auto &title = titles.at(row);
        const auto name = accountName(title);
        auto *check = item({});
        check->setData(Qt::UserRole, title);
        check->setData(Qt::AccessibleTextRole, QStringLiteral("将 %1 加入本组").arg(name));
        check->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        accountsTable_->setItem(row, 0, check);
        accountsTable_->setItem(row, 1, item(name));

        auto *nickname = qobject_cast<QLineEdit *>(accountsTable_->cellWidget(row, 2));
        if (!nickname) {
            nickname = new QLineEdit(accountsTable_);
            nickname->setObjectName(QStringLiteral("accountNickname%1").arg(row));
            nickname->setMaxLength(32);
            accountsTable_->setCellWidget(row, 2, nickname);
            connect(nickname, &QLineEdit::editingFinished, this, [this, row, nickname] {
                const auto *current = accountsTable_->item(row, 0);
                if (!current) {
                    return;
                }
                const auto text = nickname->text().trimmed();
                nickname->setText(text);
                updateNickname(current->data(Qt::UserRole).toString(), text);
            });
        }
        nickname->setText(accountNickname(title, accounts_));
        nickname->setPlaceholderText(name);
        nickname->setAccessibleName(QStringLiteral("%1 的账号昵称").arg(name));
    }
    refreshGroupEditor();
    fitAccountRows(accountsTable_);
    accountsTable_->setVisible(!titles.isEmpty());
}

void QuickSwitchPage::refreshGroupEditor()
{
    groupName_->setPlaceholderText(defaultGroupName(editGroup_->currentIndex()));
    groupName_->setText(editedGroup().name);
    const auto &members = editedGroup().members;
    const QSet<QString> included(members.cbegin(), members.cend());
    const QSignalBlocker blocker(accountsTable_);
    for (int row = 0; row < accountsTable_->rowCount(); ++row) {
        auto *check = accountsTable_->item(row, 0);
        check->setCheckState(included.contains(check->data(Qt::UserRole).toString())
                                 ? Qt::Checked : Qt::Unchecked);
    }
    refreshMembers();
}

void QuickSwitchPage::refreshMembers()
{
    const auto &group = editedGroup();
    const auto titles = orderedCycleMembers(group, accounts_);
    resetOrder_->setEnabled(group.customOrder);
    const auto orderHint = group.customOrder
        ? QStringLiteral("按手动顺序循环，新成员排在末尾。")
        : QStringLiteral("按昵称排序，昵称为空时按账号名排序。上移或下移可改为手动排序。");
    orderSummary_->setText(QStringLiteral("本组共 %1 个账号，切换时跳过离线账号。%2")
                               .arg(titles.size()).arg(orderHint));

    QSet<QString> online;
    for (int row = 0; row < accountsTable_->rowCount(); ++row) {
        online.insert(accountsTable_->item(row, 0)->data(Qt::UserRole).toString());
    }
    membersTable_->setRowCount(titles.size());
    for (int row = 0; row < titles.size(); ++row) {
        const auto &title = titles.at(row);
        const auto name = accountName(title);
        const auto nickname = accountNickname(title, accounts_);
        auto label = nickname.isEmpty() ? name : QStringLiteral("%1（%2）").arg(nickname, name);
        if (!online.contains(title)) {
            label.prepend(QStringLiteral("（离线）"));
        }
        auto *member = item(QStringLiteral("%1. %2").arg(row + 1).arg(label));
        member->setData(Qt::UserRole, title);
        membersTable_->setItem(row, 0, member);

        // Keep the row controls alive when reordering so successive clicks stay on the same row.
        if (!membersTable_->cellWidget(row, 1)) {
            auto *up = new QPushButton(QStringLiteral("上移"), membersTable_);
            up->setObjectName(QStringLiteral("moveCycleMemberUp%1").arg(row));
            connect(up, &QPushButton::clicked, this, [this, row] { moveMember(row, -1); });
            membersTable_->setCellWidget(row, 1, up);
            auto *down = new QPushButton(QStringLiteral("下移"), membersTable_);
            down->setObjectName(QStringLiteral("moveCycleMemberDown%1").arg(row));
            connect(down, &QPushButton::clicked, this, [this, row] { moveMember(row, 1); });
            membersTable_->setCellWidget(row, 2, down);
            auto *remove = new QPushButton(QStringLiteral("移除"), membersTable_);
            remove->setObjectName(QStringLiteral("removeCycleMember%1").arg(row));
            connect(remove, &QPushButton::clicked, this, [this, row] {
                if (const auto *target = membersTable_->item(row, 0)) {
                    setMembership(target->data(Qt::UserRole).toString(), false);
                }
            });
            membersTable_->setCellWidget(row, 3, remove);
        }
        membersTable_->cellWidget(row, 1)->setEnabled(row > 0);
        membersTable_->cellWidget(row, 2)->setEnabled(row + 1 < titles.size());
    }
    fitAccountRows(membersTable_);
    membersTable_->setVisible(!titles.isEmpty());
}

void QuickSwitchPage::setMembership(const QString &title, bool included)
{
    auto &group = editedGroup();
    if (group.members.contains(title) == included) {
        return;
    }
    if (included) {
        group.members.append(title);
    } else {
        group.members.removeAll(title);
    }
    refreshGroupEditor();
    emit cycleGroupChanged(editGroup_->currentIndex(), group);
}

void QuickSwitchPage::moveMember(int row, int offset)
{
    auto &group = editedGroup();
    auto order = orderedCycleMembers(group, accounts_);
    const int target = row + offset;
    if (row < 0 || row >= order.size() || target < 0 || target >= order.size()) {
        return;
    }
    order.move(row, target);
    group.members = order;
    group.customOrder = true;
    refreshMembers();
    emit cycleGroupChanged(editGroup_->currentIndex(), group);
}

void QuickSwitchPage::updateNickname(const QString &title, const QString &nickname)
{
    if (accountNickname(title, accounts_) == nickname) {
        return;
    }
    const auto it = std::ranges::find(accounts_, title, &AccountConfig::windowTitle);
    if (it == accounts_.end()) {
        accounts_.append(AccountConfig{title, nickname});
    } else {
        it->nickname = nickname;
    }
    refreshMembers();
    emit accountsChanged(accounts_);
}
