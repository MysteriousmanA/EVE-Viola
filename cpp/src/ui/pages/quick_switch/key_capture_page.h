#pragma once

#include <QWidget>

class QPushButton;

class KeyCapturePage : public QWidget
{
    Q_OBJECT

  public:
    using QWidget::QWidget;
    ~KeyCapturePage() override;
    void captureInput(const QString &key);

  signals:
    void captureRequested(bool enabled);

  protected:
    QPushButton *makeListenButton(const QString &name, const QString &toolTip);
    static QString keyLabel(const QString &key);
    virtual bool applyCapturedKey(QPushButton *button, const QString &key) = 0;
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    void finishListening();

    QPushButton *activeListenButton_{};
};
