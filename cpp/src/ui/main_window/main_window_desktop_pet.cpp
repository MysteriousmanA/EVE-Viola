#include "ui/main_window.h"
#include "ui/color_logic_coordinator.h"

#include "ui/desktop_pet_page.h"
#include "ui/desktop_pet/floating_pet_window.h"
#include "platform/window_catalog.h"
#include <QRegularExpression>

QWidget* MainWindow::buildDesktopPetPage()
{
    desktopPetPage_ = new DesktopPetPage(services_.persistence.directoryPath());
    connect(desktopPetPage_, &DesktopPetPage::logicAccountsRequested,
            this, &MainWindow::refreshDesktopPetLogicAccounts);
    connect(desktopPetPage_, &DesktopPetPage::accountLogicEnabledChanged,
        &services_.colorLogic, &ColorLogicCoordinator::setAccountEnabled);
    connect(&services_.colorLogic, &ColorLogicCoordinator::rulesChanged,
        desktopPetPage_, &DesktopPetPage::setColorRules);
    connect(desktopPetPage_, &DesktopPetPage::modeChanged,
            this, &MainWindow::setDesktopPetMode);
    connect(desktopPetPage_, &DesktopPetPage::stopSoftwareRequested,
            this, &MainWindow::requestQuit, Qt::QueuedConnection);
    services_.policy.desktopPetMode = desktopPetPage_->mode();
    return desktopPetPage_;
}

void MainWindow::refreshDesktopPetLogicAccounts()
{
    QStringList titles;
    QHash<QString, QString> nicknames;
    for (const auto& account : services_.config.quickSwitch.accounts) {
        titles.append(account.windowTitle);
        nicknames.insert(account.windowTitle, account.nickname.trimmed());
    }
    for (const auto& binding : services_.config.logicBindings) { titles.append(binding.sourceTitle); }
    for (const auto& replica : services_.replicas.snapshot()) { titles.append(replica.sourceTitle); }
    try {
        for (const auto& source : services_.catalog.windows(true)) { titles.append(source.title); }
    } catch (const NativeException&) {
    }
    titles.append(services_.colorLogic.disabledAccounts());
    titles.removeAll(QString{});
    titles.removeDuplicates();
    titles.sort(Qt::CaseInsensitive);
    QList<DesktopPetLogicAccount> accounts;
    static const QRegularExpression prefix(QStringLiteral("^EVE\\s*-\\s*"),
        QRegularExpression::CaseInsensitiveOption);
    for (const auto& title : titles) {
        auto name = title;
        name.remove(prefix);
        name = name.trimmed();
        const auto nickname = nicknames.value(title);
        if (!nickname.isEmpty()) { name = QStringLiteral("%1（%2）").arg(nickname, name); }
        accounts.append({title, name.isEmpty() ? title : name,
            !services_.colorLogic.disabledAccounts().contains(title)});
    }
    desktopPetPage_->setLogicAccounts(accounts);
}
