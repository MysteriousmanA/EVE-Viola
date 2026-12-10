#pragma once
#include <QObject>
#include "config/config_types.h"
class QWidget;
class ColorRuleController final : public QObject
{
    Q_OBJECT
  public:
    ColorRuleController(QList<ColorRule>& rules, int& nextNumber,
        const QList<RegionPreset>& presets, const QList<PixelColorTarget>& defaults, QWidget* host);
    void createColorRule();
    void editColorRuleNumber(int number);
    void deleteColorRuleNumber(int number);
  signals:
    void rulesChanged();
    void persistRequested();

  private:
    QList<ColorRule>& rules_;
    int& nextNumber_;
    const QList<RegionPreset>& presets_;
    const QList<PixelColorTarget>& defaults_;
    QWidget *host_;
};
