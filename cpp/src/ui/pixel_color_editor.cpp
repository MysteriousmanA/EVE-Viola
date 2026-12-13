#include "ui/pixel_color_editor.h"

#include "features/replica/pixel_statistics.h"
#include "ui/common/editor_dialogs.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>

PixelColorEditor::PixelColorEditor(const QString& initial, QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("pixelColorEditor"));
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    combo_ = new QComboBox(this);
    combo_->setEditable(true);
    combo_->setInsertPolicy(QComboBox::NoInsert);
    combo_->setMinimumContentsLength(8);
    combo_->setMinimumWidth(110);
    combo_->addItem(QStringLiteral("无"), QString{});
    for (const auto& name : pixelColorCategoryNames()) { combo_->addItem(name, name); }
    combo_->lineEdit()->setPlaceholderText(QStringLiteral("#RRGGBB"));
    combo_->setToolTip(QStringLiteral(
        "选择红/白/蓝预设，或输入任意 #RRGGBB 色值。蓝色为 EVE 蓝 #304F5B，预设 RGB 容差为 16。"));
    auto* choose = new QPushButton(QStringLiteral("选色…"), this);
    choose->setObjectName(QStringLiteral("choosePixelColor"));
    connect(choose, &QPushButton::clicked, this, [this] {
        const auto initialColor = pixelColorValue(combo_->currentText().trimmed());
        const auto color = EditorDialogs::getColor(
            initialColor.isValid() ? initialColor : QColor(Qt::green), this,
            QStringLiteral("选择统计颜色"));
        if (color.isValid()) { combo_->setCurrentText(color.name()); }
    });
    combo_->setCurrentText(initial.isEmpty() ? QStringLiteral("无") : initial);
    layout->addWidget(combo_, 1);
    layout->addWidget(choose);
}

QString PixelColorEditor::selectedColor() const
{
    const QString text = combo_->currentText().trimmed();
    const QColor color = pixelColorValue(text);
    if (!color.isValid()) { return {}; }
    return text.startsWith(QLatin1Char('#')) ? color.name() : text;
}
