#include "ui/replica_row.h"

#include <limits>
#include <utility>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include "ui/replica_row/scroll_passthrough_controls.h"

using namespace ReplicaRowUi;

namespace {

QRect parseRegionText(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    static const QRegularExpression displayFormat(
        QStringLiteral("^(\\d+)\\s*[xX×*]\\s*(\\d+)\\s*@\\s*\\((-?\\d+)\\s*,\\s*(-?\\d+)\\)$"));
    const auto displayMatch = displayFormat.match(trimmed);
    if (displayMatch.hasMatch()) {
        return QRect(
            displayMatch.captured(3).toInt(),
            displayMatch.captured(4).toInt(),
            displayMatch.captured(1).toInt(),
            displayMatch.captured(2).toInt());
    }

    static const QRegularExpression plainFormat(
        QStringLiteral("^\\s*(-?\\d+)\\s*[,\\s]\\s*(-?\\d+)\\s*[,\\s]\\s*(\\d+)\\s*[,\\s]\\s*(\\d+)\\s*$"));
    const auto plainMatch = plainFormat.match(trimmed);
    if (plainMatch.hasMatch()) {
        return QRect(
            plainMatch.captured(1).toInt(),
            plainMatch.captured(2).toInt(),
            plainMatch.captured(3).toInt(),
            plainMatch.captured(4).toInt());
    }
    return {};
}

inline constexpr int kPresetMatchTolerance = 2;

bool rectsNearlyEqual(const QRect& a, const QRect& b, int tolerance)
{
    return qAbs(a.x() - b.x()) <= tolerance
        && qAbs(a.y() - b.y()) <= tolerance
        && qAbs(a.width() - b.width()) <= tolerance
        && qAbs(a.height() - b.height()) <= tolerance;
}

} // namespace

void ReplicaRow::initializeRegionEditor()
{
    regionEdit_ = new QLineEdit(QStringLiteral("未截取"));
    regionEdit_->setObjectName(QStringLiteral("capturedRegion"));
    regionEdit_->setToolTip(QStringLiteral("截取区域范围，可输入 x,y,w,h 或 宽×高 @ (x,y)"));
    connect(regionEdit_, &QLineEdit::editingFinished, this, [this] {
        const QRect region = parseRegionText(regionEdit_->text());
        if (region.isValid() && !region.isEmpty()) {
            emit regionEditRequested(region);
        } else {
            regionEdit_->setText(lastRegionText_);
        }
    });

    regionRecaptureButton_ = new QPushButton(QStringLiteral("重截区域"));
    regionRecaptureButton_->setObjectName(QStringLiteral("recaptureRegion"));
    regionRecaptureButton_->setToolTip(
        QStringLiteral("在绑定的游戏窗口上重新框选截取区域"));
    connect(regionRecaptureButton_, &QPushButton::clicked,
        this, &ReplicaRow::regionRecaptureRequested);
}

void ReplicaRow::initializeRegionPresetControls()
{
    regionPresetCombo_ = new ScrollPassthroughCombo;
    regionPresetCombo_->setObjectName(QStringLiteral("currentRegionPreset"));
    regionPresetCombo_->setMinimumWidth(130);
    regionPresetCombo_->addItem(QStringLiteral("自定义"));
    regionPresetCombo_->setToolTip(QStringLiteral("当前区域预设：自定义或从区域预设列表选择"));
    connect(regionPresetCombo_, &QComboBox::activated, this, [this](int index) {
        if (index == 0) {
            setCurrentRegionPreset({}, {});
            return;
        }
        if (index > 0 && index <= regionPresets_.size()) {
            const auto preset = regionPresets_.at(index - 1);
            setCurrentRegionPreset(preset.id, preset.name);
            emit regionPresetSelected(preset);
        }
    });

    savePresetButton_ = new QPushButton(QStringLiteral("保存为新区域预设"));
    savePresetButton_->setObjectName(QStringLiteral("saveRegionPreset"));
    savePresetButton_->setEnabled(false);
    savePresetButton_->setToolTip(QStringLiteral("将当前框选区域保存为可复用预设"));
    connect(savePresetButton_, &QPushButton::clicked, this, &ReplicaRow::saveRegionPresetRequested);
}

void ReplicaRow::setCaptureRegion(const QString& description)
{
    const bool hasRegion = !description.isEmpty()
        && description != QStringLiteral("未截取")
        && description != QStringLiteral("未发现区域，已重置");
    lastRegionText_ = description.isEmpty() ? QStringLiteral("未截取") : description;
    regionEdit_->setText(lastRegionText_);
    savePresetButton_->setEnabled(hasRegion);
    if (!hasRegion) {
        setCurrentRegion(QRect{});
    }
}

void ReplicaRow::setRegionPresets(const QList<RegionPreset>& presets)
{
    regionPresets_ = presets;
    const QSignalBlocker blocker(regionPresetCombo_);
    regionPresetCombo_->clear();
    regionPresetCombo_->addItem(QStringLiteral("自定义"));
    for (const auto& preset : presets) {
        regionPresetCombo_->addItem(preset.name, preset.id);
    }
    if (!currentRegionPresetId_.isEmpty() || !currentRegionPresetName_.isEmpty()) {
        selectRegionPreset(currentRegionPresetId_, currentRegionPresetName_);
    } else {
        matchCurrentRegion();
    }
}

