/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2025  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2020  Prince Gupta <jagannatharjun11@gmail.com>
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
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "progressbarpainter.h"

#include <algorithm>

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QStyleOptionProgressBar>
#include <QStyleOptionViewItem>

#if (defined(Q_OS_WIN) || defined(Q_OS_MACOS))
#include <QProxyStyle>
#endif

#include "base/global.h"
#include "gui/moderntheme.h"
#include "gui/uithememanager.h"

ProgressBarPainter::ProgressBarPainter(QObject *parent)
    : QObject(parent)
{
#if (defined(Q_OS_WIN) || defined(Q_OS_MACOS))
    auto *fusionStyle = new QProxyStyle(u"fusion"_s);
    fusionStyle->setParent(&m_dummyProgressBar);
    m_dummyProgressBar.setStyle(fusionStyle);
#endif

    applyUITheme();
    if (UIThemeManager *themeMgr = UIThemeManager::instance())
        connect(themeMgr, &UIThemeManager::themeChanged, this, &ProgressBarPainter::applyUITheme);
}

void ProgressBarPainter::paint(QPainter *painter, const QStyleOptionViewItem &option, const QString &text, const int progress, const QColor &color) const
{
    const UIThemeManager *themeMgr = UIThemeManager::instance();
    const bool useModern = !themeMgr || themeMgr->isModernThemeActive();

    if (useModern)
    {
        const bool dark = themeMgr ? themeMgr->isModernDarkMode() : true;
        const ModernTheme::SurfaceTokens surfaces = ModernTheme::surfaceTokens(dark);
        const ModernTheme::AccentSpec accent = ModernTheme::accentById(themeMgr ? themeMgr->modernAccentId() : u"blurple"_s);

        painter->save();
        const QStyle *style = option.widget ? option.widget->style() : QApplication::style();
        style->drawPrimitive(QStyle::PE_PanelItemViewItem, &option, painter, option.widget);

        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect cellRect = option.rect.adjusted(8, 0, -8, 0);
        const bool isRtl = (option.direction == Qt::RightToLeft);
        const int clampedProgress = std::clamp(progress, 0, 100);

        const QFontMetrics fm(option.font);
        const int textWidth = std::max(42, fm.horizontalAdvance(text) + 4);
        const int gap = 8;
        const int trackWidth = cellRect.width() - textWidth - gap;

        if (trackWidth >= 24)
        {
            const int barHeight = 5;
            const qreal radius = barHeight / 2.0;
            const int barY = cellRect.y() + (cellRect.height() - barHeight) / 2;

            const QRectF trackRect = isRtl
                ? QRectF(cellRect.left() + textWidth + gap, barY, trackWidth, barHeight)
                : QRectF(cellRect.left(), barY, trackWidth, barHeight);

            const QRect textRect = isRtl
                ? QRect(cellRect.left(), cellRect.y(), textWidth, cellRect.height())
                : QRect(cellRect.right() - textWidth + 1, cellRect.y(), textWidth, cellRect.height());

            // Track
            painter->setPen(Qt::NoPen);
            painter->setBrush(surfaces.track);
            painter->drawRoundedRect(trackRect, radius, radius);

            // Fill
            if (clampedProgress > 0)
            {
                const qreal fillWidth = std::max(static_cast<qreal>(barHeight), (trackWidth * clampedProgress) / 100.0);
                const QRectF fillRect = isRtl
                    ? QRectF(trackRect.right() - fillWidth, barY, fillWidth, barHeight)
                    : QRectF(trackRect.left(), barY, fillWidth, barHeight);

                const QColor fillColor = color.isValid()
                    ? color
                    : (option.state.testFlag(QStyle::State_Enabled) ? accent.base : surfaces.barIdle);

                painter->setBrush(fillColor);
                painter->drawRoundedRect(fillRect, radius, radius);
            }

            // Percentage text
            painter->setFont(option.font);
            painter->setPen((clampedProgress >= 100) ? surfaces.textMeta : surfaces.textSecondary);
            painter->drawText(textRect, Qt::AlignVCenter | (isRtl ? Qt::AlignLeft : Qt::AlignRight), text);
        }
        else
        {
            painter->setFont(option.font);
            painter->setPen(surfaces.textSecondary);
            painter->drawText(cellRect, Qt::AlignCenter, text);
        }

        painter->restore();
        return;
    }

    QStyleOptionProgressBar styleOption;
    styleOption.initFrom(&m_dummyProgressBar);
    // QStyleOptionProgressBar fields
    styleOption.maximum = 100;
    styleOption.minimum = 0;
    styleOption.progress = progress;
    styleOption.text = text;
    styleOption.textVisible = true;
    // QStyleOption fields
    styleOption.rect = option.rect.adjusted(0, 1, 0, -1);
    // Qt 6 requires QStyle::State_Horizontal to be set for correctly drawing horizontal progress bar
    styleOption.state = option.state | QStyle::State_Horizontal;

    const bool isEnabled = option.state.testFlag(QStyle::State_Enabled);
    styleOption.palette.setCurrentColorGroup(isEnabled ? QPalette::Active : QPalette::Disabled);

    if (color.isValid())
    {
        styleOption.palette.setColor(QPalette::Highlight, color);
    }
    else if (m_chunkColor.isValid())
    {
        styleOption.palette.setColor(QPalette::Highlight, m_chunkColor);
    }

    painter->save();
    const QStyle *style = m_dummyProgressBar.style();
    style->drawPrimitive(QStyle::PE_PanelItemViewItem, &option, painter, option.widget);
    style->drawControl(QStyle::CE_ProgressBar, &styleOption, painter, &m_dummyProgressBar);
    painter->restore();
}

void ProgressBarPainter::applyUITheme()
{
    if (const UIThemeManager *themeMgr = UIThemeManager::instance())
        m_chunkColor = themeMgr->getColor(u"ProgressBar"_s);
}
