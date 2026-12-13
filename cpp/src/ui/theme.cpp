#include "ui/theme.h"

#include <QApplication>
#include <QStyleHints>

namespace {

struct ThemeColor {
    const char* token;
    const char* black;
    const char* white;
};

constexpr ThemeColor colors[] = {
    {"@text@", "#E8F0F5", "#243446"},
    {"@heading@", "#F4F8FA", "#14263A"},
    {"@muted@", "#8FA5B2", "#536579"},
    {"@window@", "#0C151D", "#F3F6FA"},
    {"@surface@", "#101E27", "#FFFFFF"},
    {"@field@", "#0F1B24", "#FFFFFF"},
    {"@alternate@", "#11212B", "#F1F5F9"},
    {"@button@", "#152631", "#E8EFF5"},
    {"@hover@", "#1B3442", "#D8E6F0"},
    {"@pressed@", "#10202A", "#C9DCE9"},
    {"@border@", "#344B56", "#AABAC8"},
    {"@subtleBorder@", "#263D49", "#CFDAE3"},
    {"@focus@", "#5AB6D9", "#146899"},
    {"@accent@", "#176F94", "#126496"},
    {"@accentHover@", "#18779A", "#0D547F"},
    {"@accentPressed@", "#126D92", "#10496A"},
    {"@accentEdge@", "#35A5D0", "#317AA4"},
    {"@selection@", "#1D5C76", "#C5E2F4"},
    {"@secondaryText@", "#C9D7DE", "#30475B"},
    {"@accentText@", "#8DD5F2", "#145C83"},
    {"@tint@", "#132B37", "#E4F1F8"},
    {"@disabled@", "#101C24", "#EDF1F5"},
    {"@dangerSurface@", "#40252A", "#FCE8E8"},
    {"@dangerHover@", "#51303A", "#F8D9DC"},
    {"@dangerPressed@", "#331C22", "#F4CBCF"},
    {"@dangerText@", "#FFC9C9", "#882738"},
    {"@dangerBorder@", "#A95B61", "#B75C69"},
    {"@red@", "#FF8D8D", "#9A293E"},
    {"@blue@", "#82B5FF", "#245D9E"},
    {"@successText@", "#89E2BC", "#155B46"},
    {"@successSurface@", "#14332E", "#DDF4E9"},
    {"@successBorder@", "#306054", "#78AD94"},
};

QString makeStyleSheet(AppTheme theme)
{
    QString sheet = QStringLiteral(R"(
QWidget {
    color: @text@;
    font-family: "Microsoft YaHei UI", "Segoe UI Variable", sans-serif;
    font-size: 13px;
}
QMainWindow, QWidget#managerRoot, QDialog, QStatusBar, QCalendarWidget {
    background: @window@;
    color: @text@;
}
QToolTip {
    background: @surface@;
    color: @heading@;
    border: 1px solid @focus@;
    padding: 3px 6px;
}
QLabel#title { color: @heading@; font-size: 25px; font-weight: 650; }
QLabel#sectionTitle, QLabel#softwareOptionsTitle, QLabel#presetSectionTitle {
    color: @heading@;
    font-size: 19px;
    font-weight: 650;
}
QLabel#muted, QLabel#count, QLabel#source { color: @muted@; }
QLabel#redPixelPercentage { color: @red@; }
QLabel#whitePixelPercentage { color: @text@; }
QLabel#bluePixelPercentage { color: @blue@; }
QComboBox, QAbstractSpinBox {
    background: @field@;
    color: @text@;
    border: 1px solid @border@;
    border-radius: 4px;
    padding: 4px 7px;
    selection-color: @heading@;
    selection-background-color: @selection@;
}
QComboBox QLineEdit, QAbstractSpinBox QLineEdit {
    background: transparent;
    border: 0;
    padding: 0;
}
QToolButton, QCalendarWidget QWidget#qt_calendar_navigationbar {
    background: @button@;
    color: @text@;
}
QToolButton:hover, QToolButton:checked {
    background: @selection@;
    color: @heading@;
}
QPushButton#createButton {
    background: @accent@;
    color: white;
    border: 1px solid @accentEdge@;
    border-radius: 7px;
    padding: 11px 18px;
    font-size: 14px;
    font-weight: 650;
}
QPushButton#createButton:hover { background: @accentHover@; }
QPushButton#createButton:pressed { background: @accentPressed@; }
QPushButton#createButton:focus { border: 2px solid @focus@; }
QPushButton#closeAllButton {
    background: @dangerSurface@;
    color: @dangerText@;
    border: 1px solid @dangerBorder@;
    border-radius: 7px;
    padding: 11px 18px;
    font-size: 14px;
    font-weight: 650;
}
QPushButton#closeAllButton:hover { background: @dangerHover@; }
QPushButton#closeAllButton:pressed { background: @dangerPressed@; }
QWidget#bottomBar {
    border-top: 1px solid @subtleBorder@;
    background: transparent;
}
QPushButton#forceQuitButton {
    background: @dangerSurface@;
    color: @dangerText@;
    border: 1px solid @dangerBorder@;
    border-radius: 6px;
    padding: 8px 22px;
    font-size: 13px;
    font-weight: 700;
}
QPushButton#forceQuitButton:hover { background: @dangerHover@; }
QPushButton#forceQuitButton:pressed { background: @dangerPressed@; }
QPushButton {
    background: @button@;
    color: @secondaryText@;
    border: 1px solid @border@;
    border-radius: 5px;
    padding: 7px 12px;
}
QPushButton:hover { background: @hover@; border-color: @focus@; color: @text@; }
QPushButton:pressed { background: @pressed@; }
QPushButton:disabled { color: @muted@; background: @disabled@; border-color: @subtleBorder@; }
QFrame#softwareOptionsPanel {
    background: @surface@;
    border: 1px solid @border@;
    border-left: 3px solid @accentEdge@;
    border-radius: 7px;
}
QFrame#automaticSwitchPanel QDoubleSpinBox {
    background: @field@;
    color: @heading@;
    border: 1px solid @border@;
    border-radius: 5px;
    padding: 5px 7px;
    min-width: 68px;
}
QFrame#automaticSwitchPanel QDoubleSpinBox:focus { border-color: @focus@; }
QFrame#automaticSwitchPanel QDoubleSpinBox:disabled {
    color: @muted@;
    background: @disabled@;
    border-color: @subtleBorder@;
}
QPushButton[accent="true"] { background: @accent@; border-color: @accentEdge@; color: white; font-weight: 650; }
QPushButton[accent="true"]:hover { background: @accentHover@; }
QGroupBox#colorRuleConditionGroup,
QGroupBox#expeditionOptionsPanel, QGroupBox#expeditionTimePanel,
QGroupBox#pagePartitionSettingsPanel, QWidget#quickSwitchPage QGroupBox,
QWidget#quickFunctionKeysPage QGroupBox {
    background: @surface@;
    border: 1px solid @border@;
    border-radius: 7px;
    margin-top: 10px;
    padding-top: 4px;
}
QPushButton[sectionToggle="true"] {
    text-align: left;
    color: @accentText@;
    font-weight: 650;
}
QFrame[sectionPanel="true"] {
    background: @surface@;
    border: 1px solid @border@;
    border-radius: 8px;
}
QLabel#petSectionTitle {
    color: @heading@;
    font-size: 16px;
    font-weight: 650;
}
QLabel#desktopPetImageName {
    color: @muted@;
}
QLabel#desktopPetZoomValue, QLabel#desktopPetSizeValue {
    color: @accentText@;
    font-family: "Cascadia Mono", "Microsoft YaHei UI", monospace;
    font-weight: 650;
}
QLabel#desktopPetStatus {
    color: @accentText@;
    background: @tint@;
    border-left: 3px solid @accentEdge@;
    border-radius: 4px;
    padding: 8px 10px;
}
QRadioButton#desktopPetCircleCrop, QRadioButton#desktopPetSquareCrop {
    color: @secondaryText@;
    spacing: 7px;
    padding: 4px 8px;
}
QRadioButton#desktopPetCircleCrop::indicator,
QRadioButton#desktopPetSquareCrop::indicator {
    width: 15px;
    height: 15px;
}
QGroupBox#colorRuleConditionGroup::title,
QGroupBox#expeditionOptionsPanel::title, QGroupBox#expeditionTimePanel::title,
QGroupBox#pagePartitionSettingsPanel::title, QWidget#quickSwitchPage QGroupBox::title,
QWidget#quickFunctionKeysPage QGroupBox::title {
    color: @accentText@;
    subcontrol-origin: margin;
    left: 12px;
    padding: 0 5px;
    font-weight: 650;
}
QGroupBox#expeditionTimePanel QDateTimeEdit,
QGroupBox#expeditionTimePanel QSpinBox,
QGroupBox#pagePartitionSettingsPanel QSpinBox {
    background: @field@;
    color: @heading@;
    border: 1px solid @border@;
    border-radius: 5px;
    padding: 6px 8px;
    selection-background-color: @selection@;
}
QGroupBox#expeditionTimePanel QDateTimeEdit:focus,
QGroupBox#expeditionTimePanel QSpinBox:focus { border-color: @focus@; }
QFrame#expeditionResultCard {
    background: @tint@;
    border: 1px solid @accentEdge@;
    border-left: 4px solid @accentEdge@;
    border-radius: 7px;
}
QLabel#expeditionResultValue {
    color: @heading@;
    font-family: "Cascadia Mono", "Microsoft YaHei UI", monospace;
    font-size: 19px;
    font-weight: 650;
}
QFrame#replicaRow {
    background: @surface@;
    border: 1px solid @subtleBorder@;
    border-radius: 7px;
}
QWidget#sourceWindowCell {
    background: @field@;
    border-radius: 6px;
}
QWidget#sourceWindowCell[grouped="true"] {
    background: @tint@;
}
QLabel#sourceWindowLabel {
    color: @accentText@;
    font-weight: 700;
}
QLabel#sourceGroupCount {
    color: @accentText@;
    font-size: 12px;
}
QLabel#replicaPerformanceEstimate {
    color: @muted@;
    font-size: 12px;
}
QFrame#sourceGroupBar {
    background: @accentEdge@;
    border: none;
    border-radius: 2px;
}
QLabel#replicaBadge {
    background: @tint@;
    color: @accentText@;
    border-radius: 5px;
    padding: 5px 8px;
    font-family: "Cascadia Mono", monospace;
    font-weight: 700;
}
QPushButton#closeButton {
    background: transparent;
    color: @muted@;
    border: 1px solid @border@;
    border-radius: 5px;
    padding: 6px 10px;
}
QPushButton#closeButton:hover {
    color: @dangerText@;
    border-color: @dangerBorder@;
    background: @dangerSurface@;
}
QComboBox#statisticsInterval {
    background: @field@;
    color: @secondaryText@;
    border: 1px solid @border@;
    border-radius: 4px;
    padding: 4px 7px;
    min-width: 58px;
}
QComboBox#statisticsInterval:hover { border-color: @focus@; }
QLabel#statisticsStatus, QLabel#collapsedStatisticsStatus {
    color: @muted@;
    background: @alternate@;
    border: 1px solid @border@;
    border-radius: 4px;
    padding: 3px 10px;
}
QLabel#statisticsStatus[sampling="true"], QLabel#collapsedStatisticsStatus[sampling="true"] {
    color: @successText@;
    background: @successSurface@;
    border-color: @successBorder@;
}
QLineEdit, QTextEdit, QPlainTextEdit {
    background: @field@;
    color: @text@;
    border: 1px solid @border@;
    border-radius: 4px;
    padding: 7px 8px;
    selection-background-color: @selection@;
    selection-color: @heading@;
    placeholder-text-color: @muted@;
}
QLineEdit:focus { border-color: @focus@; }
QLineEdit#whitelistSourceTitle { padding: 2px 7px; }
QAbstractItemView {
    background: @field@;
    color: @text@;
    alternate-background-color: @alternate@;
    border: 1px solid @subtleBorder@;
    border-radius: 6px;
    gridline-color: @subtleBorder@;
    selection-background-color: @selection@;
    selection-color: @heading@;
}
QTableWidget::item, QListWidget#logicShortcutList::item { padding: 6px 8px; }
QAbstractItemView::item:disabled, QCheckBox:disabled, QRadioButton:disabled,
QComboBox:disabled, QAbstractSpinBox:disabled, QLineEdit:disabled, QToolButton:disabled {
    color: @muted@;
}
QHeaderView::section {
    background: @tint@;
    color: @accentText@;
    border: 0;
    border-right: 1px solid @subtleBorder@;
    border-bottom: 1px solid @border@;
    padding: 8px;
    font-weight: 650;
}
QScrollArea { border: 0; background: transparent; }
QScrollArea > QWidget > QWidget { background: transparent; }
QMenu { background: @surface@; border: 1px solid @border@; padding: 5px; }
QMenu::item { padding: 7px 24px 7px 10px; border-radius: 4px; }
QMenu::item:selected { background: @selection@; color: @heading@; }
QMenu::item:disabled { color: @muted@; }
QTabWidget::pane {
    border: 1px solid @subtleBorder@;
    border-radius: 7px;
    top: -1px;
    background: @window@;
}
QTabBar::tab {
    background: @field@;
    color: @muted@;
    border: 1px solid @subtleBorder@;
    border-bottom: 0;
    padding: 9px 20px;
    margin-right: 2px;
    border-top-left-radius: 6px;
    border-top-right-radius: 6px;
    font-weight: 600;
}
QTabBar::tab:selected {
    background: @surface@;
    color: @accentText@;
    border-color: @border@;
}
QTabBar::tab:hover:!selected { background: @hover@; color: @accentText@; }
QTabWidget#mainTabs QTabBar::tab { padding: 8px 5px; }