void ReplicaRow::updateRegionPreset(const RegionPreset& updated)
{
    // Keep an explicit custom selection even when its coordinates match a preset.
    for (auto& preset : regionPresets_) {
        if (preset.id == updated.id) { preset = updated; break; }
    }
}

void ReplicaRow::setCurrentRegion(const QRect& region)
{
    currentRegion_ = region;
    matchCurrentRegion();
    regionLabel_->setText(currentRegionFilterName());
    refreshWindowScale();
}

QString ReplicaRow::currentRegionPresetName() const noexcept
{
    return currentRegionPresetName_;
}

void ReplicaRow::writeRegionPreset(ReplicaConfig& config) const
{
    config.regionPresetId = currentRegionPresetId_;
    config.regionPresetName = currentRegionPresetName_;
    config.customRegion = customRegion_;
}

QString ReplicaRow::currentRegionFilterName() const
{
    if (regionPresetCombo_->currentIndex() > 0) {
        return regionPresetCombo_->currentText();
    }
    return currentRegion_.isValid() && !currentRegion_.isEmpty()
        ? QStringLiteral("自定义")
        : QStringLiteral("未截取");
}

void ReplicaRow::setCurrentRegionPresetName(const QString& name)
{
    for (const auto& preset : std::as_const(regionPresets_)) {
        if (preset.name.compare(name, Qt::CaseInsensitive) == 0) {
            setCurrentRegionPreset(preset.id, preset.name);
            return;
        }
    }
    setCurrentRegionPreset({}, {});
}

void ReplicaRow::setCurrentRegionPreset(const QString& id, const QString& name)
{
    applyRegionSelection(id, name, id.isEmpty() && name.isEmpty());
}

void ReplicaRow::restoreRegionPreset(const ReplicaConfig& config)
{
    applyRegionSelection(config.regionPresetId, config.regionPresetName, config.customRegion);
}

void ReplicaRow::applyRegionSelection(const QString& id, const QString& name, bool custom)
{
    const auto previousId = currentRegionPresetId_;
    const auto previousName = currentRegionPresetName_;
    const bool wasCustom = customRegion_;
    customRegion_ = custom;
    selectRegionPreset(id, name);
    if (!custom && id.isEmpty() && name.isEmpty()) { matchCurrentRegion(); }
    if (wasCustom != customRegion_ || previousId != currentRegionPresetId_
        || previousName != currentRegionPresetName_) {
        emit regionPresetChanged();
    }
}

void ReplicaRow::selectRegionPreset(const QString& id, const QString& name)
{
    const QSignalBlocker blocker(regionPresetCombo_);
    // The optional final item retains a broken reference until the user replaces it.
    if (regionPresetCombo_->count() > regionPresets_.size() + 1) {
        regionPresetCombo_->removeItem(regionPresetCombo_->count() - 1);
    }
    int index = id.isEmpty() ? -1 : regionPresetCombo_->findData(id);
    currentRegionPresetId_ = id;
    currentRegionPresetName_ = index > 0 ? regionPresetCombo_->itemText(index) : name;
    if (index < 0 && (!id.isEmpty() || !name.isEmpty())) {
        index = regionPresetCombo_->count();
        const auto label = name.isEmpty() ? QStringLiteral("预设已删除") : QStringLiteral("已删除：%1").arg(name);
        regionPresetCombo_->addItem(label, id);
    }
    regionPresetCombo_->setCurrentIndex(qMax(0, index));
    regionLabel_->setText(currentRegionFilterName());
    regionLabel_->setToolTip(regionLabel_->text());
}

void ReplicaRow::matchCurrentRegion()
{
    if (customRegion_) { return; }
    if (!currentRegion_.isValid()) {
        selectRegionPreset({}, {});
        return;
    }
    // A deleted preset must never reconnect by coincidentally matching coordinates.
    if (regionPresetCombo_->currentIndex() > regionPresets_.size()) { return; }

    int bestIndex = -1;
    int bestDistance = std::numeric_limits<int>::max();
    for (int index = 0; index < regionPresets_.size(); ++index) {
        const auto& preset = regionPresets_.at(index);
        const auto& rect = preset.region;
        const int distance = qAbs(rect.x() - currentRegion_.x())
            + qAbs(rect.y() - currentRegion_.y())
            + qAbs(rect.width() - currentRegion_.width())
            + qAbs(rect.height() - currentRegion_.height());
        if (distance < bestDistance || (distance == bestDistance && preset.id == currentRegionPresetId_)) {
            bestDistance = distance;
            bestIndex = index;
        }
    }
    if (bestIndex >= 0) {
        const auto& preset = regionPresets_.at(bestIndex);
        if (rectsNearlyEqual(preset.region, currentRegion_, kPresetMatchTolerance)) {
            selectRegionPreset(preset.id, preset.name);
            return;
        }
    }
    selectRegionPreset({}, {});
}
