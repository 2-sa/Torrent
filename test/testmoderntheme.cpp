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

#include <QGroupBox>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QStyleOptionViewItem>
#include <QTest>
#include <QVBoxLayout>

#include "gui/moderntheme.h"
#include "gui/progressbarpainter.h"

using namespace Qt::Literals::StringLiterals;

class TestModernTheme final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestModernTheme)

public:
    TestModernTheme() = default;

private slots:
    void testAccentsAndFallback() const
    {
        const auto list = ModernTheme::accents();
        QCOMPARE(list.size(), 5);
        QCOMPARE(list.first().id, u"blurple"_s);
        QCOMPARE(list.first().base, QColor(0x58, 0x65, 0xF2));

        const auto emerald = ModernTheme::accentById(u"emerald"_s);
        QCOMPARE(emerald.id, u"emerald"_s);
        QCOMPARE(emerald.base, QColor(0x10, 0xB9, 0x81));

        const auto fallback = ModernTheme::accentById(u"nonexistent-accent"_s);
        QCOMPARE(fallback.id, u"blurple"_s);
        QCOMPARE(fallback.base, QColor(0x58, 0x65, 0xF2));
    }

    void testDarkAndLightPalettes() const
    {
        const auto accent = ModernTheme::accentById(u"blurple"_s);

        const QPalette darkPal = ModernTheme::buildPalette(true, accent);
        QCOMPARE(darkPal.color(QPalette::Base), QColor(0x1A, 0x1B, 0x20));
        QCOMPARE(darkPal.color(QPalette::Window), QColor(0x14, 0x15, 0x19));
        QCOMPARE(darkPal.color(QPalette::Text), QColor(0xF4, 0xF4, 0xF5));
        QVERIFY(darkPal.color(QPalette::Base).lightness() < 127);

        const QPalette lightPal = ModernTheme::buildPalette(false, accent);
        QCOMPARE(lightPal.color(QPalette::Base), QColor(0xFF, 0xFF, 0xFF));
        QVERIFY(lightPal.color(QPalette::Base).lightness() > 200);
    }

    void testStyleSheetSubstitutesAllTokens() const
    {
        const auto accent = ModernTheme::accentById(u"steel"_s);
        const QString qss = ModernTheme::buildStyleSheet(true, accent, false);

        QVERIFY(!qss.isEmpty());
        QVERIFY(qss.contains(u"#0e0f12"_s, Qt::CaseInsensitive));
        QVERIFY(qss.contains(u"#141519"_s, Qt::CaseInsensitive));
        QVERIFY(qss.contains(u"#1a1b20"_s, Qt::CaseInsensitive));
        QVERIFY(qss.contains(u"#3b82f6"_s, Qt::CaseInsensitive));
        QVERIFY(!qss.contains(u"@PLANE"_s));
        QVERIFY(!qss.contains(u"@ACCENT"_s));
        QVERIFY(!qss.contains(u"@TEXT"_s));
        QVERIFY(!qss.contains(u"@ROW_PAD@"_s));
        QVERIFY(!qss.contains(u"@CHECK_BORDER@"_s));
        QVERIFY(!qss.contains(u"@TRACK@"_s));
        QVERIFY(qss.contains(u"QFrame#modernAddSummaryCard"_s));
        QVERIFY(qss.contains(u"modernCollapsibleHeader"_s));
        QVERIFY(qss.contains(u"QFrame#modernSettingsTopBar"_s));
        QVERIFY(qss.contains(u"modernSubTab"_s));
        QVERIFY(!qss.contains(u"@DANGER@"_s));
        QVERIFY(!qss.contains(u"@OK@"_s));
        QVERIFY(qss.contains(u"subcontrol-position: top left;"_s));
    }

    void testStyleSheetMirrorsGroupTitlesInRtl() const
    {
        const auto accent = ModernTheme::accentById(u"blurple"_s);
        const Qt::LayoutDirection previous = QGuiApplication::layoutDirection();
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        const QString qss = ModernTheme::buildStyleSheet(true, accent, false);
        QGuiApplication::setLayoutDirection(previous);

        QVERIFY(qss.contains(u"subcontrol-position: top right;"_s));
        QVERIFY(qss.contains(u"subcontrol-position: center left;"_s));
    }

    void testAllNineMonochromeIconsLoad() const
    {
        const QStringList iconNames = {
            u"transfers"_s, u"search"_s, u"rss"_s, u"log"_s, u"settings"_s,
            u"menu"_s, u"plus"_s, u"inspector"_s, u"close"_s
        };

        for (const QString &name : iconNames)
        {
            const QIcon icon = ModernTheme::tintedIcon(name, QColor(0xF4, 0xF4, 0xF5), 18, false);
            QVERIFY2(!icon.isNull(), qPrintable(u"Icon failed to load: "_s + name));
            const QPixmap pm = icon.pixmap(18, 18);
            QVERIFY2(!pm.isNull(), qPrintable(u"Pixmap null for: "_s + name));
        }

        const QIcon mirrored = ModernTheme::tintedIcon(u"inspector"_s, QColor(0xF4, 0xF4, 0xF5), 18, true);
        QVERIFY(!mirrored.isNull());

        const QIcon brand = ModernTheme::brandMarkIcon(ModernTheme::accentById(u"blurple"_s), true, 20);
        QVERIFY(!brand.isNull());
    }

    void testControlIconsLoad() const
    {
        const QStringList controlIconNames = {
            u"chevron-up"_s, u"chevron-down"_s, u"check"_s, u"minus"_s, u"folder"_s
        };

        for (const QString &name : controlIconNames)
        {
            const QIcon icon = ModernTheme::tintedIcon(name, QColor(0xF4, 0xF4, 0xF5), 16, false);
            QVERIFY2(!icon.isNull(), qPrintable(u"Control icon failed to load: "_s + name));
            const QPixmap pm = icon.pixmap(16, 16);
            QVERIFY2(!pm.isNull(), qPrintable(u"Control pixmap null for: "_s + name));
        }
    }

    void testRtlCheckableGroupBoxKeepsTitleBesideIndicator() const
    {
        const Qt::LayoutDirection previous = QGuiApplication::layoutDirection();
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);

        QWidget root;
        auto *layout = new QVBoxLayout(&root);
        auto *box = new QGroupBox(u"I2P experimental"_s, &root);
        box->setCheckable(true);
        box->setChecked(true);
        layout->addWidget(box);

        const auto accentSpec = ModernTheme::accentById(u"blurple"_s);
        root.setPalette(ModernTheme::buildPalette(true, accentSpec));
        root.setStyleSheet(ModernTheme::buildStyleSheet(true, accentSpec, false));
        ModernTheme::installRtlGroupBoxFix(&root);

        root.resize(420, 140);
        root.show();
        QVERIFY(QTest::qWaitForWindowExposed(&root));
        QTest::qWait(50);
        QVERIFY(box->title().isEmpty());
        QCOMPARE(box->property("_rtlSavedTitle").toString(), u"I2P experimental"_s);

        const QImage image = root.grab().toImage();
        QVERIFY(!image.isNull());

        const QRect boxRect = box->geometry();
        int checkX = -1;
        int titleMinX = image.width();
        int leftAccentX = image.width();
        const int headerBottom = boxRect.top() + 24;
        for (int y = boxRect.top(); y < headerBottom && y < image.height(); ++y)
        {
            for (int x = boxRect.left() + 8; x < (boxRect.right() - 4) && x < image.width(); ++x)
            {
                const QColor pixel = image.pixelColor(x, y);
                const bool accentPixel = (pixel.blue() > 160) && (pixel.red() < 140) && (pixel.green() < 160);
                if (accentPixel)
                {
                    checkX = qMax(checkX, x);
                    leftAccentX = qMin(leftAccentX, x);
                }
                if (!accentPixel && (pixel.lightness() > 90))
                    titleMinX = qMin(titleMinX, x);
            }
        }

        QVERIFY2(checkX > boxRect.center().x(), "RTL group checkbox stayed on the left");
        QVERIFY2(leftAccentX > boxRect.center().x(), "RTL group box still paints a checkbox on the left");
        QVERIFY2(titleMinX > (boxRect.left() + 80), "RTL group title stayed on the left");
        QVERIFY2((checkX - titleMinX) < 220, "RTL group title is far from its checkbox");

        QWidget *header = root.findChild<QWidget *>(u"rtlGroupBoxHeader"_s);
        QVERIFY(header);
        QVERIFY(header->isVisible());
        QVERIFY(box->isChecked());
        QTest::mouseClick(header, Qt::LeftButton, Qt::NoModifier, header->rect().center());
        QVERIFY(!box->isChecked());
        QTest::mouseClick(header, Qt::LeftButton, Qt::NoModifier, header->rect().center());
        QVERIFY(box->isChecked());

        QGuiApplication::setLayoutDirection(previous);
    }

    void testRtlPlainGroupBoxKeepsTitleOnTheRight() const
    {
        const Qt::LayoutDirection previous = QGuiApplication::layoutDirection();
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);

        QWidget root;
        auto *layout = new QVBoxLayout(&root);
        auto *box = new QGroupBox(u"Proxy Server"_s, &root);
        layout->addWidget(box);

        const auto accent = ModernTheme::accentById(u"blurple"_s);
        root.setPalette(ModernTheme::buildPalette(true, accent));
        root.setStyleSheet(ModernTheme::buildStyleSheet(true, accent, false));
        ModernTheme::installRtlGroupBoxFix(&root);

        root.resize(420, 140);
        root.show();
        QVERIFY(QTest::qWaitForWindowExposed(&root));
        QTest::qWait(50);
        QVERIFY(box->title().isEmpty());
        QCOMPARE(box->property("_rtlSavedTitle").toString(), u"Proxy Server"_s);

        const QImage image = root.grab().toImage();
        QVERIFY(!image.isNull());

        const QRect boxRect = box->geometry();
        int titleMinX = image.width();
        int titleMaxX = -1;
        const int headerBottom = boxRect.top() + 24;
        for (int y = boxRect.top(); y < headerBottom && y < image.height(); ++y)
        {
            for (int x = boxRect.left() + 8; x < (boxRect.right() - 4) && x < image.width(); ++x)
            {
                const QColor pixel = image.pixelColor(x, y);
                if (pixel.lightness() > 90)
                {
                    titleMinX = qMin(titleMinX, x);
                    titleMaxX = qMax(titleMaxX, x);
                }
            }
        }

        QGuiApplication::setLayoutDirection(previous);

        QVERIFY2(titleMaxX > boxRect.center().x(), "RTL plain group title stayed on the left");
        QVERIFY2(titleMinX > boxRect.center().x(), "RTL plain group title still paints on the left");
    }

    void testProgressBarPainterLtrAndRtl() const
    {
        ProgressBarPainter barPainter;
        for (const Qt::LayoutDirection dir : {Qt::LeftToRight, Qt::RightToLeft})
        {
            for (const int pct : {0, 50, 100})
            {
                QImage canvas(200, 36, QImage::Format_ARGB32_Premultiplied);
                canvas.fill(QColor(0x1A, 0x1B, 0x20));

                QPainter painter(&canvas);
                QStyleOptionViewItem option;
                option.rect = QRect(0, 0, 200, 36);
                option.direction = dir;
                option.state = QStyle::State_Enabled;

                barPainter.paint(&painter, option, u"%1%"_s.arg(pct), pct, QColor(0x58, 0x65, 0xF2));
                painter.end();

                // Verify the progress bar actually drew pixels onto the canvas
                QVERIFY(canvas != QImage(200, 36, QImage::Format_ARGB32_Premultiplied));
            }
        }
    }
};

QTEST_MAIN(TestModernTheme)
#include "testmoderntheme.moc"
