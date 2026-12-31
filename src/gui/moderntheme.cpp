/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If
 * you modify file(s), you may extend this exception to your version of the
 * file(s), but you are not obligated to do so. If you do not wish to do so,
 * delete this exception statement from your version.
 */

#include "moderntheme.h"

#include <algorithm>

#include <QEnterEvent>
#include <QEvent>
#include <QFile>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHash>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmap>
#include <QStyle>
#include <QSvgRenderer>
#include <QTransform>
#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

using namespace Qt::Literals::StringLiterals;

namespace
{
    QString rgbaString(const QColor &c)
    {
        if (c.alpha() == 255)
            return c.name(QColor::HexRgb);
        return u"rgba(%1, %2, %3, %4)"_s
            .arg(c.red())
            .arg(c.green())
            .arg(c.blue())
            .arg(QString::number(c.alphaF(), 'f', 3));
    }

    QPixmap renderSvgBytes(const QByteArray &svgBytes, const int sizePx, const bool mirrorHorizontally)
    {
        QSvgRenderer renderer {svgBytes};
        if (!renderer.isValid())
            return {};

        const int px = qMax(1, sizePx * 2); // 2x crisp HiDPI rendering
        QPixmap pixmap {px, px};
        pixmap.setDevicePixelRatio(2.0);
        pixmap.fill(Qt::transparent);

        QPainter painter {&pixmap};
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        if (mirrorHorizontally)
        {
            painter.translate(sizePx, 0);
            painter.scale(-1.0, 1.0);
        }
        renderer.render(&painter, QRectF(0, 0, sizePx, sizePx));
        painter.end();
        return pixmap;
    }
}

namespace ModernTheme
{
    QList<AccentSpec> accents()
    {
        static const QList<AccentSpec> list = {
            {u"blurple"_s, u"Blurple"_s, QColor(0x58, 0x65, 0xF2), QColor(0x47, 0x52, 0xC4), QColor(0xFF, 0xFF, 0xFF)},
            {u"indigo"_s, u"Indigo"_s, QColor(0x63, 0x66, 0xF1), QColor(0x4F, 0x46, 0xE5), QColor(0xFF, 0xFF, 0xFF)},
            {u"steel"_s, u"Steel"_s, QColor(0x3B, 0x82, 0xF6), QColor(0x25, 0x63, 0xEB), QColor(0xFF, 0xFF, 0xFF)},
            {u"emerald"_s, u"Emerald"_s, QColor(0x10, 0xB9, 0x81), QColor(0x05, 0x96, 0x69), QColor(0x0E, 0x0F, 0x12)},
            {u"mono"_s, u"Mono"_s, QColor(0xD4, 0xD4, 0xD8), QColor(0xE4, 0xE4, 0xE7), QColor(0x0E, 0x0F, 0x12)}
        };
        return list;
    }

    AccentSpec accentById(const QString &id)
    {
        static const QList<AccentSpec> list = accents();
        for (const AccentSpec &spec : list)
        {
            if (spec.id.compare(id, Qt::CaseInsensitive) == 0)
                return spec;
        }
        return list.first();
    }

    SurfaceTokens surfaceTokens(const bool dark)
    {
        if (dark)
        {
            return {
                .plane0 = QColor(0x0E, 0x0F, 0x12),
                .plane1 = QColor(0x14, 0x15, 0x19),
                .plane1Foot = QColor(0x11, 0x12, 0x16),
                .plane2 = QColor(0x1A, 0x1B, 0x20),
                .plane3 = QColor(0x22, 0x24, 0x2C),
                .plane3Hover = QColor(0x2B, 0x2E, 0x39),
                .rowHover = QColor(0x20, 0x22, 0x2A),
                .selected = QColor(0x25, 0x27, 0x33),
                .track = QColor(0x26, 0x28, 0x32),
                .border = QColor(255, 255, 255, 17),
                .borderStrong = QColor(255, 255, 255, 31),
                .textPrimary = QColor(0xF4, 0xF4, 0xF5),
                .textSecondary = QColor(0xA1, 0xA1, 0xAA),
                .textMeta = QColor(0x94, 0x9B, 0xA4),
                .textDim = QColor(0x80, 0x83, 0x8F),
                .barSeed = QColor(0x55, 0x5D, 0x7E),
                .barIdle = QColor(0x3D, 0x41, 0x4D),
                .ok = QColor(0x34, 0xD3, 0x99),
                .warn = QColor(0xF5, 0x9E, 0x0B),
                .danger = QColor(0xEF, 0x44, 0x44)
            };
        }

        return {
            .plane0 = QColor(0xE9, 0xEC, 0xEF),
            .plane1 = QColor(0xF3, 0xF4, 0xF6),
            .plane1Foot = QColor(0xEA, 0xEC, 0xEF),
            .plane2 = QColor(0xFF, 0xFF, 0xFF),
            .plane3 = QColor(0xE5, 0xE7, 0xEB),
            .plane3Hover = QColor(0xD6, 0xDA, 0xE1),
            .rowHover = QColor(0xF5, 0xF7, 0xFA),
            .selected = QColor(0xEC, 0xEF, 0xFC),
            .track = QColor(0xDF, 0xE3, 0xE8),
            .border = QColor(15, 23, 42, 23),
            .borderStrong = QColor(15, 23, 42, 41),
            .textPrimary = QColor(0x11, 0x18, 0x27),
            .textSecondary = QColor(0x4B, 0x55, 0x63),
            .textMeta = QColor(0x52, 0x5B, 0x66),
            .textDim = QColor(0x6B, 0x72, 0x80),
            .barSeed = QColor(0x7C, 0x85, 0xA6),
            .barIdle = QColor(0x9C, 0xA3, 0xAF),
            .ok = QColor(0x05, 0x96, 0x69),
            .warn = QColor(0xB4, 0x53, 0x09),
            .danger = QColor(0xDC, 0x26, 0x26)
        };
    }

