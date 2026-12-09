#pragma once

#include <array>

#include "features/quick_switch/quick_switch_config.h"
#include "ui/pages/quick_switch/key_capture_page.h"

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QTableWidget;
class QVBoxLayout;

class QuickSwitchPage final : public KeyCapturePage
{
    Q_OBJECT

  public:
    explicit QuickSwitchPage(QWidget *parent = nullptr);
    void setKeys(const QStringList &previousKeys, const QStringList &nextKeys);
    void setAccounts(const QStringList &liveWindowTitles, const QuickSwitchConfig &config);

  signals:
    void keysChanged(const QStringList &previousKeys, const QStringList &nextKeys);
    void accountsRefreshRequested();
    void accountsChanged(const QList<AccountConfig> &accounts);
    void cycleGroupChanged(int index, const CycleGroup &group);
    void activeCycleGroupChanged(int index);

  private:
    bool applyCapturedKey(QPushButton *button, const QString &key) override;
    void bindKey(bool previousDirection, const QString &key);
    void removeCustomKey(bool previousDirection, const QString &key);
    void refreshCustomKeys();
    void bindingChanged(bool previousDirection, int keyIndex, bool checked);
    void buildAccountControls(QVBoxLayout *layout);
    CycleGroup &editedGroup();
    void refreshGroupNames();
    void refreshGroupEditor();
    void refreshMembers();
    void setMembership(const QString &title, bool included);
    void moveMember(int row, int offset);
    void updateNickname(const QString &title, const QString &nickname);

    std::array<QCheckBox *, 4> previousKeyChecks_{};
    std::array<QCheckBox *, 4> nextKeyChecks_{};
    QGridLayout *previousCustomKeysLayout_{};
    QGridLayout *nextCustomKeysLayout_{};
    QPushButton *previousListenButton_{};
    QStringList previousKeys_{kDefaultPreviousClientKey};
    QStringList nextKeys_{kDefaultNextClientKey};
    QComboBox *activeGroup_{};
    QComboBox *editGroup_{};
    QLineEdit *groupName_{};
    QLabel *accountsSummary_{};
    QTableWidget *accountsTable_{};
    QLabel *orderSummary_{};
    QPushButton *resetOrder_{};
    QTableWidget *membersTable_{};
    QList<AccountConfig> accounts_;
    std::array<CycleGroup, kMaxCycleGroups> groups_;
};
