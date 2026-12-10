#include "ui/desktop_pet_page.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>

#include "features/desktop_pet/astrbot_notifier.h"
#include "ui/replica_row/scroll_passthrough_controls.h"

void DesktopPetPage::buildAstrBotSettings(QWidget* panel)
{
    auto* form = new QFormLayout(panel);
    form->setContentsMargins(18, 16, 18, 16);
    astrBotServerUrl_ = new QLineEdit(QStringLiteral("http://127.0.0.1:6185"), panel);
    astrBotServerUrl_->setObjectName(QStringLiteral("desktopPetAstrBotServerUrl"));
    astrBotServerUrl_->setPlaceholderText(QStringLiteral("http://127.0.0.1:6185"));
    astrBotServerUrl_->setToolTip(QStringLiteral("填写 AstrBot 管理后台（WebUI）的地址，通常端口为 6185；此处不使用模型提供商的 Base URL。"));
    form->addRow(QStringLiteral("AstrBot 管理后台地址"), astrBotServerUrl_);
    astrBotApiKey_ = new QLineEdit(panel);
    astrBotApiKey_->setObjectName(QStringLiteral("desktopPetAstrBotApiKey"));
    astrBotApiKey_->setEchoMode(QLineEdit::Password);
    astrBotApiKey_->setPlaceholderText(QStringLiteral("AstrBot 设置 → OpenAPI 创建，授予 im 权限"));
    form->addRow(QStringLiteral("AstrBot OpenAPI 密钥"), astrBotApiKey_);
    astrBotUmo_ = new QLineEdit(panel);
    astrBotUmo_->setObjectName(QStringLiteral("desktopPetAstrBotUmo"));
    astrBotUmo_->setPlaceholderText(QStringLiteral("平台 ID:消息类型:会话 ID（发送 /sid 获取）"));
    form->addRow(QStringLiteral("接收会话 UMO"), astrBotUmo_);
    astrBotCooldown_ = new ReplicaRowUi::ScrollPassthroughSpinBox(panel);
    astrBotCooldown_->setObjectName(QStringLiteral("desktopPetAstrBotCooldown"));
    astrBotCooldown_->setRange(0, 600);
    astrBotCooldown_->setValue(30);
    astrBotCooldown_->setSuffix(QStringLiteral(" 秒"));
    astrBotCooldown_->setToolTip(QStringLiteral("同一账号同一规则的最短推送间隔；0 表示不限制。失败请求也参与冷却，避免连续请求。"));
    form->addRow(QStringLiteral("重复推送冷却"), astrBotCooldown_);
    auto* help = new QLabel(QStringLiteral(
        "需要 AstrBot 4.18.0 或更新版本。在“设置 → OpenAPI”创建具有 im 权限的密钥。"
        "在目标会话发送 /sid 获取 UMO。设置自动保存在本机。"), panel);
    help->setObjectName(QStringLiteral("muted"));
    help->setWordWrap(true);
    form->addRow(help);
    astrBotTestButton_ = new QPushButton(QStringLiteral("发送测试消息"), panel);
    astrBotTestButton_->setObjectName(QStringLiteral("desktopPetAstrBotTest"));
    form->addRow(astrBotTestButton_);
    astrBotStatus_ = new QLabel(panel);
    astrBotStatus_->setObjectName(QStringLiteral("desktopPetAstrBotStatus"));
    astrBotStatus_->setTextFormat(Qt::PlainText);
    astrBotStatus_->setWordWrap(true);
    form->addRow(astrBotStatus_);
}

AstrBotSettings DesktopPetPage::astrBotSettings() const
{
    AstrBotSettings settings;
    settings.serverUrl = astrBotServerUrl_->text().trimmed();
    settings.apiKey = astrBotApiKey_->text().trimmed();
    settings.umo = astrBotUmo_->text().trimmed();
    settings.cooldownSeconds = astrBotCooldown_->value();
    return settings;
}

void DesktopPetPage::connectNotificationSignals()
{
    const auto changed = [this] { messagePersistTimer_->start(); };
    connect(localMessagesEnabled_, &QCheckBox::toggled, this, changed);
    for (auto* edit : {astrBotServerUrl_, astrBotApiKey_, astrBotUmo_}) {
        connect(edit, &QLineEdit::textChanged, this, changed);
    }
    connect(astrBotCooldown_, &QSpinBox::valueChanged, this, changed);
    connect(astrBotNotifier_, &AstrBotNotifier::deliveryFinished, this,
            [this](bool, const QString& detail) {
                if (modes_.activeMode().monitorsRules()) { astrBotStatus_->setText(detail); }
            });
    connect(astrBotTestButton_, &QPushButton::clicked, this, [this] {
        if (!modes_.activeMode().monitorsRules()) { return; }
        astrBotStatus_->setText(QStringLiteral("正在发送 AstrBot 测试消息…"));
        astrBotNotifier_->sendMessage(astrBotSettings(),
            QStringLiteral("EVE-Viola 摸鱼桌宠：AstrBot 测试消息，推送配置已连通。"));
    });
    refreshModeControls();
}
