#pragma once

#include <QWidget>

class QComboBox;

class PixelColorEditor final : public QWidget {
public:
    explicit PixelColorEditor(const QString& color, QWidget* parent = nullptr);
    [[nodiscard]] QString selectedColor() const;
    [[nodiscard]] QComboBox* combo() const { return combo_; }

private:
    QComboBox* combo_{};
};