    QPalette buildPalette(const bool dark, const AccentSpec &accent)
    {
        const SurfaceTokens s = surfaceTokens(dark);
        QPalette pal;

        pal.setColor(QPalette::Window, s.plane1);
        pal.setColor(QPalette::WindowText, s.textPrimary);
        pal.setColor(QPalette::Base, s.plane2);
        pal.setColor(QPalette::AlternateBase, s.plane1);
        pal.setColor(QPalette::ToolTipBase, s.plane0);
        pal.setColor(QPalette::ToolTipText, s.textPrimary);
        pal.setColor(QPalette::Text, s.textPrimary);
        pal.setColor(QPalette::PlaceholderText, s.textDim);
        pal.setColor(QPalette::Button, s.plane3);
        pal.setColor(QPalette::ButtonText, s.textPrimary);
        pal.setColor(QPalette::BrightText, s.textPrimary);
        pal.setColor(QPalette::Highlight, accent.base);
        pal.setColor(QPalette::HighlightedText, accent.foreground);
        pal.setColor(QPalette::Link, accent.base);
        pal.setColor(QPalette::LinkVisited, accent.hover);
        pal.setColor(QPalette::Light, dark ? QColor(0x4E, 0x52, 0x63) : QColor(0xFF, 0xFF, 0xFF));
        pal.setColor(QPalette::Midlight, s.plane3Hover);
        pal.setColor(QPalette::Mid, dark ? QColor(0x3D, 0x41, 0x50) : QColor(0xCB, 0xD5, 0xE1));
        pal.setColor(QPalette::Dark, dark ? s.plane0 : QColor(0x94, 0xA3, 0xB8));
        pal.setColor(QPalette::Shadow, s.plane0);

        pal.setColor(QPalette::Disabled, QPalette::WindowText, s.textDim);
        pal.setColor(QPalette::Disabled, QPalette::Text, s.textDim);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, s.textDim);
        pal.setColor(QPalette::Disabled, QPalette::Highlight, s.plane3);
        pal.setColor(QPalette::Disabled, QPalette::HighlightedText, s.textSecondary);

        return pal;
    }

    QString buildStyleSheet(const bool dark, const AccentSpec &accent, const bool compactRows)
    {
        const SurfaceTokens s = surfaceTokens(dark);
        const int rowPadV = compactRows ? 2 : 3;

        QString qss = QStringLiteral(R"(
QWidget {
    color: @TEXT1@;
    font-size: 13px;
}

QMainWindow, QDialog {
    background-color: @PLANE1@;
    color: @TEXT1@;
}

QLabel {
    background: transparent;
    color: @TEXT1@;
}

QFrame[frameShape="4"] {
    color: @BORDER@;
    background-color: @BORDER@;
    border: none;
    max-height: 1px;
    min-height: 1px;
}
QFrame[frameShape="5"] {
    color: @BORDER@;
    background-color: @BORDER@;
    border: none;
    max-width: 1px;
    min-width: 1px;
}

QScrollArea {
    background-color: transparent;
    border: none;
}
QScrollArea > QWidget > QWidget {
    background-color: transparent;
}

QMenuBar {
    background-color: @PLANE0@;
    color: @TEXT2@;
    border-bottom: 1px solid @BORDER@;
    padding: 2px 6px;
}
QMenuBar::item {
    background: transparent;
    padding: 4px 10px;
    border-radius: 5px;
}
QMenuBar::item:selected, QMenuBar::item:pressed {
    background-color: @PLANE3@;
    color: @TEXT1@;
}

QMenu {
    background-color: @PLANE0@;
    color: @TEXT1@;
    border: 1px solid @BORDER_STRONG@;
    border-radius: 8px;
    padding: 5px;
}
QMenu::item {
    padding: 6px 20px;
    border-radius: 5px;
    color: @TEXT1@;
}
QMenu::item:selected {
    background-color: @PLANE3@;
    color: @TEXT1@;
}
QMenu::item:disabled {
    color: @TEXT_DIM@;
}
QMenu::separator {
    height: 1px;
    background-color: @BORDER@;
    margin: 4px 6px;
}

QToolTip {
    background-color: @PLANE0@;
    color: @TEXT1@;
    border: 1px solid @BORDER_STRONG@;
    border-radius: 6px;
    padding: 5px 8px;
    font-size: 12px;
}

QToolButton {
    background-color: @PLANE3@;
    color: @TEXT1@;
    border: 1px solid @BORDER@;
    border-radius: 6px;
    padding: 4px;
}
QToolButton:hover {
    background-color: @PLANE3_HOVER@;
    border-color: @BORDER_STRONG@;
}
QToolButton:disabled {
    background-color: @PLANE1@;
    color: @TEXT_DIM@;
}

/* Navigation Rail (Plane 0) */
QFrame#modernNavRail {
    background-color: @PLANE0@;
    border: none;
}
QFrame#modernRailDivider {
    background-color: @BORDER@;
    border: none;
}
QToolButton[modernRailButton="true"] {
    background-color: transparent;
    border: none;
    border-radius: 8px;
    padding: 6px;
    color: @TEXT2@;
}
QToolButton[modernRailButton="true"]:hover {
    background-color: @PLANE3@;
    color: @TEXT1@;
}
QToolButton[modernRailButton="true"]:checked {
    background-color: @SEL@;
    border: none;
    color: @TEXT1@;
}
QToolButton#modernRailAddBtn {
    background-color: @ACCENT@;
    color: @ACCENT_FG@;
    border: none;
    border-radius: 8px;
    padding: 6px;
}
QToolButton#modernRailAddBtn:hover {
    background-color: @ACCENT_HOVER@;
}

