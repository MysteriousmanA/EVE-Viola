#include "ui/common/editor_dialogs.h"
#include "ui/pages/region_preset/region_preset_controller.h"
#include "features/region_preset/region_preset_config.h"
#include "config/config_validation.h"
#include <algorithm>
#include <utility>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
namespace
{
QString nextRegionPresetName(const QList<RegionPreset> &presets)
{
    for (int number = 1;; ++number) {
        const QString candidate = QStringLiteral("区域 %1").arg(number);
        const bool exists =
            std::any_of(presets.cbegin(), presets.cend(), [&candidate](const RegionPreset &preset) {
                return preset.name.compare(candidate, Qt::CaseInsensitive) == 0;
            });
        if (!exists) {
            return candidate;
        }
    }
}
} // namespace
RegionPresetController::RegionPresetController(QList<RegionPreset>& presets, RenamePreset rename, QWidget* host)
    : QObject(host), presets_(presets), rename_(std::move(rename)), host_(host)
{
}
void RegionPresetController::saveRegionPreset(QRect region, int statisticsIntervalMs,
                                              QMargins displayMargins)
{
    QString defaultName = nextRegionPresetName(presets_);
    QString name;
    auto existingPreset = presets_.end();
    while (true) {
        bool accepted = false;
        name =
            EditorDialogs::getText(host_, QStringLiteral("保存区域预设"), QStringLiteral("预设名称"),
                                  QLineEdit::Normal, defaultName, &accepted)
                .trimmed();
        if (!accepted) {
            return;
        }
        if (name.isEmpty()) {
            QMessageBox::warning(host_, QStringLiteral("无法保存预设"),
                                 QStringLiteral("预设名称不能为空。"));
            defaultName = nextRegionPresetName(presets_);
            continue;
        }

        existingPreset =
            std::find_if(presets_.begin(), presets_.end(),
                         [&name](const RegionPreset &preset) {
                             return preset.name.compare(name, Qt::CaseInsensitive) == 0;
                         });
        break;
    }
    const bool replacing = existingPreset != presets_.end();
    if (replacing) {
        const auto previousMonitor = existingPreset->region;
        existingPreset->region = region;
        existingPreset->statisticsIntervalMs = statisticsIntervalMs;
        existingPreset->displayMargins = displayMargins;
        const auto updated = *existingPreset;
        emit presetEdited(updated, previousMonitor, RegionPresetEdit::Replace);
    } else if (!addRegionPreset(presets_, {name, region, statisticsIntervalMs, {}, displayMargins})) {
        QMessageBox::warning(host_, QStringLiteral("无法保存预设"),
                             QStringLiteral("预设名称已存在。"));
        return;
    } else {
        emit presetsChanged();
    }
    emit persistRequested();
    emit statusMessage(
        replacing ? QStringLiteral("区域预设已更新") : QStringLiteral("已新增区域预设"), 3000);
}
void RegionPresetController::updateRegions(const RegionPreset &original, const QRect &monitor,
                                          const QMargins &margins)
{
    if (monitor.isEmpty()) { return; }
    for (auto &preset : presets_) {
        if (preset.id != original.id || preset.region != original.region
            || preset.displayMargins != original.displayMargins) { continue; }
        if (preset.region == monitor && preset.displayMargins == margins) { return; }
        const auto previousMonitor = preset.region;
        preset.region = monitor;
        preset.displayMargins = margins;
        const auto updated = preset;
        emit presetEdited(updated, previousMonitor, RegionPresetEdit::Regions);
        emit persistRequested();
        emit statusMessage(QStringLiteral("区域预设已更新"), 3000);
        return;
    }
    emit statusMessage(QStringLiteral("预设已变化，请重新调整区域"), 5000);
}

void RegionPresetController::renameRegionPresetAt(int row)
{
    if (row < 0 || row >= presets_.size()) {
        return;
    }
    const auto id = presets_.at(row).id;
    bool accepted = false;
    const QString name =
        EditorDialogs::getText(host_, QStringLiteral("重命名区域预设"), QStringLiteral("预设名称"),
                              QLineEdit::Normal, presets_[row].name, &accepted)
            .trimmed();
    if (!accepted || name.isEmpty() || row >= presets_.size() || presets_.at(row).id != id) {
        return;
    }
    if (!rename_(row, name)) {
        QMessageBox::warning(host_, QStringLiteral("无法重命名"),
                             QStringLiteral("预设名称已存在。"));
        return;
    }
    emit presetRenamed(id, name);
    emit presetsChanged();
    emit persistRequested();
}
void RegionPresetController::deleteRegionPresetAt(int row)
{
    if (row < 0 || row >= presets_.size()) {
        return;
    }
    const auto id = presets_.at(row).id;
    if (QMessageBox::question(
            host_, QStringLiteral("删除区域预设"),
            QStringLiteral("确定删除“%1”？").arg(presets_[row].name)) !=
        QMessageBox::Yes) {
        return;
    }
    if (row < presets_.size() && presets_.at(row).id == id && removeRegionPreset(presets_, row)) {
        emit presetsChanged();
        emit persistRequested();
    }
}
void RegionPresetController::updateRegionPresetInterval(int row, int milliseconds)
{
    if (row < 0 || row >= presets_.size() ||
        !isValidStatisticsIntervalMs(milliseconds)) {
        return;
    }
    RegionPreset &preset = presets_[row];
    preset.statisticsIntervalMs = milliseconds;
    const auto updated = preset;
    emit presetEdited(updated, updated.region, RegionPresetEdit::Interval);
    emit replicaPersistRequested();
}
