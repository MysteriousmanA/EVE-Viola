#include "ui/pages/region_preset/region_preset_page.h"
#include "config/config_validation.h"

#include <algorithm>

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

namespace {
class RegionPresetTable final : public QTableWidget
{
  public:
    using QTableWidget::QTableWidget;

  protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QTableWidget::resizeEvent(event);
        // Reserve room for the interval selector and delete button even on narrow pages.
        const int width = qMax(680, viewport()->width());
        const int nameWidth = width * 28 / 100;
        const int intervalWidth = qMax(112, width * 12 / 100);
        const int actionWidth = width * 12 / 100;
        const int numberWidth = (width - nameWidth - intervalWidth - actionWidth) / 4;
        setColumnWidth(0, width - 4 * numberWidth - intervalWidth - actionWidth);
        for (int column = 1; column <= 4; ++column) {
            setColumnWidth(column, numberWidth);
        }
        setColumnWidth(5, intervalWidth);
        setColumnWidth(6, actionWidth);
    }
};
} // namespace

RegionPresetPage::RegionPresetPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    layout->addWidget(makeHeading(QStringLiteral("区域预设")));
    layout->addWidget(makeDescription(QStringLiteral(
        "框选游戏画面中的区域后，可在小窗右键菜单或图色规则中使用。双击表格中的预设可改名。")));

    auto *saveButton = new QPushButton(QStringLiteral("保存配置"));
    saveButton->setObjectName(QStringLiteral("saveRegionPresetConfiguration"));
    auto *captureButton = new QPushButton(QStringLiteral("框选区域"));
    captureButton->setObjectName(QStringLiteral("captureRegionPreset"));
    captureButton->setProperty("accent", true);
    captureButton->setToolTip(QStringLiteral("在当前最上方的 EVE 游戏画面中框选并保存区域预设"));
    auto *actions = new QHBoxLayout;
    actions->addWidget(captureButton);
    actions->addStretch(1);
    actions->addWidget(saveButton);
    layout->addLayout(actions);

    table_ = new RegionPresetTable(0, 7);
    table_->setObjectName(QStringLiteral("regionPresetTable"));
    table_->setHorizontalHeaderLabels(
        {QStringLiteral("预设名称"), QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("宽"),
         QStringLiteral("高"), QStringLiteral("像素统计间隔"), QStringLiteral("操作")});
    configureTable(table_);
    table_->verticalHeader()->setDefaultSectionSize(47);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    emptyState_ = makeDescription(QStringLiteral("还没有区域预设。打开 EVE 客户端后，点击“框选区域”。"));
    layout->addWidget(emptyState_);
    layout->addWidget(table_, 1);

    connect(saveButton, &QPushButton::clicked, this, &RegionPresetPage::saveRequested);
    connect(captureButton, &QPushButton::clicked, this, &RegionPresetPage::captureRequested);
    connect(table_, &QTableWidget::cellDoubleClicked, this,
            [this](int row, int) { emit renameRequested(row); });
}

void RegionPresetPage::setPresets(const QList<RegionPreset> &presets)
{
    emptyState_->setVisible(presets.isEmpty());
    table_->setRowCount(presets.size());
    for (int row = 0; row < presets.size(); ++row) {
        const auto &preset = presets[row];
        table_->setItem(row, 0, item(preset.name));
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

        auto *deleteButton = new QPushButton(QStringLiteral("删除"));
        deleteButton->setObjectName(QStringLiteral("deleteRegionPresetRow"));
        deleteButton->setToolTip(QStringLiteral("删除区域预设“%1”").arg(preset.name));
        table_->setCellWidget(row, 6, deleteButton);
        connect(deleteButton, &QPushButton::clicked, this,
                [this, row] { emit deleteRequested(row); });
        connect(interval, &QComboBox::currentIndexChanged, this, [this, row](int) {
            auto *combo = static_cast<QComboBox *>(table_->cellWidget(row, 5));
            if (combo != nullptr) {
                emit statisticsIntervalChanged(row, combo->currentData().toInt());
            }
        });
    }
}