/* Inner Shell & Top Header Bar (Plane 2) */
QFrame#modernInnerFrame {
    background-color: @PLANE1@;
    border: none;
}
QFrame#modernHeaderBar {
    background-color: @PLANE2@;
    border-bottom: 1px solid @BORDER@;
}
QLabel#modernHeaderTitle {
    color: @TEXT1@;
    font-size: 14px;
    font-weight: 600;
}

/* Main Tab Stack (borderless inside modern shell) */
QTabWidget#modernMainTabs::pane {
    border: none;
    border-radius: 0px;
    background-color: @PLANE1@;
}

/* Splitters — easy to grab, subtle hairline look */
QSplitter::handle {
    background-color: @PLANE1@;
}
QSplitter::handle:horizontal {
    width: 4px;
    border-left: 1px solid @BORDER@;
}
QSplitter::handle:vertical {
    height: 4px;
    border-top: 1px solid @BORDER@;
}
QSplitter::handle:hover {
    background-color: @ACCENT@;
}

/* Filter Sidebar & Lists (Plane 1) */
TransferListFiltersWidget, QListView#tabSelection {
    background-color: @PLANE1@;
    color: @TEXT2@;
    border: none;
    outline: none;
}
TransferListFiltersWidget QScrollArea,
TransferListFiltersWidget QScrollArea > QWidget > QWidget {
    background-color: @PLANE1@;
    border: none;
}
TransferListFiltersWidget QCheckBox {
    color: @TEXT_META@;
    font-size: 12px;
    font-weight: 500;
    padding: 4px 4px 2px 4px;
}
TransferListFiltersWidget QTreeView,
TransferListFiltersWidget QListView {
    background-color: @PLANE1@;
    color: @TEXT2@;
    border: none;
    outline: none;
    padding: 0px 2px;
}
TransferListFiltersWidget QTreeView::item,
TransferListFiltersWidget QListView::item {
    padding: @ROW_PAD@px 8px;
    border: none;
    border-radius: 6px;
    color: @TEXT2@;
    font-weight: 500;
}
QListView#tabSelection {
    padding: 6px;
}
QListView#tabSelection::item {
    padding: 6px 10px;
    border: none;
    border-radius: 6px;
    color: @TEXT2@;
    font-weight: 500;
}
TransferListFiltersWidget QTreeView::item:hover,
TransferListFiltersWidget QListView::item:hover,
QListView#tabSelection::item:hover {
    background-color: @ROW_HOVER@;
    color: @TEXT1@;
}
TransferListFiltersWidget QTreeView::item:selected,
TransferListFiltersWidget QListView::item:selected,
QListView#tabSelection::item:selected {
    background-color: @PLANE3@;
    color: @TEXT1@;
    font-weight: 500;
}

/* Transfer List & Data Tables (Plane 2) */
QTreeView, QTableView, ArticleListWidget, HtmlBrowser {
    background-color: @PLANE2@;
    alternate-background-color: @PLANE2@;
    color: @TEXT1@;
    border: none;
    outline: none;
    selection-background-color: @SEL@;
    selection-color: @TEXT1@;
}
QLabel#modernSectionHeading {
    color: @TEXT_META@;
    font-size: 12px;
    font-weight: 500;
}
QTreeView::item, QTableView::item {
    padding: 2px 4px;
    border: none;
}
QTreeView::item:hover, QTableView::item:hover {
    background-color: @ROW_HOVER@;
}
QTreeView::item:selected, QTableView::item:selected {
    background-color: @SEL@;
    color: @TEXT1@;
}
QHeaderView {
    background-color: @PLANE2@;
    border: none;
}
QHeaderView::section {
    background-color: @PLANE2@;
    color: @TEXT_META@;
    border: none;
    border-bottom: 1px solid @BORDER@;
    padding: 5px 10px;
    min-height: 22px;
    font-size: 12px;
    font-weight: 500;
}
QHeaderView::section:hover {
    color: @TEXT1@;
}

/* Properties Bottom Panel (Plane 1) */
PropertiesWidget {
    background-color: @PLANE1@;
    border: none;
}
QFrame#modernPropTabFrame {
    background-color: @PLANE1@;
    border-top: 1px solid @BORDER@;
    border-bottom: 1px solid @BORDER@;
}
QPushButton[modernPropTab="true"],
QPushButton[modernPropTab="true"]:default {
    background: transparent;
    color: @TEXT2@;
    border: none;
    border-bottom: 2px solid transparent;
    border-radius: 0px;
    padding: 7px 11px;
    font-size: 12px;
    font-weight: 500;
}
QPushButton[modernPropTab="true"]:hover,
QPushButton[modernPropTab="true"]:default:hover {
    color: @TEXT1@;
    background: transparent;
}
QPushButton[modernPropTab="true"][modernPropTabActive="true"],
QPushButton[modernPropTab="true"][modernPropTabActive="true"]:default {
    background: transparent;
    color: @TEXT1@;
    border: none;
    border-bottom: 2px solid @ACCENT@;
    font-weight: 500;
}

