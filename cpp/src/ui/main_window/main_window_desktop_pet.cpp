#include "ui/main_window.h"

#include "ui/desktop_pet_page.h"
#include "ui/desktop_pet/floating_pet_window.h"
#include "platform/window_catalog.h"
#include <QRegularExpression>

QWidget* MainWindow::buildDesktopPetPage()
{
    desktopPetPage_ = new DesktopPetPage(configStore_.directoryPath());
    connect(desktopPetPage_, &DesktopPetPage::logicAccountsRequested,
            this, &MainWindow::refreshDesktopPetLogicAccounts);
    connect(desktopPetPage_, &DesktopPetPage::accountLogicEnabledChanged, this,
        [this](const QString& title, bool enabled) {
            if (title.isEmpty()) { return; }
            disabledColorLogicAccounts_.removeAll(title);
            if (!enabled) { disabledColorLogicAccounts_.append(title); }
            refreshLogicBindings();
        });
    connect(desktopPetPage_, &DesktopPetPage::modeChanged,
            this, &MainWindow::setDesktopPetMode);
    connect(desktopPetPage_, &DesktopPetPage::stopSoftwareRequested,
            this, &MainWindow::forceQuit, Qt::QueuedConnection);
    runtimePolicy_.desktopPetMode = desktopPetPage_->mode();
    return desktopPetPage_;
}

void MainWindow::refreshDesktopPetLogicAccounts()
{
    QStringList titles;
    QHash<QString, QString> nicknames;
    for (const auto& account : config_.quickSwitch.radialAccounts) {
        titles.append(account.windowTitle);
        nicknames.insert(account.windowTitle, account.nickname.trimmed());
    }
    for (const auto& binding : config_.logicBindings) { titles.append(binding.sourceTitle); }
    for (const auto& replica : replicaController_.snapshot()) { titles.append(replica.sourceTitle); }
    try {
        if (windowCatalog_) {
            for (const auto& source : windowCatalog_->windows(true)) { titles.append(source.title); }
        }
    } catch (const NativeException&) {
    }
    titles.append(disabledColorLogicAccounts_);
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
            !disabledColorLogicAccounts_.contains(title)});
    }
    desktopPetPage_->setLogicAccounts(accounts);
}
