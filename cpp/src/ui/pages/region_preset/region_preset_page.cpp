#include "ui/pages/region_preset/region_preset_page.h"
#include "config/config_validation.h"
#include "ui/common/editor_dialogs.h"

#include <algorithm>
#include <limits>

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSet>
#include <QTableWidget>
#include "ui/replica_row/scroll_passthrough_controls.h"
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/common/page_widgets.h"
using namespace PageWidgets;

class RegionPresetTable final : public QTableWidget
{
  public:
    using QTableWidget::QTableWidget;

    void fitActions()
    {
        minimumActionWidth_ = 190;
        for (int row = 0; row < rowCount(); ++row) {
            if (auto *actions = cellWidget(row, 6)) {
                actions->ensurePolished();
                minimumActionWidth_ = qMax(minimumActionWidth_, actions->sizeHint().width() + 2);
            }
        }
        resizeColumns();
    }

  protected:
    void showEvent(QShowEvent *event) override
    {
        QTableWidget::showEvent(event);
        // The application font and stylesheet may be applied after setPresets().
        fitActions();
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QTableWidget::resizeEvent(event);
        resizeColumns();
    }

  private:
    void resizeColumns()
    {
        const int width = qMax(680, viewport()->width());
        const int intervalWidth = qMax(112, width * 12 / 100);
        const int actionWidth = minimumActionWidth_ + (width - 680) / 10;
        const int remaining = width - intervalWidth - actionWidth;
        const int numberWidth = qMax(46, remaining / 6);
        setColumnWidth(0, qMax(96, remaining - 4 * numberWidth));
        for (int column = 1; column <= 4; ++column) {
            setColumnWidth(column, numberWidth);
        }
        setColumnWidth(5, intervalWidth);
        setColumnWidth(6, actionWidth);
    }

    int minimumActionWidth_{190};
};

RegionPresetPage::RegionPresetPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    layout->addWidget(makeHeading(QStringLiteral("区域预设")));
    layout->addWidget(makeDescription(QStringLiteral(
        "双击名称、X、Y、宽或高可修改对应值。修改宽高时固定左上角。点击“调整区域”可拖动调整监测框和显示框。")));

    table_ = new RegionPresetTable(0, 7);
    table_->setObjectName(QStringLiteral("regionPresetTable"));
    table_->setHorizontalHeaderLabels(
        {QStringLiteral("预设名称"), QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("宽"),
         QStringLiteral("高"), QStringLiteral("像素统计间隔"), QStringLiteral("操作")});
    configureTable(table_);
    table_->verticalHeader()->setDefaultSectionSize(47);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    emptyState_ = makeDescription(QStringLiteral(
        "还没有区域预设。框选区域后，在“小窗列表”中点击“保存为新区域预设”。"));
    layout->addWidget(emptyState_);
    layout->addWidget(table_, 1);

    connect(table_, &QTableWidget::cellDoubleClicked, this, &RegionPresetPage::editCell);
}

void RegionPresetPage::editCell(int row, int column)
{
    if (column == 0) {
        emit renameRequested(row);
        return;
    }
    if (column < 1 || column > 4) { return; }

    const auto original = table_->item(row, 0)->data(Qt::UserRole).value<RegionPreset>();
    QPoint origin = original.region.topLeft();
    QSize size = original.region.size();
    const bool horizontal = column == 1 || column == 3;
    int &coordinate = horizontal ? origin.rx() : origin.ry();
    int &extent = horizontal ? size.rwidth() : size.rheight();
    const bool editSize = column >= 3;
    int &value = editSize ? extent : coordinate;
    constexpr int limit = std::numeric_limits<int>::max();
    const int maximum = editSize ? limit - qMax(0, coordinate) : limit - extent;
    bool accepted = false;
    value = EditorDialogs::getInt(this, QStringLiteral("修改区域预设"),
        table_->horizontalHeaderItem(column)->text(), value,
        editSize ? 1 : std::numeric_limits<int>::min(), maximum, 1, &accepted);
    if (accepted) {
        emit regionEdited(original, QRect(origin, size), original.displayMargins);
    }
}

void RegionPresetPage::setPresets(const QList<RegionPreset> &presets)
{
    emptyState_->setVisible(presets.isEmpty());
    table_->setRowCount(presets.size());
    for (int row = 0; row < presets.size(); ++row) {
        const auto &preset = presets[row];
        table_->setItem(row, 0, item(preset.name));
        table_->item(row, 0)->setData(Qt::UserRole, QVariant::fromValue(preset));
        table_->setItem(row, 1, item(QString::number(preset.region.x())));
        table_->setItem(row, 2, item(QString::number(preset.region.y())));
        table_->setItem(row, 3, item(QString::number(preset.region.width())));
        table_->setItem(row, 4, item(QString::number(preset.region.height())));
        for (int column = 0; column <= 4; ++column) {
            table_->item(row, column)->setTextAlignment(Qt::AlignCenter);
        }

        auto *interval = new ReplicaRowUi::ScrollPassthroughCombo;
        interval->setObjectName(QStringLiteral("regionPresetInterval"));
        interval->addItem(statisticsIntervalLabel(kStatisticsIntervalDisabledMs),
            kStatisticsIntervalDisabledMs);
        for (int milliseconds = kStatisticsIntervalMinimumMs;
             milliseconds <= kStatisticsIntervalMaximumMs;
             milliseconds += kStatisticsIntervalStepMs) {
            interval->addItem(statisticsIntervalLabel(milliseconds), milliseconds);
        }
        interval->setCurrentIndex(interval->findData(preset.statisticsIntervalMs));
        table_->setCellWidget(row, 5, interval);

        auto *actions = new QWidget;
        auto *buttons = new QHBoxLayout(actions);
        buttons->setContentsMargins(3, 2, 3, 2);
        buttons->setSpacing(4);
        const auto &m = preset.displayMargins;
        auto *adjust = new QPushButton(QStringLiteral("调整区域"));
        adjust->setObjectName(QStringLiteral("expandRegionPreset"));
        adjust->setToolTip(QStringLiteral(
            "切换要调整的框，拖动边或角改变大小。调整监测框时，拖动框内可移动它，超出显示框时显示框会自动扩大。\n"
            "滚轮缩放，拖动框外平移画面。Enter 保存，Esc 取消。\n"
            "当前扩充（像素）  左 %1  上 %2  右 %3  下 %4")
                               .arg(m.left()).arg(m.top()).arg(m.right()).arg(m.bottom()));
        buttons->addWidget(adjust, 1);
        connect(adjust, &QPushButton::clicked, this, [this, preset] { emit previewRequested(preset); });
        auto *deleteButton = new QPushButton(QStringLiteral("删除"));
        deleteButton->setObjectName(QStringLiteral("deleteRegionPresetRow"));
        deleteButton->setToolTip(QStringLiteral("删除区域预设“%1”").arg(preset.name));
        buttons->addWidget(deleteButton);
        table_->setCellWidget(row, 6, actions);
        connect(deleteButton, &QPushButton::clicked, this,
                [this, row] { emit deleteRequested(row); });
        connect(interval, &QComboBox::currentIndexChanged, this, [this, row](int) {
            auto *combo = static_cast<QComboBox *>(table_->cellWidget(row, 5));
            if (combo != nullptr) {
                emit statisticsIntervalChanged(row, combo->currentData().toInt());
            }
        });
    }
    table_->fitActions();
}
