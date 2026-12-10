#include "ui/common/page_widgets.h"
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QTableWidget>
#include <QHeaderView>
namespace PageWidgets
{
QLabel *makeHeading(const QString &text)
{
    auto *heading = new QLabel(text);
    heading->setObjectName(QStringLiteral("sectionTitle"));
    return heading;
}

QLabel *makeDescription(const QString &text)
{
    auto *description = new QLabel(text);
    description->setObjectName(QStringLiteral("muted"));
    description->setWordWrap(true);
    return description;
}

QFrame *addCollapsibleSection(QVBoxLayout *layout, const QString &title,
                              const QString &toggleName, const QString &panelName, bool expanded)
{
    auto *toggle = new QPushButton(layout->parentWidget());
    toggle->setObjectName(toggleName);
    toggle->setProperty("sectionToggle", true);
    toggle->setAccessibleName(title);
    toggle->setCheckable(true);
    toggle->setChecked(expanded);
    layout->addWidget(toggle);

    auto *panel = new QFrame(layout->parentWidget());
    panel->setObjectName(panelName);
    panel->setProperty("sectionPanel", true);
    layout->addWidget(panel);
    const auto setExpanded = [toggle, panel, title](bool open) {
        toggle->setText((open ? QStringLiteral("▼  ") : QStringLiteral("▶  ")) + title);
        panel->setVisible(open);
    };
    QObject::connect(toggle, &QPushButton::toggled, panel, setExpanded);
    setExpanded(expanded);
    return panel;
}

void configureTable(QTableWidget *table)
{
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(36);
    table->horizontalHeader()->setStretchLastSection(true);
}

void fitTableHeightToRows(QTableWidget *table)
{
    table->ensurePolished();
    table->setFixedHeight(table->horizontalHeader()->sizeHint().height()
                          + table->verticalHeader()->length() + 2 * table->frameWidth());
}

QTableWidgetItem *item(const QString &text)
{
    auto *result = new QTableWidgetItem(text);
    result->setToolTip(text);
    return result;
}

} // namespace PageWidgets
