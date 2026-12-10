#include "features/desktop_pet/desktop_pet_mode.h"

const DesktopPetMode DesktopPetMode::Resident{};
const DesktopPetMode DesktopPetMode::Fish{
    .id = QStringLiteral("fish"),
    .name = QStringLiteral("摸鱼模式"),
    .color = QColor(0xff, 0xb6, 0x43),
    .showReplicas = false,
    .triggerLogic = false,
    .allowJump = false,
};
const DesktopPetMode DesktopPetMode::DoNotDisturb{
    .id = QStringLiteral("doNotDisturb"),
    .name = QStringLiteral("勿扰模式"),
    .color = QColor(0xf0, 0x68, 0x79),
    .showReplicas = false,
    .monitorLogic = false,
    .triggerLogic = false,
    .allowJump = false,
};

bool isValidDesktopPetMode(const DesktopPetMode& mode)
{
    return !mode.id.trimmed().isEmpty() && !mode.name.trimmed().isEmpty()
        && mode.color.isValid() && mode.color.alpha() == 255 && (mode.monitorLogic || !mode.notifyAstrBot);
}

QList<DesktopPetMode> desktopPetDefaultModes()
{
    return {DesktopPetMode::Resident, DesktopPetMode::Fish, DesktopPetMode::DoNotDisturb};
}

int DesktopPetModes::indexOf(const QString& id) const
{
    for (int i = 0; i < modes.size(); ++i) {
        if (modes.at(i).id == id) { return i; }
    }
    return -1;
}

bool DesktopPetModes::nameInUse(const QString& name, int except) const
{
    for (int i = 0; i < modes.size(); ++i) {
        if (i != except && modes.at(i).name.compare(name, Qt::CaseInsensitive) == 0) { return true; }
    }
    return false;
}

QJsonArray DesktopPetModes::toJson() const
{
    QJsonArray result;
    for (const auto& mode : modes) {
        result.append(QJsonObject{
            {QStringLiteral("id"), mode.id},
            {QStringLiteral("name"), mode.name},
            {QStringLiteral("color"), mode.color.name()},
            {QStringLiteral("showReplicas"), mode.showReplicas},
            {QStringLiteral("monitorLogic"), mode.monitorLogic},
            {QStringLiteral("triggerLogic"), mode.triggerLogic},
            {QStringLiteral("allowJump"), mode.allowJump},
            {QStringLiteral("notifyAstrBot"), mode.monitorLogic && mode.notifyAstrBot},
        });
    }
    return result;
}

DesktopPetModes desktopPetModesFromSettings(const QJsonObject& settings)
{
    DesktopPetModes result{.modes = {}};
    const auto entries = settings.value(QStringLiteral("modes")).toArray();
    for (const auto& entry : entries) {
        const auto object = entry.toObject();
        DesktopPetMode mode;
        mode.id = object.value(QStringLiteral("id")).toString().trimmed();
        mode.name = object.value(QStringLiteral("name")).toString().trimmed();
        const QColor color(object.value(QStringLiteral("color")).toString());
        if (color.isValid()) {
            mode.color = color.toRgb();
            mode.color.setAlpha(255);
        }
        mode.showReplicas = object.value(QStringLiteral("showReplicas")).toBool(true);
        mode.monitorLogic = object.value(QStringLiteral("monitorLogic")).toBool(true);
        mode.triggerLogic = object.value(QStringLiteral("triggerLogic")).toBool(true);
        mode.allowJump = object.value(QStringLiteral("allowJump")).toBool(true);
        mode.notifyAstrBot = mode.monitorLogic && object.value(QStringLiteral("notifyAstrBot")).toBool();
        if (isValidDesktopPetMode(mode) && result.indexOf(mode.id) < 0 && !result.nameInUse(mode.name)) {
            result.modes.append(mode);
        }
    }
    if (result.modes.isEmpty()) {
        result.modes = desktopPetDefaultModes();
        // Older files stored the two per-mode switches alongside the shared connection.
        const auto legacy = settings.value(QStringLiteral("astrBot")).toObject();
        const bool fish = legacy.value(QStringLiteral("enabled")).toBool();
        result.modes[0].notifyAstrBot = legacy.value(QStringLiteral("residentEnabled")).toBool(fish);
        result.modes[1].notifyAstrBot = fish;
    }
    const int selected = result.indexOf(settings.value(QStringLiteral("mode")).toString());
    result.activeIndex = selected < 0 ? 0 : selected;
    return result;
}
