#pragma once
#include <QObject>
#include "features/quick_switch/quick_switch_config.h"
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
                          QuickSwitchConfig &config, QuickSwitchService &service,
                          WindowCatalog &catalog, AccountSwitchController &accounts);
    void refresh();
  signals:
    void persistRequested();

  private:
    void refreshAccounts(bool force);
    QuickSwitchPage *quickSwitchPage_;
    QuickFunctionKeysPage *functionKeysPage_;
    QuickSwitchConfig &config_;
    QuickSwitchService *quickSwitchService_;
    WindowCatalog *windowCatalog_;
};
