#include "ui/common/editor_dialogs.h"
#include "ui/pages/home/home_controller.h"
#include "ui/pages/home/home_page.h"
#include <QInputDialog>
#include <QMessageBox>
#include <QLineEdit>

HomeController::HomeController(HomePage &page, PresetWorkspace workspace, QWidget *host)
    : QObject(&page), page_(page), workspace_(workspace), host_(host)
{
    connect(&page_, &HomePage::closeAllRequested, this, [this] {
        if (replicaCount_ == 0) {
            return;
        }
        if (QMessageBox::question(host_, QStringLiteral("关闭所有小窗"),
                                  QStringLiteral("确定关闭全部 %1 个小窗？").arg(replicaCount_)) ==
            QMessageBox::Yes) {
            emit closeAllRequested();
        }
    });
    connect(&page_, &HomePage::renamePresetRequested, this, &HomeController::renamePresetAt);
    connect(&page_, &HomePage::savePresetRequested, this, &HomeController::savePresetTo);
    connect(&page_, &HomePage::loadPresetRequested, this, &HomeController::loadPreset);
    connect(&page_, &HomePage::deletePresetRequested, this, &HomeController::deletePresetAt);
    connect(&page_, &HomePage::defaultPresetRequested, this, &HomeController::setDefaultPresetSlot);
}

void HomeController::refreshPresets()
{
    page_.setPresets(workspace_.presets, workspace_.defaultPresetSlot);
}

void HomeController::persistAndRefreshPresets()
{
    emit persistRequested();
    refreshPresets();
}

void HomeController::savePresetTo(int slot)
{
    if (slot < 0 || slot >= kPresetCount) {
        return;
    }
    emit snapshotRequested();
    static_cast<void>(PresetService::save(workspace_, slot, workspace_.replicas));
    persistAndRefreshPresets();
}

void HomeController::renamePresetAt(int slot)
{
    if (slot < 0 || slot >= kPresetCount) {
        return;
    }
    bool accepted = false;
    const QString name =
        EditorDialogs::getText(host_, QStringLiteral("重命名预设"), QStringLiteral("预设名称"),
                              QLineEdit::Normal, workspace_.presets[slot].name, &accepted)
            .trimmed();
    if (!accepted || name.isEmpty()) {
        return;
    }
    workspace_.presets[slot].name = name;
    persistAndRefreshPresets();
}

void HomeController::deletePresetAt(int slot)
{
    if (slot < 0 || slot >= kPresetCount) {
        return;
    }
    if (QMessageBox::question(host_, QStringLiteral("删除预设"),
                              QStringLiteral("确定删除“%1”？")
                                  .arg(workspace_.presets[slot].name.isEmpty()
                                           ? QStringLiteral("预设 %1").arg(slot + 1)
                                           : workspace_.presets[slot].name)) != QMessageBox::Yes) {
        return;
    }
    static_cast<void>(PresetService::remove(workspace_, slot));
    persistAndRefreshPresets();
}

void HomeController::setDefaultPresetSlot(int slot)
{
    if (slot < 0 || slot >= kPresetCount) {
        return;
    }
    workspace_.defaultPresetSlot = slot + 1;
    persistAndRefreshPresets();
}

void HomeController::loadPreset(int slot)
{
    if (!PresetService::load(workspace_, slot)) {
        return;
    }
    emit rebuildRequested();
    persistAndRefreshPresets();
}
