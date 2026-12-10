#pragma once

#include <utility>

#include <QHash>
#include <QImage>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QWidget>

#include "config/app_config.h"
#include "features/desktop_pet/desktop_pet_settings_store.h"
#include "features/desktop_pet/desktop_pet_mode.h"

class QLabel;
class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;
class QPushButton;
class QSlider;
class QTableWidget;
class QTimer;
class AvatarCropWidget;
class AvatarPreviewWidget;
class FloatingPetWindow;
class AstrBotNotifier;
struct AstrBotSettings;
struct DesktopPetLogicAccount;

class DesktopPetPage final : public QWidget {
    Q_OBJECT

public:
    explicit DesktopPetPage(QString settingsDirectory, QWidget* parent = nullptr);
    ~DesktopPetPage() override;

    void setColorRules(const QList<ColorRule>& rules);
    void setLogicAccounts(const QList<DesktopPetLogicAccount>& accounts);
    void showRuleMessage(int ruleNumber, const QString& sourceWindowTitle,
                         const QList<AccountConfig>& accountConfigs = {});
    DesktopPetMode mode() const { return modes_.activeMode(); }

public slots:
    void setMode(DesktopPetMode mode);

signals:
    void logicAccountsRequested();
    void accountLogicEnabledChanged(const QString& windowTitle, bool enabled);
    void modeChanged(DesktopPetMode mode);
    void stopSoftwareRequested();

private:
    [[nodiscard]] std::pair<QLabel*, QLabel*> buildLayout();
    void initializeMessagePersistence();
    void connectEditorSignals(QLabel* zoomValue, QLabel* sizeValue);
    void connectFloatingPetSignals();
    void restoreEnabledPet();
    void buildModeSettings(QWidget* panel);
    void refreshModeControls();
    void applyModeChange(const DesktopPetMode& previous);
    void addMode();
    void deleteMode();
    void renameMode();
    void buildAstrBotSettings(QWidget* panel);
    void connectNotificationSignals();
    AstrBotSettings astrBotSettings() const;

    void chooseImage();
    void refreshPreview();
    void togglePet();
    void refreshPet();
    void updatePetButton();
    void loadSettings();
    void saveSettings() const;
    void setDefaultPetPosition();

    DesktopPetSettingsStore settingsStore_;
    QImage sourceImage_;
    AvatarCropWidget* cropWidget_{};
    AvatarPreviewWidget* previewWidget_{};
    FloatingPetWindow* petWindow_{};
    QLabel* imageNameLabel_{};
    QLabel* statusLabel_{};
    QPushButton* uploadButton_{};
    QPushButton* petButton_{};
    QSlider* zoomSlider_{};
    QSlider* sizeSlider_{};
    QTableWidget* rulesTable_{};
    QLabel* rulesEmptyState_{};
    QTimer* messagePersistTimer_{};
    AstrBotNotifier* astrBotNotifier_{};
    QCheckBox* localMessagesEnabled_{};
    QComboBox* modeCombo_{};
    QLineEdit* modeName_{};
    QPushButton* modeColor_{};
    QPushButton* deleteModeButton_{};
    QCheckBox* showReplicas_{};
    QCheckBox* monitorLogic_{};
    QCheckBox* triggerLogic_{};
    QCheckBox* allowJump_{};
    QCheckBox* notifyAstrBot_{};
    QLabel* modeDescription_{};
    QLineEdit* astrBotServerUrl_{};
    QLineEdit* astrBotApiKey_{};
    QLineEdit* astrBotUmo_{};
    QSpinBox* astrBotCooldown_{};
    QPushButton* astrBotTestButton_{};
    QLabel* astrBotStatus_{};
    QList<ColorRule> colorRules_;
    QHash<int, QString> ruleMessages_;
    QStringList activeTriggerMessages_;
    QHash<QString, QStringList> activeTriggerAccountTitles_;
    bool petPositionInitialized_{false};
    bool petEnabled_{false};
    bool settingsWritable_{true};
    DesktopPetModes modes_;
};
