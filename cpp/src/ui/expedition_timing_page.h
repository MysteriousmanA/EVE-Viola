#pragma once

#include <QWidget>

class QButtonGroup;
class QDateTimeEdit;
class QSpinBox;
class QVBoxLayout;

class ExpeditionTimingPage final : public QWidget {
public:
    explicit ExpeditionTimingPage(QWidget* parent = nullptr);
    void syncCurrentTime();

private:
    [[nodiscard]] QString selectedValue(const QButtonGroup* group) const;
    void updateDefaultDuration(const QString& expeditionType);
    void calculateExpiry();
    void showEmptyHistory();

    QButtonGroup* factionGroup_{};
    QButtonGroup* typeGroup_{};
    QDateTimeEdit* startTime_{};
    QSpinBox* deltaDays_{};
    QSpinBox* deltaHours_{};
    QSpinBox* deltaMinutes_{};
    QVBoxLayout* historyLayout_{};
    QWidget* emptyHistory_{};
};
