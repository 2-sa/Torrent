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
 */

#include <QTest>

#include "gui/programupdater.h"

using namespace Qt::Literals::StringLiterals;

class TestProgramUpdater final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestProgramUpdater)

public:
    TestProgramUpdater() = default;

private slots:
    void testParseReleaseTag() const
    {
        const auto preview3 = ProgramUpdater::parseReleaseTag(u"v5.4.0-modern-ui-preview3"_s);
        QVERIFY(preview3.isValid());
        QCOMPARE(preview3.numeric, ProgramUpdater::Version(5, 4, 0, 0));
        QCOMPARE(preview3.stage, ProgramUpdater::ReleaseStage::Preview);
        QCOMPARE(preview3.stageNumber, 3);

        const auto alpha1 = ProgramUpdater::parseReleaseTag(u"v5.4.0alpha1"_s);
        QVERIFY(alpha1.isValid());
        QCOMPARE(alpha1.stage, ProgramUpdater::ReleaseStage::Alpha);
        QCOMPARE(alpha1.stageNumber, 1);

        const auto stable = ProgramUpdater::parseReleaseTag(u"v5.4.1"_s);
        QVERIFY(stable.isValid());
        QCOMPARE(stable.numeric, ProgramUpdater::Version(5, 4, 1, 0));
        QCOMPARE(stable.stage, ProgramUpdater::ReleaseStage::Stable);
        QCOMPARE(stable.stageNumber, 0);

        const auto invalid = ProgramUpdater::parseReleaseTag(u"not-a-version"_s);
        QVERIFY(!invalid.isValid());
    }

    void testReleaseOrdering() const
    {
        const auto alpha1 = ProgramUpdater::parseReleaseTag(u"v5.4.0alpha1"_s);
        const auto beta1 = ProgramUpdater::parseReleaseTag(u"v5.4.0-beta1"_s);
        const auto preview3 = ProgramUpdater::parseReleaseTag(u"v5.4.0-modern-ui-preview3"_s);
        const auto preview4 = ProgramUpdater::parseReleaseTag(u"v5.4.0-modern-ui-preview4"_s);
        const auto rc1 = ProgramUpdater::parseReleaseTag(u"v5.4.0-rc1"_s);
        const auto stable = ProgramUpdater::parseReleaseTag(u"v5.4.0"_s);
        const auto nextMinor = ProgramUpdater::parseReleaseTag(u"v5.4.1"_s);

        QVERIFY(ProgramUpdater::isReleaseMoreRecent(beta1, alpha1));
        QVERIFY(ProgramUpdater::isReleaseMoreRecent(preview3, beta1));
        QVERIFY(ProgramUpdater::isReleaseMoreRecent(preview4, preview3));
        QVERIFY(!ProgramUpdater::isReleaseMoreRecent(preview3, preview4));
        QVERIFY(!ProgramUpdater::isReleaseMoreRecent(preview4, preview4));
        QVERIFY(ProgramUpdater::isReleaseMoreRecent(rc1, preview4));
        QVERIFY(ProgramUpdater::isReleaseMoreRecent(stable, rc1));
        QVERIFY(ProgramUpdater::isReleaseMoreRecent(nextMinor, stable));
    }

    void testParseGitHubReleasesSelectsNewestAndWindowsAsset() const
    {
        const QByteArray payload = "["
            "{"
                "\"tag_name\": \"v5.4.0-modern-ui-preview6\","
                "\"draft\": true,"
                "\"prerelease\": true,"
                "\"html_url\": \"https://github.com/2-sa/Torrent/releases/tag/v5.4.0-modern-ui-preview6\","
                "\"assets\": []"
            "},"
            "{"
                "\"tag_name\": \"v5.4.0-modern-ui-preview5\","
                "\"draft\": false,"
                "\"prerelease\": true,"
                "\"html_url\": \"https://github.com/2-sa/Torrent/releases/tag/v5.4.0-modern-ui-preview5\","
                "\"assets\": ["
                    "{"
                        "\"name\": \"qBittorrent-ModernUI-Windows-x64-setup.exe\","
                        "\"browser_download_url\": \"https://github.com/2-sa/Torrent/releases/download/v5.4.0-modern-ui-preview5/qBittorrent-ModernUI-Windows-x64-setup.exe\""
                    "}"
                "]"
            "},"
            "{"
                "\"tag_name\": \"v5.4.0-modern-ui-preview4\","
                "\"draft\": false,"
                "\"prerelease\": true,"
                "\"html_url\": \"https://github.com/2-sa/Torrent/releases/tag/v5.4.0-modern-ui-preview4\","
                "\"assets\": []"
            "}"
        "]";

        const auto current = ProgramUpdater::parseReleaseTag(u"v5.4.0-modern-ui-preview4"_s);
        const auto info = ProgramUpdater::parseGitHubReleases(payload, current, ProgramUpdater::TargetPlatform::Windows);

        QVERIFY(info.isValid());
        QCOMPARE(info.tagName, u"v5.4.0-modern-ui-preview5"_s);
        QCOMPARE(info.downloadUrl.toString(), u"https://github.com/2-sa/Torrent/releases/download/v5.4.0-modern-ui-preview5/qBittorrent-ModernUI-Windows-x64-setup.exe"_s);
        QCOMPARE(info.changelogUrl.toString(), u"https://github.com/2-sa/Torrent/releases/tag/v5.4.0-modern-ui-preview5"_s);

        // When already on preview5, no update should be reported (draft preview6 must be ignored)
        const auto alreadyLatest = ProgramUpdater::parseReleaseTag(u"v5.4.0-modern-ui-preview5"_s);
        const auto noUpdate = ProgramUpdater::parseGitHubReleases(payload, alreadyLatest, ProgramUpdater::TargetPlatform::Windows);
        QVERIFY(!noUpdate.isValid());
    }

    void testParseGitHubReleasesFallbacksAndInvalidJson() const
    {
        const QByteArray noAssetPayload = "["
            "{"
                "\"tag_name\": \"v5.5.0\","
                "\"draft\": false,"
                "\"prerelease\": false,"
                "\"html_url\": \"https://github.com/2-sa/Torrent/releases/tag/v5.5.0\","
                "\"assets\": []"
            "}"
        "]";

        const auto current = ProgramUpdater::parseReleaseTag(u"v5.4.0-modern-ui-preview4"_s);
        const auto info = ProgramUpdater::parseGitHubReleases(noAssetPayload, current, ProgramUpdater::TargetPlatform::Windows);

        QVERIFY(info.isValid());
        QCOMPARE(info.tagName, u"v5.5.0"_s);
        QCOMPARE(info.downloadUrl.toString(), u"https://github.com/2-sa/Torrent/releases/tag/v5.5.0"_s);

        const auto invalid = ProgramUpdater::parseGitHubReleases("{\"message\":\"API rate limit exceeded\"}", current, ProgramUpdater::TargetPlatform::Windows);
        QVERIFY(!invalid.isValid());
    }
};

QTEST_MAIN(TestProgramUpdater)
#include "testprogramupdater.moc"
