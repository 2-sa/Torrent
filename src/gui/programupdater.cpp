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

#include "programupdater.h"

#include <QtSystemDetection>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>

#include "base/global.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/version.h"

namespace
{
    const QString GITHUB_RELEASES_API_URL = u"https://api.github.com/repos/2-sa/Torrent/releases?per_page=10"_s;
    const QString GITHUB_RELEASES_PAGE_URL = u"https://github.com/2-sa/Torrent/releases"_s;

    ProgramUpdater::TargetPlatform currentPlatform()
    {
#if defined(Q_OS_WIN)
        return ProgramUpdater::TargetPlatform::Windows;
#elif defined(Q_OS_MACOS)
        return ProgramUpdater::TargetPlatform::MacOS;
#else
        return ProgramUpdater::TargetPlatform::Other;
#endif
    }

    ProgramUpdater::ReleaseVersion currentBuildVersion()
    {
#ifdef QBT_FORK_RELEASE_TAG
        const ProgramUpdater::ReleaseVersion forkParsed = ProgramUpdater::parseReleaseTag(QStringLiteral(QBT_FORK_RELEASE_TAG));
        if (forkParsed.isValid())
            return forkParsed;
#endif
        const ProgramUpdater::ReleaseVersion parsed = ProgramUpdater::parseReleaseTag(QStringLiteral(QBT_VERSION));
        if (parsed.isValid())
            return parsed;

        return {ProgramUpdater::Version {QBT_VERSION_MAJOR, QBT_VERSION_MINOR, QBT_VERSION_BUGFIX, QBT_VERSION_BUILD}, ProgramUpdater::ReleaseStage::Stable, 0};
    }

    QUrl selectPlatformAssetUrl(const QJsonArray &assets, const ProgramUpdater::TargetPlatform platform)
    {
        if (platform == ProgramUpdater::TargetPlatform::Other)
            return {};

        const QString requiredSuffix = (platform == ProgramUpdater::TargetPlatform::Windows) ? u".exe"_s : u".dmg"_s;
        QUrl fallbackUrl;

        for (const QJsonValue &assetVal : assets)
        {
            const QJsonObject asset = assetVal.toObject();
            const QString name = asset.value(u"name"_s).toString();
            const QUrl url {asset.value(u"browser_download_url"_s).toString()};
            if (!url.isValid() || !name.endsWith(requiredSuffix, Qt::CaseInsensitive))
                continue;

            if (platform == ProgramUpdater::TargetPlatform::Windows)
            {
                if (name.contains(u"x64"_s, Qt::CaseInsensitive) && name.contains(u"setup"_s, Qt::CaseInsensitive))
                    return url;
            }

            if (!fallbackUrl.isValid())
                fallbackUrl = url;
        }

        return fallbackUrl;
    }
}

ProgramUpdater::ReleaseVersion ProgramUpdater::parseReleaseTag(const QString &tag)
{
    static const QRegularExpression tagRegex {
        u"^v?(\\d+\\.\\d+\\.\\d+(?:\\.\\d+)?)(?:[-._]?(.*))?$"_s,
        QRegularExpression::CaseInsensitiveOption
    };

    const QRegularExpressionMatch match = tagRegex.match(tag.trimmed());
    if (!match.hasMatch())
        return {};

    const Version numeric {match.captured(1)};
    if (!numeric.isValid())
        return {};

    const QString suffix = match.captured(2).trimmed();
    if (suffix.isEmpty())
        return {numeric, ReleaseStage::Stable, 0};

    static const QRegularExpression stageRegex {
        u"(alpha|beta|preview|rc)[^\\d]*(\\d*)"_s,
        QRegularExpression::CaseInsensitiveOption
    };
    const QRegularExpressionMatch stageMatch = stageRegex.match(suffix);
    if (!stageMatch.hasMatch())
        return {numeric, ReleaseStage::Stable, 0};

    const QString stageName = stageMatch.captured(1).toLower();
    ReleaseStage stage = ReleaseStage::Preview;
    if (stageName == u"alpha"_s)
        stage = ReleaseStage::Alpha;
    else if (stageName == u"beta"_s)
        stage = ReleaseStage::Beta;
    else if (stageName == u"preview"_s)
        stage = ReleaseStage::Preview;
    else if (stageName == u"rc"_s)
        stage = ReleaseStage::RC;

    bool ok = false;
    const int stageNum = stageMatch.captured(2).toInt(&ok);
    return {numeric, stage, ok ? stageNum : 0};
}

