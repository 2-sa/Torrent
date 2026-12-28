/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2019, 2021  Prince Gupta <jagannatharjun11@gmail.com>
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
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301,
 * USA.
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

#include "uithememanager.h"

#include <QApplication>
#include <QEvent>
#include <QPalette>
#include <QPixmapCache>
#include <QResource>
#include <QStyle>
#include <QStyleHints>
#include <QWidget>

#include "base/logger.h"
#include "base/path.h"
#include "base/profile.h"
#include "base/preferences.h"
#include "moderntheme.h"
#include "uithemecommon.h"

#ifdef Q_OS_WIN
#include "base/utils/reg.h"
#endif

using namespace Qt::Literals::StringLiterals;

namespace
{
    bool isDarkTheme()
    {
        const QPalette palette = qApp->palette();
        const QColor &color = palette.color(QPalette::Active, QPalette::Base);
        return (color.lightness() < 127);
    }

    Path resolveThemePath(const Path &themePath)
    {
        return (themePath.isAbsolute() ? themePath : (Profile::instance()->location(SpecialFolder::Config) / themePath));
    }
}

UIThemeManager *UIThemeManager::m_instance = nullptr;

void UIThemeManager::freeInstance()
{
    delete m_instance;
    m_instance = nullptr;
}

void UIThemeManager::initInstance()
{
    if (!m_instance)
        m_instance = new UIThemeManager;
}

UIThemeManager::UIThemeManager()
    : m_useCustomTheme {Preferences::instance()->useCustomUITheme()}
    , m_colorSchemeSetting {u"Appearance/ColorScheme"_s}
    , m_trayIconStyleSetting {u"Appearance/TrayIconStyle"_s}
    , m_modernThemeEnabledSetting {u"Appearance/ModernThemeEnabled"_s}
    , m_modernAccentSetting {u"Appearance/ModernAccent"_s}
    , m_compactRowDensitySetting {u"Appearance/CompactRowDensity"_s}
    , m_modernThemeEnabled {m_modernThemeEnabledSetting.get(true)}
    , m_modernDarkMode {colorScheme() != ColorScheme::Light}
    , m_modernAccentId {m_modernAccentSetting.get(u"blurple"_s)}
    , m_compactRowDensity {m_compactRowDensitySetting.get(false)}
#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS))
    , m_useSystemIcons {Preferences::instance()->useSystemIcons()}
#endif
{
#ifdef Q_OS_WIN
    updateSystemColorMode();
#endif

    if (const QString styleName = Preferences::instance()->getStyle(); styleName.compare(u"system", Qt::CaseInsensitive) != 0)
    {
        if (!QApplication::setStyle(styleName))
            LogMsg(tr("Set app style failed. Unknown style: \"%1\"").arg(styleName), Log::WARNING);
    }
    else if (isModernThemeActive())
    {
        QApplication::setStyle(u"Fusion"_s);
    }

    applyColorScheme();

    connect(QApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &UIThemeManager::onColorSchemeChanged);

    if (m_useCustomTheme)
    {
        const Path themePath = resolveThemePath(Preferences::instance()->customUIThemePath());

        if (themePath.hasExtension(u".qbtheme"_s))
        {
            if (QResource::registerResource(themePath.data(), u"/uitheme"_s))
                m_themeSource = std::make_unique<QRCThemeSource>();
            else
                LogMsg(tr("Failed to load UI theme from file: \"%1\"").arg(themePath.toString()), Log::WARNING);
        }
        else if (themePath.filename() == CONFIG_FILE_NAME)
        {
            m_themeSource = std::make_unique<FolderThemeSource>(themePath.parentPath());
        }
    }

    if (!m_themeSource)
        m_themeSource = std::make_unique<DefaultThemeSource>();

    if (m_useCustomTheme)
    {
        applyPalette();
        applyStyleSheet();
    }
    else if (isModernThemeActive())
    {
        applyModernTheme();
    }

#ifdef Q_OS_WIN
    qApp->installEventFilter(this);
#endif
}

