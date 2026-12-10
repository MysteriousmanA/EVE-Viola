#pragma once
#include <QString>
class QFrame;
class QLabel;
class QTableWidget;
class QTableWidgetItem;
class QVBoxLayout;
namespace PageWidgets
{
QLabel *makeHeading(const QString &text);
QLabel *makeDescription(const QString &text);
QFrame *addCollapsibleSection(QVBoxLayout *layout, const QString &title,
                              const QString &toggleName, const QString &panelName,
                              bool expanded = false);
void configureTable(QTableWidget *table);
void fitTableHeightToRows(QTableWidget *table);
QTableWidgetItem *item(const QString &text);
} // namespace PageWidgets