/* Inputs, Combos, Buttons */
QLineEdit, QSpinBox, QDoubleSpinBox, QTimeEdit, QDateTimeEdit, QComboBox {
    background-color: @PLANE0@;
    color: @TEXT1@;
    border: 1px solid @BORDER@;
    border-radius: 6px;
    padding: 2px 8px;
    font-size: 12px;
    selection-background-color: @ACCENT@;
    selection-color: @ACCENT_FG@;
}
QPlainTextEdit, QTextEdit {
    background-color: @PLANE0@;
    color: @TEXT1@;
    border: 1px solid @BORDER@;
    border-radius: 6px;
    padding: 6px 8px;
    selection-background-color: @ACCENT@;
    selection-color: @ACCENT_FG@;
}
QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QTimeEdit:hover, QDateTimeEdit:hover, QComboBox:hover,
QPlainTextEdit:hover, QTextEdit:hover {
    border-color: @BORDER_STRONG@;
}
QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus,
QSpinBox:focus, QDoubleSpinBox:focus, QTimeEdit:focus, QDateTimeEdit:focus, QComboBox:focus {
    border-color: @ACCENT@;
}
LineEdit {
    padding: 0px 8px;
    min-height: 26px;
    max-height: 26px;
}
QFrame#modernHeaderBar QComboBox {
    padding: 0px 8px;
    min-height: 26px;
    max-height: 26px;
}
QComboBox {
    combobox-popup: 0;
}
QComboBox::drop-down {
    width: 22px;
    border: none;
    background: transparent;
}
QComboBox::down-arrow {
    image: url(:/icons/modern/chevron-down.svg);
    width: 12px;
    height: 12px;
}
QComboBox QAbstractItemView {
    background-color: @PLANE0@;
    color: @TEXT1@;
    border: 1px solid @BORDER_STRONG@;
    border-radius: 6px;
    padding: 4px;
    selection-background-color: @PLANE3@;
    selection-color: @TEXT1@;
    outline: none;
}
QComboBox QAbstractItemView::item {
    padding: 5px 10px;
    border-radius: 4px;
}

QSpinBox::up-button, QDoubleSpinBox::up-button, QTimeEdit::up-button, QDateTimeEdit::up-button {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 18px;
    border: none;
    background: transparent;
}
QSpinBox::down-button, QDoubleSpinBox::down-button, QTimeEdit::down-button, QDateTimeEdit::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom right;
    width: 18px;
    border: none;
    background: transparent;
}
QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover, QTimeEdit::up-button:hover, QDateTimeEdit::up-button:hover,
QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover, QTimeEdit::down-button:hover, QDateTimeEdit::down-button:hover {
    background-color: @PLANE3@;
}
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow, QTimeEdit::up-arrow, QDateTimeEdit::up-arrow {
    image: url(:/icons/modern/chevron-up.svg);
    width: 12px;
    height: 12px;
}
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow, QTimeEdit::down-arrow, QDateTimeEdit::down-arrow {
    image: url(:/icons/modern/chevron-down.svg);
    width: 12px;
    height: 12px;
}

QPushButton {
    background-color: @PLANE3@;
    color: @TEXT1@;
    border: 1px solid @BORDER_STRONG@;
    border-radius: 6px;
    padding: 4px 12px;
    font-size: 12px;
    font-weight: 500;
}
QPushButton:hover {
    background-color: @PLANE3_HOVER@;
}
QPushButton:default {
    background-color: @ACCENT@;
    color: @ACCENT_FG@;
    border-color: @ACCENT@;
}
QPushButton:default:hover {
    background-color: @ACCENT_HOVER@;
}
QPushButton:disabled {
    color: @TEXT_DIM@;
    background-color: @PLANE1@;
    border-color: @BORDER@;
}

/* Checkboxes & Radio Buttons */
QCheckBox, QRadioButton {
    spacing: 7px;
    color: @TEXT1@;
}
QCheckBox::indicator,
QGroupBox::indicator,
QTreeView::indicator,
QListView::indicator {
    width: 15px;
    height: 15px;
    border-radius: 4px;
    border: 1px solid @CHECK_BORDER@;
    background-color: @PLANE0@;
}
QCheckBox::indicator:hover,
QGroupBox::indicator:hover,
QTreeView::indicator:hover,
QListView::indicator:hover {
    border-color: @ACCENT@;
}
QCheckBox::indicator:checked,
QGroupBox::indicator:checked,
QTreeView::indicator:checked,
QListView::indicator:checked {
    background-color: @ACCENT@;
    border-color: @ACCENT@;
    image: url(:/icons/modern/check.svg);
}
QCheckBox::indicator:indeterminate,
QTreeView::indicator:indeterminate,
QListView::indicator:indeterminate {
    background-color: @ACCENT@;
    border-color: @ACCENT@;
    image: url(:/icons/modern/minus.svg);
}
QCheckBox::indicator:disabled,
QGroupBox::indicator:disabled,
QTreeView::indicator:disabled,
QListView::indicator:disabled {
    background-color: @PLANE1@;
    border-color: @BORDER@;
}
QRadioButton::indicator {
    width: 15px;
    height: 15px;
    border-radius: 8px;
    border: 1px solid @CHECK_BORDER@;
    background-color: @PLANE0@;
}
QRadioButton::indicator:hover {
    border-color: @ACCENT@;
}
QRadioButton::indicator:checked {
    width: 7px;
    height: 7px;
    border-radius: 8px;
    background-color: @ACCENT_FG@;
    border: 5px solid @ACCENT@;
}
QRadioButton::indicator:disabled {
    background-color: @PLANE1@;
    border-color: @BORDER@;
}
QRadioButton::indicator:checked:disabled {
    background-color: @PLANE1@;
    border: 5px solid @BORDER_STRONG@;
}

