#pragma once
#include <QList>
#include <QObject>

struct ColorRule;
struct QuickSwitchConfig;
class QuickSwitchPage;
class QuickFunctionKeysPage;
class QuickSwitchService;
class WindowCatalog;
class AccountSwitchController;

struct QuickSwitchSettings
{
    QuickSwitchConfig &quickSwitch;
    const QList<ColorRule> &colorRules;
    bool &activateSourceOnColorLogicTrigger;
    int &automaticActivationCooldownMs;
    int &automaticActivationMouseQuietPeriodMs;
};

class QuickSwitchController final : public QObject
{
    Q_OBJECT
  public:
    QuickSwitchController(QuickSwitchPage &page, QuickFunctionKeysPage &functions,
                          QuickSwitchSettings config, QuickSwitchService &service,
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
    QuickSwitchSettings config_;
    QuickSwitchService *quickSwitchService_;
    WindowCatalog *windowCatalog_;
};
