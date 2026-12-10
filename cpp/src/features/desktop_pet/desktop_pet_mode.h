#pragma once

#include <QColor>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>

struct DesktopPetMode {
    QString id{QStringLiteral("resident")};
    QString name{QStringLiteral("常驻模式")};
    QColor color{0x42, 0xc8, 0xee};
    bool showReplicas{true};
    bool monitorLogic{true};
    bool triggerLogic{true};
    bool allowJump{true}; // Automatic game window activation, independent of rule slot transitions.
    bool notifyAstrBot{false};

    bool monitorsRules() const noexcept { return monitorLogic; }
    bool executesRules() const noexcept { return monitorLogic && triggerLogic; }
    bool allowsAutomaticActivation() const noexcept { return executesRules() && allowJump; }
    bool operator==(const DesktopPetMode&) const = default;

    static const DesktopPetMode Resident;
    static const DesktopPetMode Fish;
    static const DesktopPetMode DoNotDisturb;
};

bool isValidDesktopPetMode(const DesktopPetMode& mode);
QList<DesktopPetMode> desktopPetDefaultModes();

struct DesktopPetModes {
    QList<DesktopPetMode> modes{desktopPetDefaultModes()};
    int activeIndex{0};

    const DesktopPetMode& activeMode() const { return modes.at(activeIndex); }
    int indexOf(const QString& id) const;
    bool nameInUse(const QString& name, int except = -1) const;
    QJsonArray toJson() const;
};

DesktopPetModes desktopPetModesFromSettings(const QJsonObject& settings);

Q_DECLARE_METATYPE(DesktopPetMode);
