#pragma once
#include <QObject>
struct AppConfig;
class QuickSwitchPage;
class QuickFunctionKeysPage;
class QuickSwitchService;
class WindowCatalog;
class AccountSwitchController;
class QuickSwitchController final : public QObject
{
    Q_OBJECT
  public:
    QuickSwitchController(QuickSwitchPage &page, QuickFunctionKeysPage &functions,
                          AppConfig &config, QuickSwitchService &service,
                          WindowCatalog &catalog, AccountSwitchController &accounts);
    void refresh();
    void refreshLogicRules();
  signals:
    void persistRequested();
    void automaticActivationChanged();
    void cooldownChanged(int milliseconds);
    void mouseQuietPeriodChanged(int milliseconds);

  private:
    void refreshAccounts(bool force);
    void updateLogicShortcuts();
    QuickSwitchPage *quickSwitchPage_;
    QuickFunctionKeysPage *functionKeysPage_;
    AppConfig &config_;
    QuickSwitchService *quickSwitchService_;
    WindowCatalog *windowCatalog_;
};
