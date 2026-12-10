#include "ui/pages/color_rule/color_tolerance_dialog.h"

#include "config/config_types.h"
#include "ui/common/editor_dialogs.h"
#include "ui/pixel_color_editor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>

bool editColorTolerances(QWidget* parent, QList<PixelColorTarget>& defaults, QList<RegionPreset>& presets)
{
    auto draftDefaults = defaults;
    auto draftPresets = presets;
    EditorDialogs::Dialog dialog(parent);
    dialog.setObjectName(QStringLiteral("colorToleranceSettingsDialog"));
    dialog.setWindowTitle(QStringLiteral("颜色容差设置"));
    dialog.resize(520, 240);
    auto* layout = new QVBoxLayout(&dialog);
    auto* description = new QLabel(QStringLiteral(
        "通用设置适用于所有未单独设置的区域。区域覆盖对该预设的所有小窗和逻辑条件生效。"));
    description->setWordWrap(true);
    layout->addWidget(description);

    auto* scope = new QComboBox;
    scope->setObjectName(QStringLiteral("colorToleranceScope"));
    scope->addItem(QStringLiteral("通用设置"));
    for (const auto& preset : draftPresets) { scope->addItem(preset.name); }
    layout->addWidget(scope);
    auto* inherit = new QCheckBox(QStringLiteral("使用通用设置"));
    inherit->setObjectName(QStringLiteral("inheritColorTolerances"));
    layout->addWidget(inherit);
    auto* edit = new QPushButton(QStringLiteral("设置颜色及容差…"));
    edit->setObjectName(QStringLiteral("editColorTolerances"));
    layout->addWidget(edit);
    auto* summary = new QLabel;
    summary->setWordWrap(true);
    layout->addWidget(summary);

    const auto refresh = [&] {
        const int index = scope->currentIndex() - 1;
        inherit->setVisible(index >= 0);
        inherit->setChecked(index >= 0 && draftPresets[index].colorTolerances.isEmpty());
        edit->setEnabled(index < 0 || !inherit->isChecked());
        const auto targets = regionColorTolerances(draftPresets, draftDefaults,
            index < 0 ? QString{} : draftPresets[index].name);
        QStringList entries;
        for (const auto& target : targets) {
            entries.append(QStringLiteral("%1：%2").arg(target.color,
                target.tolerance < 0 ? QStringLiteral("预设范围") : QString::number(target.tolerance)));
        }
        summary->setText(entries.join(QStringLiteral("；")));
    };
    QObject::connect(scope, &QComboBox::currentIndexChanged, &dialog, refresh);
    QObject::connect(inherit, &QCheckBox::clicked, &dialog, [&](bool checked) {
        const int index = scope->currentIndex() - 1;
        if (index < 0) { return; }
        draftPresets[index].colorTolerances = checked ? QList<PixelColorTarget>{} : draftDefaults;
        refresh();
    });
    QObject::connect(edit, &QPushButton::clicked, &dialog, [&] {
        const int index = scope->currentIndex() - 1;
        auto& targets = index < 0 ? draftDefaults : draftPresets[index].colorTolerances;
        if (const auto result = promptStatisticsColors(&dialog, targets)) {
            targets = *result;
            refresh();
        }
    });

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    refresh();
    if (dialog.exec() != QDialog::Accepted) { return false; }

    // Nested editors run an event loop. Presets may have changed while the dialog was open.
    defaults = draftDefaults;
    for (auto& preset : presets) {
        for (const auto& edited : draftPresets) {
            if (preset.name == edited.name) {
                preset.colorTolerances = edited.colorTolerances;
                break;
            }
        }
    }
    return true;
}
