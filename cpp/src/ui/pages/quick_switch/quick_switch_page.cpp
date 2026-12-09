#include "ui/pages/quick_switch/quick_switch_page.h"
#include "features/quick_switch/quick_switch_keys.h"
#include "ui/common/page_widgets.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

using namespace PageWidgets;

namespace
{
const QStringList &quickSwitchKeyOptions()
{
    static const QStringList options{
        QStringLiteral("PageUp"),
        QStringLiteral("PageDown"),
        QStringLiteral("Mouse4"),
        QStringLiteral("Mouse5"),
    };
    return options;
}
} // namespace

QuickSwitchPage::QuickSwitchPage(QWidget *parent) : KeyCapturePage(parent)
{
    setObjectName(QStringLiteral("quickSwitchPage"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);
    layout->addWidget(makeHeading(QStringLiteral("多开管理")));
    layout->addWidget(makeDescription(
        QStringLiteral("EVE 客户端处于前台时可用快捷键切换账号。可直接勾选常用按键，或监听单个键盘键或鼠标侧键。")));

    auto *previousGroup = new QGroupBox(QStringLiteral("上一个客户端"), this);
    auto *previousLayout = new QGridLayout(previousGroup);
    auto *nextGroup = new QGroupBox(QStringLiteral("下一个客户端"), this);
    auto *nextLayout = new QGridLayout(nextGroup);

    auto *previousCustomKeys = new QWidget(previousGroup);
    previousCustomKeysLayout_ = new QGridLayout(previousCustomKeys);
    previousCustomKeysLayout_->setContentsMargins(0, 0, 0, 0);
    previousCustomKeysLayout_->setSpacing(4);
    previousLayout->addWidget(previousCustomKeys, 3, 0, 1, 2);

    auto *nextCustomKeys = new QWidget(nextGroup);
    nextCustomKeysLayout_ = new QGridLayout(nextCustomKeys);
    nextCustomKeysLayout_->setContentsMargins(0, 0, 0, 0);
    nextCustomKeysLayout_->setSpacing(4);
    nextLayout->addWidget(nextCustomKeys, 3, 0, 1, 2);

    const QStringList &options = quickSwitchKeyOptions();
    for (int index = 0; index < options.size(); ++index) {
        const QString &key = options[index];
        auto *previousCheck = new QCheckBox(key, previousGroup);
        previousCheck->setObjectName(QStringLiteral("previousClientKey%1").arg(key));
        previousKeyChecks_[static_cast<std::size_t>(index)] = previousCheck;
        previousLayout->addWidget(previousCheck, index / 2, index % 2);
        connect(previousCheck, &QCheckBox::toggled, this,
                [this, index](bool checked) { bindingChanged(true, index, checked); });

        auto *nextCheck = new QCheckBox(key, nextGroup);
        nextCheck->setObjectName(QStringLiteral("nextClientKey%1").arg(key));
        nextKeyChecks_[static_cast<std::size_t>(index)] = nextCheck;
        nextLayout->addWidget(nextCheck, index / 2, index % 2);
        connect(nextCheck, &QCheckBox::toggled, this,
                [this, index](bool checked) { bindingChanged(false, index, checked); });
    }

    const auto toolTip = QStringLiteral("监听单个键盘键或鼠标侧键，再次点击可取消");
    previousListenButton_ = makeListenButton(QStringLiteral("listenPreviousClientKey"), toolTip);
    previousLayout->addWidget(previousListenButton_, 2, 0, 1, 2);
    nextLayout->addWidget(makeListenButton(QStringLiteral("listenNextClientKey"), toolTip), 2, 0, 1, 2);

    auto *directionLayout = new QHBoxLayout;
    directionLayout->addWidget(previousGroup, 1);
    directionLayout->addWidget(nextGroup, 1);
    layout->addLayout(directionLayout);
    buildAccountControls(layout);
    layout->addStretch(1);
    setKeys(previousKeys_, nextKeys_);
}

bool QuickSwitchPage::applyCapturedKey(QPushButton *button, const QString &key)
{
    const bool previous = button == previousListenButton_;
    const int optionIndex = quickSwitchKeyOptions().indexOf(key);
    if (optionIndex >= 0) {
        auto &checks = previous ? previousKeyChecks_ : nextKeyChecks_;
        QCheckBox *check = checks[static_cast<std::size_t>(optionIndex)];
        if (!check->isChecked()) {
            check->setChecked(true);
        }
    } else {
        bindKey(previous, key);
    }
    return true;
}

void QuickSwitchPage::setKeys(const QStringList &previousKeys, const QStringList &nextKeys)
{
    const auto normalize = [](const QStringList &values) {
        QStringList result;
        for (const QString &key : values) {
            const QString normalized = normalizeQuickSwitchKey(key);
            if (!normalized.isEmpty() && !result.contains(normalized)) {
                result.append(normalized);
            }
        }
        return result;
    };
    previousKeys_ = normalize(previousKeys);
    nextKeys_ = normalize(nextKeys);
    for (const QString &key : previousKeys_) {
        nextKeys_.removeAll(key);
    }

    const QStringList &options = quickSwitchKeyOptions();
    for (int index = 0; index < options.size(); ++index) {
        const auto offset = static_cast<std::size_t>(index);
        const QSignalBlocker previousBlocker(previousKeyChecks_[offset]);
        const QSignalBlocker nextBlocker(nextKeyChecks_[offset]);
        previousKeyChecks_[offset]->setChecked(previousKeys_.contains(options[index]));
        nextKeyChecks_[offset]->setChecked(nextKeys_.contains(options[index]));
    }
    refreshCustomKeys();
}

void QuickSwitchPage::bindKey(bool previousDirection, const QString &key)
{
    QStringList &selectedKeys = previousDirection ? previousKeys_ : nextKeys_;
    QStringList &otherKeys = previousDirection ? nextKeys_ : previousKeys_;
    otherKeys.removeAll(key);
    if (!selectedKeys.contains(key)) {
        selectedKeys.append(key);
    }
    setKeys(previousKeys_, nextKeys_);
    emit keysChanged(previousKeys_, nextKeys_);
}

void QuickSwitchPage::removeCustomKey(bool previousDirection, const QString &key)
{
    if (quickSwitchKeyOptions().contains(key) || !quickSwitchKeyboardInput(key).has_value()) {
        return;
    }

    (previousDirection ? previousKeys_ : nextKeys_).removeAll(key);
    setKeys(previousKeys_, nextKeys_);
    emit keysChanged(previousKeys_, nextKeys_);
}

void QuickSwitchPage::refreshCustomKeys()
{
    const auto refresh = [this](QGridLayout *layout, const QStringList &values,
                                bool previousDirection) {
        while (QLayoutItem *item = layout->takeAt(0)) {
            if (QWidget *widget = item->widget()) {
                widget->deleteLater();
            }
            delete item;
        }

        QStringList customKeys;
        for (const QString &key : values) {
            if (!quickSwitchKeyOptions().contains(key) &&
                quickSwitchKeyboardInput(key).has_value()) {
                customKeys.append(key);
            }
        }
        layout->parentWidget()->setVisible(!customKeys.isEmpty());
        if (customKeys.isEmpty()) {
            return;
        }

        auto *label = new QLabel(QStringLiteral("自定义键"), layout->parentWidget());
        label->setObjectName(QStringLiteral("muted"));
        layout->addWidget(label, 0, 0, 1, 2);
        for (int index = 0; index < customKeys.size(); ++index) {
            const QString &key = customKeys.at(index);
            auto *removeButton = new QToolButton(layout->parentWidget());
            removeButton->setAutoRaise(true);
            removeButton->setText(QStringLiteral("%1 ×").arg(keyLabel(key)));
            removeButton->setToolTip(QStringLiteral("移除按键 %1").arg(keyLabel(key)));
            removeButton->setObjectName(previousDirection
                                            ? QStringLiteral("removePreviousCustomKey")
                                            : QStringLiteral("removeNextCustomKey"));
            connect(removeButton, &QToolButton::clicked, this,
                    [this, previousDirection, key] { removeCustomKey(previousDirection, key); });
            layout->addWidget(removeButton, 1 + index / 2, index % 2, Qt::AlignLeft);
        }
        layout->setColumnStretch(0, 1);
        layout->setColumnStretch(1, 1);
    };

    refresh(previousCustomKeysLayout_, previousKeys_, true);
    refresh(nextCustomKeysLayout_, nextKeys_, false);
}

void QuickSwitchPage::bindingChanged(bool previousDirection, int keyIndex, bool checked)
{
    if (keyIndex < 0 || keyIndex >= static_cast<int>(quickSwitchKeyOptions().size())) {
        return;
    }
    const QString &key = quickSwitchKeyOptions()[keyIndex];
    QStringList &selectedKeys = previousDirection ? previousKeys_ : nextKeys_;
    QStringList &otherKeys = previousDirection ? nextKeys_ : previousKeys_;
    if (checked) {
        otherKeys.removeAll(key);
        if (!selectedKeys.contains(key)) {
            selectedKeys.append(key);
        }
    } else {
        selectedKeys.removeAll(key);
    }
    setKeys(previousKeys_, nextKeys_);
    emit keysChanged(previousKeys_, nextKeys_);
}