QFrame#homeDivider { color: @subtleBorder@; }
QLabel#desktopPetSpeechBubble, QTextBrowser#desktopPetHistoryBubble {
    color: @heading@; background: @tint@; border: 1px solid @accentEdge@;
    border-radius: 10px; padding: 8px 12px; font-size: 13px;
}
QFrame#replicaLayoutControls {
    background: @surface@; border: 1px solid @border@; border-radius: 8px;
}
QFrame#replicaLayoutControls QLabel { color: @heading@; background: transparent; border: none; }
QPushButton#replicaLayoutPreviewAccept { background: @accent@; color: white; }
QPushButton#replicaLayoutPreviewAccept:hover { background: @accentHover@; }
)");
    if (theme == AppTheme::White) {
        sheet += QStringLiteral(R"(
QCheckBox::indicator, QAbstractItemView::indicator {
    width: 16px;
    height: 16px;
    border: 1px solid @muted@;
    border-radius: 3px;
    background: @field@;
}
QCheckBox::indicator:checked, QAbstractItemView::indicator:checked,
QCheckBox::indicator:indeterminate, QAbstractItemView::indicator:indeterminate {
    background: @accent@;
    border-color: @accent@;
}
QCheckBox::indicator:checked, QAbstractItemView::indicator:checked {
    image: url(:/theme/checked.svg);
}
QCheckBox::indicator:indeterminate, QAbstractItemView::indicator:indeterminate {
    image: url(:/theme/partially-checked.svg);
}
QCheckBox::indicator:disabled:unchecked, QAbstractItemView::indicator:disabled:unchecked {
    background: @disabled@;
    border-color: @border@;
}
QCheckBox::indicator:disabled:checked, QAbstractItemView::indicator:disabled:checked,
QCheckBox::indicator:disabled:indeterminate, QAbstractItemView::indicator:disabled:indeterminate {
    background: @muted@;
    border-color: @muted@;
}
)");
    }
    for (const auto& color : colors) {
        sheet.replace(QLatin1StringView(color.token),
                      QLatin1StringView(theme == AppTheme::White ? color.white : color.black));
    }
    return sheet;
}

} // namespace

const QString& appStyleSheet(AppTheme theme)
{
    static const QString black = makeStyleSheet(AppTheme::Black);
    static const QString white = makeStyleSheet(AppTheme::White);
    return theme == AppTheme::White ? white : black;
}

void applyAppTheme(AppTheme theme)
{
    QGuiApplication::styleHints()->setColorScheme(
        theme == AppTheme::White ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
    const auto& sheet = appStyleSheet(theme);
    if (qApp->styleSheet() != sheet) { qApp->setStyleSheet(sheet); }
}
