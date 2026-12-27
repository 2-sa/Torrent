/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2021  Mike Tzou (Chocobo1)
 * Copyright (C) 2010  Christophe Dumez <chris@qbittorrent.org>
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

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QUrl>

#include "base/utils/version.h"

namespace Net
{
    struct DownloadResult;
}

class ProgramUpdater final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ProgramUpdater)

public:
    using Version = Utils::Version<4, 3>;

    enum class ReleaseStage
    {
        Alpha = 0,
        Beta = 1,
        Preview = 2,
        RC = 3,
        Stable = 4
    };

    enum class TargetPlatform
    {
        Windows,
        MacOS,
        Other
    };

    struct ReleaseVersion
    {
        Version numeric;
        ReleaseStage stage = ReleaseStage::Stable;
        int stageNumber = 0;

        bool isValid() const { return numeric.isValid(); }
    };

    struct ReleaseInfo
    {
        ReleaseVersion version;
        QString tagName;
        QUrl downloadUrl;
        QUrl changelogUrl;

        bool isValid() const { return version.isValid() && !tagName.isEmpty(); }
    };

    using QObject::QObject;

    void checkForUpdates();
    Version getNewVersion() const;
    QString getNewVersionString() const;
    QUrl getDownloadUrl() const;
    QUrl getChangelogUrl() const;
    bool updateProgram() const;

    static ReleaseVersion parseReleaseTag(const QString &tag);
    static bool isReleaseMoreRecent(const ReleaseVersion &remote, const ReleaseVersion &current);
    static ReleaseInfo parseGitHubReleases(const QByteArray &jsonData, const ReleaseVersion &currentVersion, TargetPlatform platform);

signals:
    void updateCheckFinished();

private:
    void downloadFinished(const Net::DownloadResult &result);

    ReleaseInfo m_latestRelease;
};