/* Sliders & Progress Bars */
QSlider::groove:horizontal {
    height: 4px;
    border-radius: 2px;
    background-color: @TRACK@;
}
QSlider::sub-page:horizontal {
    height: 4px;
    border-radius: 2px;
    background-color: @ACCENT@;
}
QSlider::handle:horizontal {
    width: 14px;
    height: 14px;
    margin: -5px 0;
    border-radius: 7px;
    background-color: @ACCENT_FG@;
    border: 2px solid @ACCENT@;
}
QProgressBar {
    background-color: @TRACK@;
    color: @TEXT1@;
    border: none;
    border-radius: 3px;
    height: 6px;
    text-align: center;
    font-size: 11px;
}
QProgressBar::chunk {
    background-color: @ACCENT@;
    border-radius: 3px;
}
)");
        qss += QStringLiteral(R"(
QGroupBox {
    background-color: transparent;
    border: 1px solid @BORDER@;
    border-radius: 8px;
    margin-top: 20px;
    padding: 12px 10px 10px 10px;
    font-size: 12px;
    font-weight: 500;
    color: @TEXT1@;
}
QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    margin: 0 8px;
    padding: 0 4px;
    background-color: @PLANE1@;
    color: @TEXT_META@;
    font-size: 12px;
    font-weight: 500;
}
QGroupBox#modernInlineCheckGroup,
QGroupBox[modernNestedGroup="true"] {
    border: none;
    border-radius: 0px;
    margin-top: 20px;
    padding: 8px 0px 6px 0px;
    font-size: 12px;
    font-weight: 500;
}
QGroupBox#modernInlineCheckGroup::title,
QGroupBox[modernNestedGroup="true"]::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    margin: 0px;
    padding: 0px 4px;
    background-color: transparent;
    color: @TEXT2@;
    font-size: 12px;
    font-weight: 500;
}
OptionsDialog QGroupBox {
    background-color: transparent;
    border: none;
    border-top: 1px solid @BORDER@;
    border-radius: 0px;
    margin-top: 22px;
    padding: 12px 2px 8px 2px;
    font-size: 12px;
    font-weight: 600;
    color: @TEXT1@;
}
OptionsDialog QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    margin: 0px;
    padding: 0px 4px;
    background-color: @PLANE1@;
    color: @TEXT1@;
    font-size: 12px;
    font-weight: 600;
}
OptionsDialog QGroupBox[modernNestedGroup="true"] {
    border: none;
    margin-top: 20px;
    padding: 10px 2px 6px 2px;
    font-size: 12px;
    font-weight: 500;
}
OptionsDialog QGroupBox[modernNestedGroup="true"]::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    margin: 0px;
    padding: 0px 4px;
    color: @TEXT2@;
    font-size: 12px;
    font-weight: 500;
    background-color: transparent;
}
QFrame#modernSettingsTopBar {
    background-color: @PLANE2@;
    border-bottom: 1px solid @BORDER@;
}
QFrame#modernSettingsSubBar {
    background-color: @PLANE1@;
    border-bottom: 1px solid @BORDER@;
}
QPushButton[modernSubTab="true"],
QPushButton[modernSubTab="true"]:default {
    background-color: transparent;
    color: @TEXT2@;
    border: none;
    border-radius: 6px;
    padding: 4px 10px;
    font-size: 12px;
    font-weight: 500;
}
QPushButton[modernSubTab="true"]:hover,
QPushButton[modernSubTab="true"]:default:hover {
    background-color: @ROW_HOVER@;
    color: @TEXT1@;
}
QPushButton[modernSubTab="true"][modernSubTabActive="true"],
QPushButton[modernSubTab="true"][modernSubTabActive="true"]:default {
    background-color: @PLANE3@;
    color: @TEXT1@;
    border: none;
}
QFrame#modernAddSummaryCard {
    background-color: @PLANE2@;
    border: 1px solid @BORDER@;
    border-radius: 6px;
}
QToolButton[modernCollapsibleHeader="true"] {
    background-color: transparent;
    color: @TEXT2@;
    border: none;
    border-top: 1px solid @BORDER@;
    border-radius: 0px;
    padding: 7px 2px;
    font-size: 12px;
    font-weight: 500;
}
QToolButton[modernCollapsibleHeader="true"]:hover {
    background-color: transparent;
    color: @TEXT1@;
}
QPushButton#modernGhostBtn {
    background-color: transparent;
    border: 1px solid transparent;
    color: @TEXT2@;
    padding: 4px 8px;
}
QPushButton#modernGhostBtn:hover {
    background-color: @PLANE3@;
    color: @TEXT1@;
}
QPushButton[modernDangerBtn="true"] {
    background-color: @DANGER@;
    color: @ACCENT_FG@;
    border-color: @DANGER@;
}
QPushButton[modernDangerBtn="true"]:hover {
    background-color: @DANGER@;
    border-color: @DANGER@;
}
QFrame#modernInspectorMetrics {
    background-color: transparent;
    border: none;
    border-top: 1px solid @BORDER@;
    border-bottom: 1px solid @BORDER@;
}
QLabel[modernMetricValue="true"] {
    color: @TEXT1@;
    font-size: 14px;
    font-weight: 600;
}
QLabel[modernMetricAccent="true"] {
    color: @ACCENT@;
    font-size: 14px;
    font-weight: 600;
}
QLabel[modernMetricOk="true"] {
    color: @OK@;
    font-size: 14px;
    font-weight: 600;
}
QLabel[modernMetricSub="true"] {
    color: @TEXT2@;
    font-size: 11px;
}

QTabWidget::pane {
    border: 1px solid @BORDER@;
    background-color: @PLANE2@;
    border-radius: 6px;
}
ExecutionLogWidget QTabWidget::pane {
    border: none;
    border-top: 1px solid @BORDER@;
    border-radius: 0px;
}
QTabBar::tab {
    background: transparent;
    color: @TEXT2@;
    padding: 7px 12px;
    border-bottom: 2px solid transparent;
    font-weight: 500;
}
QTabBar::tab:hover {
    color: @TEXT1@;
}
QTabBar::tab:selected {
    color: @TEXT1@;
    border-bottom: 2px solid @ACCENT@;
    font-weight: 500;
}