bool ProgramUpdater::isReleaseMoreRecent(const ReleaseVersion &remote, const ReleaseVersion &current)
{
    if (!remote.isValid())
        return false;
    if (!current.isValid())
        return true;

    if (remote.numeric != current.numeric)
        return (remote.numeric > current.numeric);

    if (remote.stage != current.stage)
        return (static_cast<int>(remote.stage) > static_cast<int>(current.stage));

    return (remote.stageNumber > current.stageNumber);
}

ProgramUpdater::ReleaseInfo ProgramUpdater::parseGitHubReleases(const QByteArray &jsonData, const ReleaseVersion &currentVersion, const TargetPlatform platform)
{
    const QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    QJsonArray releases;
    if (doc.isArray())
        releases = doc.array();
    else if (doc.isObject() && doc.object().contains(u"tag_name"_s))
        releases.append(doc.object());
    else
        return {};

    ReleaseInfo bestRelease;
    for (const QJsonValue &entry : releases)
    {
        if (!entry.isObject())
            continue;

        const QJsonObject obj = entry.toObject();
        if (obj.value(u"draft"_s).toBool(false))
            continue;

        const QString tagName = obj.value(u"tag_name"_s).toString().trimmed();
        const ReleaseVersion remoteVersion = parseReleaseTag(tagName);
        if (!isReleaseMoreRecent(remoteVersion, currentVersion))
            continue;

        if (bestRelease.isValid() && !isReleaseMoreRecent(remoteVersion, bestRelease.version))
            continue;

        const QUrl htmlUrl {obj.value(u"html_url"_s).toString().trimmed()};
        const QUrl changelogUrl = htmlUrl.isValid() ? htmlUrl : QUrl(GITHUB_RELEASES_PAGE_URL);
        const QUrl assetUrl = selectPlatformAssetUrl(obj.value(u"assets"_s).toArray(), platform);
        const QUrl downloadUrl = assetUrl.isValid() ? assetUrl : changelogUrl;

        bestRelease = {remoteVersion, tagName, downloadUrl, changelogUrl};
    }

    return bestRelease;
}

void ProgramUpdater::checkForUpdates()
{
    m_latestRelease = {};

    const auto userAgent = QStringLiteral("qBittorrent/" QBT_VERSION_2 " ProgramUpdater (https://github.com/2-sa/Torrent)");
    const bool useProxy = Preferences::instance()->useProxyForGeneralPurposes();

    Net::DownloadManager::instance()->download(
        Net::DownloadRequest(GITHUB_RELEASES_API_URL).userAgent(userAgent),
        useProxy,
        this,
        &ProgramUpdater::downloadFinished);
}

ProgramUpdater::Version ProgramUpdater::getNewVersion() const
{
    return m_latestRelease.version.numeric;
}

QString ProgramUpdater::getNewVersionString() const
{
    return m_latestRelease.tagName;
}

QUrl ProgramUpdater::getDownloadUrl() const
{
    return m_latestRelease.downloadUrl.isValid()
        ? m_latestRelease.downloadUrl
        : QUrl(GITHUB_RELEASES_PAGE_URL);
}

QUrl ProgramUpdater::getChangelogUrl() const
{
    return m_latestRelease.changelogUrl.isValid()
        ? m_latestRelease.changelogUrl
        : QUrl(GITHUB_RELEASES_PAGE_URL);
}

bool ProgramUpdater::updateProgram() const
{
    return QDesktopServices::openUrl(getDownloadUrl());
}

void ProgramUpdater::downloadFinished(const Net::DownloadResult &result)
{
    m_latestRelease = {};

    if (result.status != Net::DownloadStatus::Success)
    {
        LogMsg(tr("Failed to download the program update info. URL: \"%1\". Error: \"%2\"").arg(result.url, result.errorString), Log::WARNING);
        emit updateCheckFinished();
        return;
    }

    m_latestRelease = parseGitHubReleases(result.data, currentBuildVersion(), currentPlatform());
    emit updateCheckFinished();
}