bool UIThemeManager::eventFilter(QObject *watched, QEvent *event)
{
    const QEvent::Type type = event->type();
    if ((type == QEvent::Show) || (type == QEvent::WinIdChange))
    {
        if (isModernThemeActive())
        {
            if (auto *widget = qobject_cast<QWidget *>(watched); widget && widget->isWindow())
            {
                const Qt::WindowType wt = widget->windowType();
                if ((wt == Qt::Window) || (wt == Qt::Dialog) || (wt == Qt::Tool))
                    ModernTheme::applyWindowTitleBarTheme(widget, m_modernDarkMode);
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

UIThemeManager *UIThemeManager::instance()
{
    return m_instance;
}

ColorScheme UIThemeManager::colorScheme() const
{
    return m_colorSchemeSetting.get(ColorScheme::System);
}

void UIThemeManager::setColorScheme(const ColorScheme value)
{
    if (value == colorScheme())
        return;

    m_colorSchemeSetting = value;
    m_modernDarkMode = (value != ColorScheme::Light);
}

void UIThemeManager::applyColorScheme() const
{
    if (isModernThemeActive())
    {
        qApp->styleHints()->setColorScheme(m_modernDarkMode ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
        return;
    }

    switch (colorScheme())
    {
    case ColorScheme::System:
    default:
        qApp->styleHints()->unsetColorScheme();
        break;
    case ColorScheme::Light:
        qApp->styleHints()->setColorScheme(Qt::ColorScheme::Light);
        break;
    case ColorScheme::Dark:
        qApp->styleHints()->setColorScheme(Qt::ColorScheme::Dark);
        break;
    }
}

TrayIconStyle UIThemeManager::trayIconStyle() const
{
    return m_trayIconStyleSetting.get(TrayIconStyle::Normal);
}

void UIThemeManager::setTrayIconStyle(const TrayIconStyle value)
{
    if (value == trayIconStyle())
        return;

    m_trayIconStyleSetting = value;
}

bool UIThemeManager::isModernThemeEnabled() const
{
    return m_modernThemeEnabled;
}

void UIThemeManager::setModernThemeEnabled(const bool value)
{
    if (value == m_modernThemeEnabled)
        return;

    m_modernThemeEnabled = value;
    m_modernThemeEnabledSetting = value;
}

bool UIThemeManager::isModernThemeActive() const
{
    return (!m_useCustomTheme && m_modernThemeEnabled);
}

bool UIThemeManager::isModernDarkMode() const
{
    return m_modernDarkMode;
}

QString UIThemeManager::modernAccentId() const
{
    return m_modernAccentId;
}

void UIThemeManager::setModernAccentId(const QString &value)
{
    if (value == m_modernAccentId)
        return;

    m_modernAccentId = value;
    m_modernAccentSetting = value;
}

bool UIThemeManager::isCompactRowDensity() const
{
    return m_compactRowDensity;
}

void UIThemeManager::setCompactRowDensity(const bool value)
{
    if (value == m_compactRowDensity)
        return;

    m_compactRowDensity = value;
    m_compactRowDensitySetting = value;
}

void UIThemeManager::applyModernTheme()
{
    const bool dark = isModernDarkMode();
    const ModernTheme::AccentSpec accent = ModernTheme::accentById(modernAccentId());

    qApp->setPalette(ModernTheme::buildPalette(dark, accent));
    qApp->setStyleSheet(ModernTheme::buildStyleSheet(dark, accent, isCompactRowDensity()));

    for (QWidget *topLevel : QApplication::topLevelWidgets())
        ModernTheme::applyWindowTitleBarTheme(topLevel, dark);
}

void UIThemeManager::reapplyModernTheme()
{
    if (m_useCustomTheme)
        return;

    if (isModernThemeActive())
    {
        if (Preferences::instance()->getStyle().compare(u"system", Qt::CaseInsensitive) == 0)
            QApplication::setStyle(u"Fusion"_s);
        applyColorScheme();
        applyModernTheme();
    }
    else
    {
        applyColorScheme();
        qApp->setStyleSheet({});
        qApp->setPalette(QApplication::style()->standardPalette());
    }

    emit themeChanged();
}

void UIThemeManager::applyStyleSheet() const
{
    qApp->setStyleSheet(QString::fromUtf8(m_themeSource->readStyleSheet()));
}

void UIThemeManager::onColorSchemeChanged()
{
    if (isModernThemeActive())
        applyModernTheme();

    emit themeChanged();

    // workaround to refresh styled controls once color scheme is changed
    if (!isModernThemeActive())
        QApplication::setStyle(QApplication::style()->name());
}

QIcon UIThemeManager::getIcon(const QString &iconId, [[maybe_unused]] const QString &fallback, const ColorMode colorMode) const
{
    auto &icons = (colorMode == ColorMode::Dark) ? m_darkModeIcons : m_icons;

    const auto iter = icons.find(iconId);
    if (iter != icons.end())
        return *iter;

#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS))
    // Don't cache system icons because users might change them at run time
    if (m_useSystemIcons)
    {
        auto icon = QIcon::fromTheme(iconId);
        if (icon.isNull() || icon.availableSizes().isEmpty())
            icon = QIcon::fromTheme(fallback, QIcon(m_themeSource->getIconPath(iconId, colorMode).data()));
        return icon;
    }
#endif

    const QIcon icon {m_themeSource->getIconPath(iconId, colorMode).data()};
    icons[iconId] = icon;
    return icon;
}

QIcon UIThemeManager::getIcon(const QString &iconId, const QString &fallback) const
{
    const bool dark = isModernThemeActive() ? isModernDarkMode() : isDarkTheme();
    const auto colorMode = dark ? ColorMode::Dark : ColorMode::Light;
    return getIcon(iconId, fallback, colorMode);
}

QIcon UIThemeManager::getSystrayIcon() const
{
#ifdef Q_OS_WIN
    const auto colorMode = m_systemColorMode;
#else
    const auto colorMode = (qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark)
            ? ColorMode::Dark : ColorMode::Light;
#endif
    const QString fallback = (colorMode == ColorMode::Light)
            ? u"qbittorrent-tray-light"_s : u"qbittorrent-tray-dark"_s;

    switch (trayIconStyle())
    {
    case TrayIconStyle::Normal:
        return getIcon(u"qbittorrent-tray"_s, {}, colorMode);

    case TrayIconStyle::Monochrome:
        return getIcon(u"qbittorrent-tray-mono"_s, fallback, colorMode);
    }

    Q_UNREACHABLE_RETURN({});
}

QIcon UIThemeManager::getFlagIcon(const QString &countryIsoCode) const
{
    if (countryIsoCode.isEmpty())
        return {};

    const QString key = countryIsoCode.toLower();
    const auto iter = m_flags.constFind(key);
    if (iter != m_flags.cend())
        return *iter;

    const QIcon icon {u":/icons/flags/" + key + u".svg"};
    m_flags[key] = icon;
    return icon;
}

QPixmap UIThemeManager::getScaledPixmap(const QString &iconId, const int height) const
{
    // (workaround) svg images require the use of `QIcon()` to load and scale losslessly,
    // otherwise other image classes will convert it to pixmap first and follow-up scaling will become lossy.

    Q_ASSERT(height > 0);

    const QString cacheKey = iconId + u'@' + QString::number(height);

    QPixmap pixmap;
    if (!QPixmapCache::find(cacheKey, &pixmap))
    {
        pixmap = getIcon(iconId).pixmap(height);
        QPixmapCache::insert(cacheKey, pixmap);
    }

    return pixmap;
}

QColor UIThemeManager::getColor(const QString &id) const
{
    if (isModernThemeActive())
    {
        const bool dark = isModernDarkMode();
        const ModernTheme::SurfaceTokens s = ModernTheme::surfaceTokens(dark);
        const ModernTheme::AccentSpec accent = ModernTheme::accentById(modernAccentId());

        if (id == u"Log.TimeStamp"_s)
            return s.textMeta;
        if (id == u"Log.Normal"_s)
            return s.textPrimary;
        if (id == u"Log.Info"_s)
            return dark ? QColor(0x7A, 0xA2, 0xF7) : QColor(0x25, 0x63, 0xEB);
        if (id == u"Log.Warning"_s)
            return s.warn;
        if ((id == u"Log.Critical"_s) || (id == u"Log.BannedPeer"_s))
            return s.danger;
        if (id == u"PiecesBar.MissingPiece"_s)
            return s.track;
        if (id == u"PiecesBar.Border"_s)
            return s.borderStrong;
        if (id == u"PiecesBar.Piece"_s)
            return accent.base;
        if (id == u"PiecesBar.PartialPiece"_s)
            return s.ok;

        return m_themeSource->getColor(id, (dark ? ColorMode::Dark : ColorMode::Light));
    }

    const QColor color = m_themeSource->getColor(id, (isDarkTheme() ? ColorMode::Dark : ColorMode::Light));
    return color;
}

#ifdef Q_OS_WIN
void UIThemeManager::updateSystemColorMode()
{
    const HKEY hkRoot = HKEY_CURRENT_USER;
    const REGSAM samDesired = KEY_READ;

    HKEY hkPersonalize = nullptr;
    const LSTATUS status = ::RegOpenKeyExW(hkRoot, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, samDesired, &hkPersonalize);
    if (status != ERROR_SUCCESS)
        return;

    [[maybe_unused]] const auto hkPersonalizeGuard = qScopeGuard([&hkPersonalize] { ::RegCloseKey(hkPersonalize); });

    const ulong val = Utils::Reg::getULongValue(hkPersonalize, u"SystemUsesLightTheme"_s);
    const auto systemUsesLightTheme = static_cast<bool>(val);
    const auto systemColorMode = systemUsesLightTheme ? ColorMode::Light : ColorMode::Dark;
    if (systemColorMode != m_systemColorMode)
    {
        m_systemColorMode = systemColorMode;
        onColorSchemeChanged();
    }
}
#endif

void UIThemeManager::applyPalette() const
{
    struct ColorDescriptor
    {
        QString id;
        QPalette::ColorRole colorRole;
        QPalette::ColorGroup colorGroup;
    };

    const ColorDescriptor paletteColorDescriptors[] =
    {
        {u"Palette.Window"_s, QPalette::Window, QPalette::Normal},
        {u"Palette.WindowText"_s, QPalette::WindowText, QPalette::Normal},
        {u"Palette.Base"_s, QPalette::Base, QPalette::Normal},
        {u"Palette.AlternateBase"_s, QPalette::AlternateBase, QPalette::Normal},
        {u"Palette.Text"_s, QPalette::Text, QPalette::Normal},
        {u"Palette.ToolTipBase"_s, QPalette::ToolTipBase, QPalette::All},
        {u"Palette.ToolTipText"_s, QPalette::ToolTipText, QPalette::All},
        {u"Palette.BrightText"_s, QPalette::BrightText, QPalette::Normal},
        {u"Palette.Highlight"_s, QPalette::Highlight, QPalette::Normal},
        {u"Palette.HighlightedText"_s, QPalette::HighlightedText, QPalette::Normal},
        {u"Palette.Button"_s, QPalette::Button, QPalette::Normal},
        {u"Palette.ButtonText"_s, QPalette::ButtonText, QPalette::Normal},
        {u"Palette.Link"_s, QPalette::Link, QPalette::Normal},
        {u"Palette.LinkVisited"_s, QPalette::LinkVisited, QPalette::Normal},
        {u"Palette.Light"_s, QPalette::Light, QPalette::Normal},
        {u"Palette.Midlight"_s, QPalette::Midlight, QPalette::Normal},
        {u"Palette.Mid"_s, QPalette::Mid, QPalette::Normal},
        {u"Palette.Dark"_s, QPalette::Dark, QPalette::Normal},
        {u"Palette.Shadow"_s, QPalette::Shadow, QPalette::Normal},
        {u"Palette.WindowTextDisabled"_s, QPalette::WindowText, QPalette::Disabled},
        {u"Palette.TextDisabled"_s, QPalette::Text, QPalette::Disabled},
        {u"Palette.ToolTipTextDisabled"_s, QPalette::ToolTipText, QPalette::Disabled},
        {u"Palette.BrightTextDisabled"_s, QPalette::BrightText, QPalette::Disabled},
        {u"Palette.HighlightedTextDisabled"_s, QPalette::HighlightedText, QPalette::Disabled},
        {u"Palette.ButtonTextDisabled"_s, QPalette::ButtonText, QPalette::Disabled}
    };

    QPalette palette = qApp->palette();
    for (const ColorDescriptor &colorDescriptor : paletteColorDescriptors)
    {
        // For backward compatibility, the palette color overrides are read from the section of the "light mode" colors
        const QColor newColor = m_themeSource->getColor(colorDescriptor.id, ColorMode::Light);
        if (newColor.isValid())
            palette.setColor(colorDescriptor.colorGroup, colorDescriptor.colorRole, newColor);
    }

    qApp->setPalette(palette);
}
