#pragma once
#include <QObject>
#include "features/quick_switch/quick_switch_config.h"
class QuickSwitchPage;
class QuickSwitchService;
class WindowCatalog;
class AccountSwitchController;
class QuickSwitchController final : public QObject
{
    Q_OBJECT
  public:
    QuickSwitchController(QuickSwitchPage &page, QuickSwitchConfig &config, QuickSwitchService &service,
                          WindowCatalog &catalog, AccountSwitchController &accounts);
    void refresh();
  signals:
    void persistRequested();

  private:
    QuickSwitchPage *quickSwitchPage_;
    QuickSwitchConfig &config_;
    QuickSwitchService *quickSwitchService_;
    WindowCatalog *windowCatalog_;
    AccountSwitchController *accountSwitchController_;
};
