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

#pragma once

#include <QColor>
#include <QIcon>
#include <QList>
#include <QPalette>
#include <QString>

class QWidget;

namespace ModernTheme
{
    struct AccentSpec
    {
        QString id;
        QString name;
        QColor base;
        QColor hover;
        QColor foreground;
    };

    struct SurfaceTokens
    {
        QColor plane0;
        QColor plane1;
        QColor plane1Foot;
        QColor plane2;
        QColor plane3;
        QColor plane3Hover;
        QColor rowHover;
        QColor selected;
        QColor track;
        QColor border;
        QColor borderStrong;
        QColor textPrimary;
        QColor textSecondary;
        QColor textMeta;
        QColor textDim;
        QColor barSeed;
        QColor barIdle;
        QColor ok;
        QColor warn;
        QColor danger;
    };

    QList<AccentSpec> accents();
    AccentSpec accentById(const QString &id);
    SurfaceTokens surfaceTokens(bool dark);

    QPalette buildPalette(bool dark, const AccentSpec &accent);
    QString buildStyleSheet(bool dark, const AccentSpec &accent, bool compactRows = false);

    QIcon tintedIcon(const QString &name, const QColor &color, int sizePx = 16, bool mirrorHorizontally = false);
    QIcon brandMarkIcon(const AccentSpec &accent, bool dark, int sizePx = 20);

    void applyWindowTitleBarTheme(QWidget *window, bool dark);
    void installRtlGroupBoxFix(QWidget *root);
}