/* Status Bar (Plane 0) */
QStatusBar, StatusBar {
    background-color: @PLANE0@;
    color: @TEXT_META@;
    border-top: 1px solid @BORDER@;
    min-height: 30px;
    padding: 0px 8px;
    font-size: 12px;
}
QStatusBar::item {
    border: none;
}
QStatusBar QLabel {
    color: @TEXT_META@;
    padding: 0px 4px;
    margin: 0px;
    font-size: 12px;
}
QStatusBar QPushButton {
    background: transparent;
    border: none;
    color: @TEXT_META@;
    padding: 0px 6px;
    margin: 0px;
    min-height: 22px;
    max-height: 24px;
    font-size: 12px;
}
QStatusBar QPushButton:hover {
    background-color: @PLANE3@;
    color: @TEXT1@;
}

/* AdvancedSettings Table Rows & Cell Inputs */
AdvancedSettings::item {
    padding: 4px 8px;
    border-bottom: 1px solid @BORDER@;
}
AdvancedSettings QComboBox,
AdvancedSettings QSpinBox,
AdvancedSettings QDoubleSpinBox,
AdvancedSettings QLineEdit {
    padding: 2px 8px;
    min-height: 24px;
}

/* Slim Scrollbars */
QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 2px 0;
}
QScrollBar::handle:vertical {
    background-color: @TEXT_DIM@;
    border-radius: 4px;
    min-height: 28px;
}
QScrollBar::handle:vertical:hover {
    background-color: @TEXT2@;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: none;
    height: 0px;
}
QScrollBar:horizontal {
    background: transparent;
    height: 8px;
    margin: 0 2px;
}
QScrollBar::handle:horizontal {
    background-color: @TEXT_DIM@;
    border-radius: 4px;
    min-width: 28px;
}
QScrollBar::handle:horizontal:hover {
    background-color: @TEXT2@;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: none;
    width: 0px;
}

/* Command Palette Dialog */
QDialog#commandPaletteDialog {
    background-color: @PLANE1@;
    border: 1px solid @BORDER_STRONG@;
    border-radius: 10px;
}
QLineEdit#commandPaletteInput {
    background-color: @PLANE1@;
    border: none;
    border-bottom: 1px solid @BORDER@;
    border-radius: 0px;
    padding: 12px 14px;
    font-size: 14px;
}
QListWidget#commandPaletteList {
    background-color: @PLANE1@;
    border: none;
    padding: 6px;
    outline: none;
}
QListWidget#commandPaletteList::item {
    padding: 7px 10px;
    border-radius: 6px;
    color: @TEXT1@;
}
QListWidget#commandPaletteList::item:selected {
    background-color: @SEL@;
    color: @TEXT1@;
}
)");

        qss.replace(u"@PLANE0@"_s, s.plane0.name());
        qss.replace(u"@PLANE1@"_s, s.plane1.name());
        qss.replace(u"@PLANE2@"_s, s.plane2.name());
        qss.replace(u"@PLANE3@"_s, s.plane3.name());
        qss.replace(u"@PLANE3_HOVER@"_s, s.plane3Hover.name());
        qss.replace(u"@DANGER@"_s, s.danger.name());
        qss.replace(u"@OK@"_s, s.ok.name());
        qss.replace(u"@ROW_HOVER@"_s, s.rowHover.name());
        qss.replace(u"@SEL@"_s, s.selected.name());
        qss.replace(u"@TRACK@"_s, s.track.name());
        qss.replace(u"@BORDER@"_s, rgbaString(s.border));
        qss.replace(u"@BORDER_STRONG@"_s, rgbaString(s.borderStrong));
        qss.replace(u"@CHECK_BORDER@"_s, dark ? u"#525666"_s : u"#9CA3AF"_s);
        qss.replace(u"@TEXT1@"_s, s.textPrimary.name());
        qss.replace(u"@TEXT2@"_s, s.textSecondary.name());
        qss.replace(u"@TEXT_META@"_s, s.textMeta.name());
        qss.replace(u"@TEXT_DIM@"_s, s.textDim.name());
        qss.replace(u"@ACCENT@"_s, accent.base.name());
        qss.replace(u"@ACCENT_HOVER@"_s, accent.hover.name());
        qss.replace(u"@ACCENT_FG@"_s, accent.foreground.name());
        qss.replace(u"@ROW_PAD@"_s, QString::number(rowPadV));

        if (QGuiApplication::layoutDirection() == Qt::RightToLeft)
        {
            qss += QStringLiteral(R"(
QGroupBox::title,
QGroupBox#modernInlineCheckGroup::title,
QGroupBox[modernNestedGroup="true"]::title,
OptionsDialog QGroupBox::title,
OptionsDialog QGroupBox[modernNestedGroup="true"]::title {
    subcontrol-origin: margin;
    subcontrol-position: top right;
}
QGroupBox::indicator {
    subcontrol-origin: margin;
    subcontrol-position: top right;
}
QGroupBox[rtlHideTitle="true"]::title {
    color: transparent;
    background-color: transparent;
}
QGroupBox[rtlHideTitle="true"]::indicator,
QGroupBox[rtlHideTitle="true"]::indicator:checked,
QGroupBox[rtlHideTitle="true"]::indicator:unchecked,
QGroupBox[rtlHideTitle="true"]::indicator:hover {
    background-color: transparent;
    border-color: transparent;
    image: none;
}
QSpinBox::up-button, QDoubleSpinBox::up-button, QTimeEdit::up-button, QDateTimeEdit::up-button {
    subcontrol-origin: border;
    subcontrol-position: top left;
}
QSpinBox::down-button, QDoubleSpinBox::down-button, QTimeEdit::down-button, QDateTimeEdit::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom left;
}
QComboBox::drop-down {
    subcontrol-origin: padding;
    subcontrol-position: center left;
}
)");
        }

        return qss;
    }

    QIcon tintedIcon(const QString &name, const QColor &color, const int sizePx, const bool mirrorHorizontally)
    {
        static QHash<QString, QIcon> cache;
        const QString cacheKey = u"%1|%2|%3|%4"_s.arg(
            name,
            QString::number(color.rgba(), 16),
            QString::number(sizePx),
            mirrorHorizontally ? u"1"_s : u"0"_s);
        if (const auto it = cache.constFind(cacheKey); it != cache.cend())
            return *it;

        QFile file {u":/icons/modern/%1.svg"_s.arg(name)};
        if (!file.open(QIODevice::ReadOnly))
            return {};

        QByteArray svg = file.readAll();
        svg.replace("currentColor", color.name(QColor::HexRgb).toUtf8());

        const QPixmap pixmap = renderSvgBytes(svg, sizePx, mirrorHorizontally);
        if (pixmap.isNull())
            return {};

        if (cache.size() >= 128)
            cache.clear();

        QIcon icon(pixmap);
        cache.insert(cacheKey, icon);
        return icon;
    }

    QIcon brandMarkIcon(const AccentSpec &accent, const bool dark, const int sizePx)
    {
        static QHash<QString, QIcon> cache;
        const QString cacheKey = u"%1|%2|%3"_s.arg(accent.id, dark ? u"1"_s : u"0"_s, QString::number(sizePx));
        if (const auto it = cache.constFind(cacheKey); it != cache.cend())
            return *it;

        const QString arrowColor = dark ? u"#F4F4F5"_s : u"#111827"_s;
        const QString svg = u"<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\">"
            "<circle cx=\"11.5\" cy=\"11.5\" r=\"6.5\" fill=\"none\" stroke=\"%1\" stroke-width=\"2.4\"/>"
            "<path d=\"M15.8 15.8 20 20\" stroke=\"%1\" stroke-width=\"2.4\" stroke-linecap=\"round\"/>"
            "<path d=\"M11.5 8.2v6.2M8.8 12.1l2.7 2.7 2.7-2.7\" fill=\"none\" stroke=\"%2\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>"
            "</svg>"_s.arg(accent.base.name(), arrowColor);

        const QPixmap pixmap = renderSvgBytes(svg.toUtf8(), sizePx, false);
        if (pixmap.isNull())
            return {};

        if (cache.size() >= 32)
            cache.clear();

        QIcon icon(pixmap);
        cache.insert(cacheKey, icon);
        return icon;
    }

    void applyWindowTitleBarTheme([[maybe_unused]] QWidget *window, [[maybe_unused]] const bool dark)
    {
#ifdef Q_OS_WIN
        if (!window || !window->windowHandle())
            return;
        const HWND hwnd = reinterpret_cast<HWND>(window->winId());
        if (!hwnd)
            return;
        const BOOL useDark = dark ? TRUE : FALSE;
        // DWMWA_USE_IMMERSIVE_DARK_MODE = 20 (Win10 20H1+/Win11), fallback 19 (older Win10)
        if (FAILED(::DwmSetWindowAttribute(hwnd, 20, &useDark, sizeof(useDark))))
            ::DwmSetWindowAttribute(hwnd, 19, &useDark, sizeof(useDark));

        const SurfaceTokens s = surfaceTokens(dark);
        const COLORREF captionColor = RGB(s.plane0.red(), s.plane0.green(), s.plane0.blue());
        const COLORREF textColor = RGB(s.textPrimary.red(), s.textPrimary.green(), s.textPrimary.blue());
        // DWMWA_CAPTION_COLOR = 35, DWMWA_TEXT_COLOR = 36 (Win11)
        ::DwmSetWindowAttribute(hwnd, 35, &captionColor, sizeof(captionColor));
        ::DwmSetWindowAttribute(hwnd, 36, &textColor, sizeof(textColor));

        // Mirror titlebar text reading order & alignment in RTL without flipping client DC coordinates
        const bool isRtl = (window->layoutDirection() == Qt::RightToLeft);
        const LONG_PTR exStyle = ::GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        const LONG_PTR rtlFlags = WS_EX_RTLREADING | WS_EX_RIGHT;
        const LONG_PTR newExStyle = isRtl ? (exStyle | rtlFlags) : (exStyle & ~rtlFlags);
        if (newExStyle != exStyle)
        {
            ::SetWindowLongPtrW(hwnd, GWL_EXSTYLE, newExStyle);
            ::SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
#endif
    }

    void installRtlGroupBoxFix(QWidget *root)
    {
        if (!root)
            return;

        // Styled group titles and indicators are painted after sibling widgets, so a
        // header overlay draws the RTL title beside the checkbox.
        class RtlGroupBoxHeader final : public QWidget
        {
        public:
            explicit RtlGroupBoxHeader(QGroupBox *box)
                : QWidget(box->parentWidget() ? box->parentWidget() : box)
                , m_box {box}
            {
                setObjectName(u"rtlGroupBoxHeader"_s);
                setLayoutDirection(Qt::LeftToRight);
                setMouseTracking(true);
                setFocusPolicy(Qt::NoFocus);
                m_box->installEventFilter(this);
                connect(m_box, &QGroupBox::toggled, this, qOverload<>(&QWidget::update));
                syncGeometry();
            }

        protected:
            bool eventFilter(QObject *watched, QEvent *event) override
            {
                if (watched != m_box)
                    return false;

                switch (event->type())
                {
                case QEvent::Resize:
                case QEvent::Move:
                case QEvent::Show:
                case QEvent::Hide:
                case QEvent::FontChange:
                case QEvent::StyleChange:
                case QEvent::LayoutDirectionChange:
                    syncGeometry();
                    break;
                case QEvent::EnabledChange:
                    setEnabled(m_box->isEnabled());
                    update();
                    break;
                default:
                    break;
                }

                // Unchecked group boxes disable their children. Keep the header clickable.
                if (!isEnabled() && m_box->isEnabled())
                    setEnabled(true);

                return false;
            }

            void paintEvent(QPaintEvent *) override
            {
                QPainter p(this);
                p.setRenderHint(QPainter::Antialiasing, true);

                const QPalette &pal = m_box->palette();
                const bool dark = (pal.color(QPalette::Window).lightness() < 128);
                const SurfaceTokens s = surfaceTokens(dark);
                p.fillRect(rect(), pal.color(QPalette::Window));

                const bool isNested = m_box->property("modernNestedGroup").toBool()
                    || (m_box->objectName() == u"modernInlineCheckGroup"_s);
                const bool checkable = m_box->isCheckable();
                const int indicatorSize = 15;
                const int indicatorX = checkable ? (width() - indicatorSize - 2) : (width() - 2);
                const int indicatorY = (height() - indicatorSize) / 2;
                const QRect indicatorRect(indicatorX, indicatorY, indicatorSize, indicatorSize);

                const bool checked = m_box->isChecked();
                const bool enabled = m_box->isEnabled();
                if (checkable)
                {
                    const bool hovered = m_hovered && enabled;
                    const QColor accentColor = pal.color(QPalette::Highlight);
                    const QColor accentFg = pal.color(QPalette::HighlightedText);
                    const QColor bg = !enabled ? s.plane1 : (checked ? accentColor : s.plane0);
                    const QColor bd = !enabled ? s.border
                        : ((checked || hovered) ? accentColor : (dark ? QColor(0x52, 0x56, 0x66) : QColor(0x9C, 0xA3, 0xAF)));
                    p.setPen(QPen(bd, 1.0));
                    p.setBrush(bg);
                    p.drawRoundedRect(QRectF(indicatorRect).adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);

                    if (checked)
                    {
                        const QIcon checkIcon = tintedIcon(u"check"_s, enabled ? accentFg : s.textDim, 11);
                        checkIcon.paint(&p, indicatorRect.adjusted(2, 2, -2, -2), Qt::AlignCenter);
                    }
                }

                QFont f = m_box->font();
                f.setWeight(isNested ? QFont::Medium : QFont::DemiBold);
                p.setFont(f);
                p.setPen(enabled ? (isNested ? s.textSecondary : s.textPrimary) : s.textDim);
                const QString savedTitle = m_box->property("_rtlSavedTitle").toString();
                const QString title = savedTitle.isEmpty() ? m_box->title() : savedTitle;
                const int textW = QFontMetrics(f).horizontalAdvance(QString(title).remove(u'&'));
                const int textRight = checkable ? (indicatorX - 8) : (width() - 4);
                const int textX = std::max(2, textRight - textW);
                const QRect textRect(textX, 0, std::max(0, textRight - textX), height());
                p.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter | Qt::TextHideMnemonic | Qt::TextSingleLine, title);
            }

            void enterEvent(QEnterEvent *) override
            {
                m_hovered = true;
                update();
            }

            void leaveEvent(QEvent *) override
            {
                m_hovered = false;
                update();
            }

            void mousePressEvent(QMouseEvent *event) override
            {
                if (event->button() == Qt::LeftButton)
                {
                    event->accept();
                }
                else
                {
                    QWidget::mousePressEvent(event);
                }
            }

            void mouseReleaseEvent(QMouseEvent *event) override
            {
                if ((event->button() == Qt::LeftButton) && rect().contains(event->pos())
                    && m_box->isEnabled() && m_box->isCheckable())
                {
                    m_box->setChecked(!m_box->isChecked());
                }
                update();
            }

        private:
            void syncGeometry()
            {
                const bool rtl = (m_box->layoutDirection() == Qt::RightToLeft)
                    || (QGuiApplication::layoutDirection() == Qt::RightToLeft);
                const int headerH = std::max(22, m_box->fontMetrics().height() + 6);
                QWidget *host = parentWidget();
                const QPoint topLeft = (host && (host != m_box)) ? m_box->mapTo(host, QPoint(0, 0)) : QPoint(0, 0);
                setGeometry(QRect(topLeft, QSize(m_box->width(), headerH)));
                setVisible(rtl && m_box->isVisible());
                setEnabled(m_box->isEnabled());
                setAttribute(Qt::WA_TransparentForMouseEvents, !m_box->isCheckable());
                // Styled titles are painted after sibling widgets. Keep the text in
                // a property, clear the painted title, and draw it on this overlay.
                if (rtl)
                {
                    if (!m_box->title().isEmpty())
                    {
                        m_box->setProperty("_rtlSavedTitle", m_box->title());
                        m_box->setAccessibleName(QString(m_box->title()).remove(u'&'));
                        m_box->setTitle(QString());
                    }
                    if (m_box->isCheckable() && !m_box->property("rtlHideTitle").toBool())
                    {
                        m_box->setProperty("rtlHideTitle", true);
                        m_box->style()->unpolish(m_box);
                        m_box->style()->polish(m_box);
                    }
                }
                else
                {
                    if (const QString saved = m_box->property("_rtlSavedTitle").toString(); !saved.isEmpty())
                    {
                        m_box->setTitle(saved);
                        m_box->setProperty("_rtlSavedTitle", QString());
                    }
                    if (m_box->property("rtlHideTitle").toBool())
                    {
                        m_box->setProperty("rtlHideTitle", false);
                        m_box->style()->unpolish(m_box);
                        m_box->style()->polish(m_box);
                    }
                }
                raise();
            }

            QGroupBox *m_box = nullptr;
            bool m_hovered = false;
        };

        for (QGroupBox *box : root->findChildren<QGroupBox *>())
        {
            const QString title = box->title().isEmpty()
                ? box->property("_rtlSavedTitle").toString()
                : box->title();
            if (title.isEmpty() || box->property("_rtlHeaderInstalled").toBool())
                continue;
            box->setProperty("_rtlHeaderInstalled", true);
            new RtlGroupBoxHeader(box);
        }
    }
}
