/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2023-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2024  Jonathan Ketchker
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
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

#include "optionsdialog.h"

#include <algorithm>
#include <chrono>
#include <limits>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTimeEdit>
#include <QDebug>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QRadioButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSpacerItem>
#include <QStyle>
#include <QStyleFactory>
#include <QSystemTrayIcon>
#include <QTimeEdit>
#include <QToolButton>

#ifdef Q_OS_WIN
#include <QProcess>
#endif

#include "base/bittorrent/session.h"
#include "base/bittorrent/sharelimits.h"
#include "base/exceptions.h"
#include "base/global.h"
#include "base/net/portforwarder.h"
#include "base/net/proxyconfigurationmanager.h"
#include "base/net/smtpclient.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/rss/rss_autodownloader.h"
#include "base/rss/rss_session.h"
#include "base/torrentfileguard.h"
#include "base/torrentfileswatcher.h"
#include "base/utils/apikey.h"
#include "base/utils/compare.h"
#include "base/utils/io.h"
#include "base/utils/misc.h"
#include "base/utils/net.h"
#include "base/utils/password.h"
#include "base/utils/random.h"
#include "base/utils/sslkey.h"
#include "advancedsettings.h"
#include "banlistoptionsdialog.h"
#include "interfaces/iguiapplication.h"
#include "ipsubnetwhitelistoptionsdialog.h"
#include "lineedit.h"
#include "moderntheme.h"
#include "rss/automatedrssdownloader.h"
#include "ui_optionsdialog.h"
#include "uithemedialog.h"
#include "uithememanager.h"
#include "utils.h"
#include "watchedfolderoptionsdialog.h"
#include "watchedfoldersmodel.h"
#include "webui/webui.h"

#ifndef DISABLE_WEBUI
#include "base/net/dnsupdater.h"
#endif

#ifdef Q_OS_MACOS
#include "macutilities.h"
#endif

#ifdef Q_OS_WIN
#include "base/utils/os.h"
#endif

#define SETTINGS_KEY(name) u"OptionsDialog/" name

const int WEBUI_MIN_USERNAME_LENGTH = 3;
const int WEBUI_MIN_PASSWORD_LENGTH = 6;

namespace
{
    QStringList translatedWeekdayNames()
    {
        // return translated strings from Monday to Sunday in user selected locale

        const QLocale locale {Preferences::instance()->getLocale()};
        const QDate date {2018, 11, 5};  // Monday
        QStringList ret;
        for (int i = 0; i < 7; ++i)
            ret.append(locale.toString(date.addDays(i), u"dddd"_s));
        return ret;
    }

    class WheelEventEater final : public QObject
    {
    public:
        using QObject::QObject;

    private:
        bool eventFilter(QObject *, QEvent *event) override
        {
            return (event->type() == QEvent::Wheel);
        }
    };

    bool isValidWebUIUsernameLength(const QString &username)
    {
        return (username.length() >= WEBUI_MIN_USERNAME_LENGTH);
    }

    bool isValidWebUIUsernameCharacterSet(const QString &username)
    {
        return !username.contains(u":");
    }

    bool isValidWebUIPasswordLength(const QString &password)
    {
        return (password.length() >= WEBUI_MIN_PASSWORD_LENGTH);
    }

    QString maskAPIKey(const QString &key)
    {
        Q_ASSERT(Utils::APIKey::isValid(key));
        if (!Utils::APIKey::isValid(key)) [[unlikely]]
            return {};

        return key.first(4) + QString((key.length() - 10), QChar(u'•')) + key.last(6);
    }

    // Shortcuts for frequently used signals that have more than one overload. They would require
    // type casts and that is why we declare required member pointer here instead.
    void (QComboBox::*qComboBoxCurrentIndexChanged)(int) = &QComboBox::currentIndexChanged;
    void (QSpinBox::*qSpinBoxValueChanged)(int) = &QSpinBox::valueChanged;
}

// Constructor
OptionsDialog::OptionsDialog(IGUIApplication *app, QWidget *parent)
    : GUIApplicationComponent(app, parent)
    , m_ui {new Ui::OptionsDialog}
    , m_storeDialogSize {SETTINGS_KEY(u"Size"_s)}
    , m_storeHSplitterSize {SETTINGS_KEY(u"HorizontalSplitterSizes"_s)}
    , m_storeLastViewedPage {SETTINGS_KEY(u"LastViewedPage"_s)}
{
    m_ui->setupUi(this);
    Utils::Gui::nameNestedGroupBoxes(this);
    m_applyButton = m_ui->buttonBox->button(QDialogButtonBox::Apply);

#ifdef Q_OS_UNIX
    setWindowTitle(tr("Preferences"));
#endif

    m_ui->hsplitter->setCollapsible(0, false);
    m_ui->hsplitter->setCollapsible(1, false);

#ifdef DISABLE_WEBUI
    m_ui->tabSelection->item(TAB_WEBUI)->setHidden(true);
#endif

    if (UIThemeManager::instance()->isModernThemeActive())
    {
        m_ui->tabSelection->unsetLayoutDirection();
        m_ui->tabSelection->setViewMode(QListView::ListMode);
        m_ui->tabSelection->setSpacing(2);
        m_ui->tabSelection->setMinimumWidth(172);
        m_ui->tabSelection->setMaximumWidth(200);
        for (int i = 0; i < m_ui->tabSelection->count(); ++i)
            m_ui->tabSelection->item(i)->setSizeHint(QSize(160, 34));

        ModernTheme::applyWindowTitleBarTheme(this, UIThemeManager::instance()->isModernDarkMode());
    }
    else
    {
        // Main icons
        m_ui->tabSelection->item(TAB_UI)->setIcon(UIThemeManager::instance()->getIcon(u"preferences-desktop"_s));
        m_ui->tabSelection->item(TAB_BITTORRENT)->setIcon(UIThemeManager::instance()->getIcon(u"preferences-bittorrent"_s, u"preferences-system-network"_s));
        m_ui->tabSelection->item(TAB_CONNECTION)->setIcon(UIThemeManager::instance()->getIcon(u"network-connect"_s, u"network-wired"_s));
        m_ui->tabSelection->item(TAB_DOWNLOADS)->setIcon(UIThemeManager::instance()->getIcon(u"download"_s, u"folder-download"_s));
        m_ui->tabSelection->item(TAB_SPEED)->setIcon(UIThemeManager::instance()->getIcon(u"speedometer"_s, u"chronometer"_s));
        m_ui->tabSelection->item(TAB_RSS)->setIcon(UIThemeManager::instance()->getIcon(u"application-rss"_s, u"application-rss+xml"_s));
        m_ui->tabSelection->item(TAB_SEARCH)->setIcon(UIThemeManager::instance()->getIcon(u"edit-find"_s));
#ifndef DISABLE_WEBUI
        m_ui->tabSelection->item(TAB_WEBUI)->setIcon(UIThemeManager::instance()->getIcon(u"preferences-webui"_s, u"network-server"_s));
#endif
        m_ui->tabSelection->item(TAB_ADVANCED)->setIcon(UIThemeManager::instance()->getIcon(u"preferences-advanced"_s, u"preferences-other"_s));

        // set uniform size for all icons
        int maxHeight = -1;
        for (int i = 0; i < m_ui->tabSelection->count(); ++i)
            maxHeight = std::max(maxHeight, m_ui->tabSelection->visualItemRect(m_ui->tabSelection->item(i)).size().height());
        for (int i = 0; i < m_ui->tabSelection->count(); ++i)
        {
            const QSize size(std::numeric_limits<int>::max(), static_cast<int>(maxHeight * 1.2));
            m_ui->tabSelection->item(i)->setSizeHint(size);
        }
    }

    connect(m_ui->tabSelection, &QListWidget::currentItemChanged, this, &ThisType::changePage);

    setupModernAppearanceControls();

    // Load options
    loadBehaviorTabOptions();
    loadDownloadsTabOptions();
    loadConnectionTabOptions();
    loadSpeedTabOptions();
    loadBittorrentTabOptions();
    loadRSSTabOptions();
    loadSearchTabOptions();
#ifndef DISABLE_WEBUI
    loadWebUITabOptions();
#endif

    // Load Advanced settings
    m_advancedSettings = new AdvancedSettings(app, m_ui->tabAdvancedPage);
    m_ui->advPageLayout->addWidget(m_advancedSettings);
    connect(m_advancedSettings, &AdvancedSettings::settingsChanged, this, &ThisType::enableApplyButton);

    // setup apply button
    m_applyButton->setEnabled(false);
    connect(m_applyButton, &QPushButton::clicked, this, [this]
    {
        if (applySettings())
            m_applyButton->setEnabled(false);
    });

    // disable mouse wheel event on widgets to avoid misselection
    auto *wheelEventEater = new WheelEventEater(this);
    for (QComboBox *widget : asConst(findChildren<QComboBox *>()))
        widget->installEventFilter(wheelEventEater);
    for (QSpinBox *widget : asConst(findChildren<QSpinBox *>()))
        widget->installEventFilter(wheelEventEater);

    if (UIThemeManager::instance()->isModernThemeActive())
        setupModernLayout();

    m_ui->tabSelection->setCurrentRow(m_storeLastViewedPage);
    if (m_modernLayoutActive)
        syncModernNavigation(m_ui->tabSelection->currentRow());

    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        resize(dialogSize);
    else if (UIThemeManager::instance()->isModernThemeActive())
        resize(820, 600);
}

OptionsDialog::~OptionsDialog()
{
    // save dialog states
    m_storeDialogSize = size();

    if (!m_modernLayoutActive)
    {
        QStringList hSplitterSizes;
        for (const int size : asConst(m_ui->hsplitter->sizes()))
            hSplitterSizes.append(QString::number(size));
        m_storeHSplitterSize = hSplitterSizes;
    }

    m_storeLastViewedPage = m_ui->tabSelection->currentRow();

    delete m_ui;
}

void OptionsDialog::loadBehaviorTabOptions()
{
    const auto *pref = Preferences::instance();
    const auto *session = BitTorrent::Session::instance();

    initializeLanguageCombo();
    setLocale(pref->getLocale());

    initializeStyleCombo();
    initializeColorSchemeOptions();

    m_ui->checkUseCustomTheme->setChecked(Preferences::instance()->useCustomUITheme());
    m_ui->customThemeFilePath->setSelectedPath(Preferences::instance()->customUIThemePath());
    m_ui->customThemeFilePath->setMode(FileSystemPathEdit::Mode::FileOpen);
    m_ui->customThemeFilePath->setDialogCaption(tr("Select qBittorrent UI Theme file"));
    m_ui->customThemeFilePath->setFileNameFilter(tr("qBittorrent UI Theme file (*.qbtheme config.json)"));
#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS))
    m_ui->checkUseSystemIcon->setChecked(pref->useSystemIcons());
#else
    m_ui->checkUseSystemIcon->setVisible(false);
#endif

    m_ui->confirmDeletion->setChecked(pref->confirmTorrentDeletion());
    m_ui->checkAltRowColors->setChecked(pref->useAlternatingRowColors());
    m_ui->checkUseTorrentStatesColors->setChecked(pref->useTorrentStatesColors());
    m_ui->checkProgressBarFollowsTextColor->setChecked(pref->getProgressBarFollowsTextColor());
    m_ui->checkProgressBarFollowsTextColor->setEnabled(m_ui->checkUseTorrentStatesColors->isChecked());
    m_ui->checkHideZero->setChecked(pref->getHideZeroValues());
    m_ui->comboHideZero->setCurrentIndex(pref->getHideZeroComboValues());
    m_ui->comboHideZero->setEnabled(m_ui->checkHideZero->isChecked());

    m_ui->actionTorrentDlOnDblClBox->setItemData(0, TOGGLE_STOP);
    m_ui->actionTorrentDlOnDblClBox->setItemData(1, OPEN_DEST);
    m_ui->actionTorrentDlOnDblClBox->setItemData(2, PREVIEW_FILE);
    m_ui->actionTorrentDlOnDblClBox->setItemData(3, SHOW_OPTIONS);
    m_ui->actionTorrentDlOnDblClBox->setItemData(4, NO_ACTION);
    int actionDownloading = pref->getActionOnDblClOnTorrentDl();
    if ((actionDownloading < 0) || (actionDownloading >= m_ui->actionTorrentDlOnDblClBox->count()))
        actionDownloading = TOGGLE_STOP;
    m_ui->actionTorrentDlOnDblClBox->setCurrentIndex(m_ui->actionTorrentDlOnDblClBox->findData(actionDownloading));

    m_ui->actionTorrentFnOnDblClBox->setItemData(0, TOGGLE_STOP);
    m_ui->actionTorrentFnOnDblClBox->setItemData(1, OPEN_DEST);
    m_ui->actionTorrentFnOnDblClBox->setItemData(2, PREVIEW_FILE);
    m_ui->actionTorrentFnOnDblClBox->setItemData(3, SHOW_OPTIONS);
    m_ui->actionTorrentFnOnDblClBox->setItemData(4, NO_ACTION);
    int actionSeeding = pref->getActionOnDblClOnTorrentFn();
    if ((actionSeeding < 0) || (actionSeeding >= m_ui->actionTorrentFnOnDblClBox->count()))
        actionSeeding = OPEN_DEST;
    m_ui->actionTorrentFnOnDblClBox->setCurrentIndex(m_ui->actionTorrentFnOnDblClBox->findData(actionSeeding));

    m_ui->checkBoxHideZeroStatusFilters->setChecked(pref->getHideZeroStatusFilters());
    m_ui->checkBoxUseSeparateTrackerStatusFilter->setChecked(pref->useSeparateTrackerStatusFilter());

    m_ui->checkTorrentContentDrag->setChecked(pref->isTorrentContentDragEnabled());

#ifdef Q_OS_WIN
    m_ui->checkStartup->setChecked(pref->WinStartup());
#else
    m_ui->checkStartup->setVisible(false);
#endif

    m_ui->checkShowSplash->setChecked(!pref->isSplashScreenDisabled());

    m_ui->windowStateComboBox->addItem(tr("Normal"), QVariant::fromValue(WindowState::Normal));
    m_ui->windowStateComboBox->addItem(tr("Minimized"), QVariant::fromValue(WindowState::Minimized));
#ifndef Q_OS_MACOS
    m_ui->windowStateComboBox->addItem(tr("Hidden"), QVariant::fromValue(WindowState::Hidden));
#endif
    m_ui->windowStateComboBox->setCurrentIndex(m_ui->windowStateComboBox->findData(QVariant::fromValue(app()->startUpWindowState())));

    m_ui->checkProgramExitConfirm->setChecked(pref->confirmOnExit());
    m_ui->checkProgramAutoExitConfirm->setChecked(!pref->dontConfirmAutoExit());

#ifdef Q_OS_MACOS
    m_ui->checkShowSystray->setVisible(false);
#else
    // Disable systray integration if it is not supported by the system
    if (!QSystemTrayIcon::isSystemTrayAvailable())
    {
        m_ui->checkShowSystray->setChecked(false);
        m_ui->checkShowSystray->setEnabled(false);
        m_ui->checkShowSystray->setToolTip(tr("Disabled due to failed to detect system tray presence"));
    }
    m_ui->checkShowSystray->setChecked(pref->systemTrayEnabled());
    m_ui->checkMinimizeToSysTray->setChecked(pref->minimizeToTray());
    m_ui->checkCloseToSystray->setChecked(pref->closeToTray());
    m_ui->comboTrayIcon->setCurrentIndex(static_cast<int>(UIThemeManager::instance()->trayIconStyle()));
#endif

#if defined(Q_OS_WIN)
    connect(m_ui->buttonOpenDefaultApps, &QPushButton::clicked, this, [](bool)
    {
        const Path explorer = Utils::OS::windowsSystemPath().parentPath() / Path(u"explorer.exe"_s);
        QProcess::startDetached(explorer.data(), {u"ms-settings:defaultapps"_s});
    });
#elif defined(Q_OS_MACOS)
    m_ui->checkAssociateTorrents->setChecked(MacUtils::isTorrentFileAssocSet());
    m_ui->checkAssociateTorrents->setEnabled(!m_ui->checkAssociateTorrents->isChecked());
    m_ui->checkAssociateMagnetLinks->setChecked(MacUtils::isMagnetLinkAssocSet());
    m_ui->checkAssociateMagnetLinks->setEnabled(!m_ui->checkAssociateMagnetLinks->isChecked());
    m_ui->defaultProgramPanel->hide();
#else
    m_ui->groupFileAssociation->setVisible(false);
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    m_ui->checkProgramUpdates->setChecked(pref->isUpdateCheckEnabled());
#else
    m_ui->checkProgramUpdates->setVisible(false);
#endif

    m_ui->checkPreventFromSuspendWhenDownloading->setChecked(pref->preventFromSuspendWhenDownloading());
    m_ui->checkPreventFromSuspendWhenSeeding->setChecked(pref->preventFromSuspendWhenSeeding());

    m_ui->textFileLogPath->setDialogCaption(tr("Choose a save directory"));
    m_ui->textFileLogPath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->textFileLogPath->setSelectedPath(app()->fileLoggerPath());
    m_ui->textFileLogPath->setBasePath(specialFolderLocation(SpecialFolder::Data));
    const bool fileLogBackup = app()->isFileLoggerBackup();
    m_ui->checkFileLogBackup->setChecked(fileLogBackup);
    m_ui->spinFileLogSize->setEnabled(fileLogBackup);
    const bool fileLogDelete = app()->isFileLoggerDeleteOld();
    m_ui->checkFileLogDelete->setChecked(fileLogDelete);
    m_ui->spinFileLogAge->setEnabled(fileLogDelete);
    m_ui->comboFileLogAgeType->setEnabled(fileLogDelete);
    m_ui->spinFileLogSize->setValue(app()->fileLoggerMaxSize() / 1024);
    m_ui->spinFileLogAge->setValue(app()->fileLoggerAge());
    m_ui->comboFileLogAgeType->setCurrentIndex(app()->fileLoggerAgeType());
    // Groupbox's check state  must be initialized after some of its children if they are manually enabled/disabled
    m_ui->checkFileLog->setChecked(app()->isFileLoggerEnabled());

    m_ui->checkBoxFreeDiskSpaceStatusBar->setChecked(pref->isStatusbarFreeDiskSpaceDisplayed());
    m_ui->checkBoxExternalIPStatusBar->setChecked(pref->isStatusbarExternalIPDisplayed());
    m_ui->checkBoxPerformanceWarning->setChecked(session->isPerformanceWarningEnabled());

    connect(m_ui->comboLanguage, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboStyle, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboColorScheme, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);

#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS))
    connect(m_ui->checkUseSystemIcon, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
#endif
    connect(m_ui->checkUseCustomTheme, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->customThemeFilePath, &FileSystemPathEdit::selectedPathChanged, this, &ThisType::enableApplyButton);

    m_ui->buttonCustomizeUITheme->setEnabled(!m_ui->checkUseCustomTheme->isChecked());
    connect(m_ui->checkUseCustomTheme, &QGroupBox::toggled, this, [this]
    {
        m_ui->buttonCustomizeUITheme->setEnabled(!m_ui->checkUseCustomTheme->isChecked());
    });
    connect(m_ui->buttonCustomizeUITheme, &QPushButton::clicked, this, [this]
    {
        auto *dialog = new UIThemeDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->open();
    });

    connect(m_ui->confirmDeletion, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkAltRowColors, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkUseTorrentStatesColors, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkUseTorrentStatesColors, &QAbstractButton::toggled, m_ui->checkProgressBarFollowsTextColor, &QWidget::setEnabled);
    connect(m_ui->checkProgressBarFollowsTextColor, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkHideZero, &QAbstractButton::toggled, m_ui->comboHideZero, &QWidget::setEnabled);
    connect(m_ui->checkHideZero, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->comboHideZero, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->actionTorrentDlOnDblClBox, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->actionTorrentFnOnDblClBox, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkBoxHideZeroStatusFilters, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkBoxUseSeparateTrackerStatusFilter, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->checkTorrentContentDrag, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

#ifdef Q_OS_WIN
    connect(m_ui->checkStartup, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
#endif
    connect(m_ui->checkShowSplash, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkProgramExitConfirm, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkProgramAutoExitConfirm, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkShowSystray, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkMinimizeToSysTray, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkCloseToSystray, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->comboTrayIcon, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->windowStateComboBox, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkPreventFromSuspendWhenDownloading, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkPreventFromSuspendWhenSeeding, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

#if defined(Q_OS_MACOS)
    connect(m_ui->checkAssociateTorrents, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkAssociateMagnetLinks, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    connect(m_ui->checkProgramUpdates, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
#endif

#ifdef Q_OS_WIN
    m_ui->assocPanel->hide();
#endif

#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)) && !defined(QBT_USES_DBUS)
    m_ui->checkPreventFromSuspendWhenDownloading->setDisabled(true);
    m_ui->checkPreventFromSuspendWhenSeeding->setDisabled(true);
#endif

    connect(m_ui->checkFileLog, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textFileLogPath, &FileSystemPathEdit::selectedPathChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkFileLogBackup, &QAbstractButton::toggled, m_ui->spinFileLogSize, &QWidget::setEnabled);
    connect(m_ui->checkFileLogBackup, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkFileLogDelete, &QAbstractButton::toggled, m_ui->comboFileLogAgeType, &QWidget::setEnabled);
    connect(m_ui->checkFileLogDelete, &QAbstractButton::toggled, m_ui->spinFileLogAge, &QWidget::setEnabled);
    connect(m_ui->checkFileLogDelete, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->spinFileLogSize, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinFileLogAge, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboFileLogAgeType, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkBoxFreeDiskSpaceStatusBar, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkBoxExternalIPStatusBar, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkBoxPerformanceWarning, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
}

void OptionsDialog::saveBehaviorTabOptions() const
{
    auto *pref = Preferences::instance();
    auto *session = BitTorrent::Session::instance();

    // Load the translation
    if (const QString locale = getLocale(); locale != pref->getLocale())
    {
        pref->setLocale(locale);
        app()->loadTranslation(locale);
    }

    pref->setStyle(m_ui->comboStyle->currentData().toString());

    UIThemeManager::instance()->setColorScheme(m_ui->comboColorScheme->currentData().value<ColorScheme>());

    if (m_checkModernTheme && m_comboModernAccent && m_comboRowDensity)
    {
        auto *themeMgr = UIThemeManager::instance();
        themeMgr->setModernThemeEnabled(m_checkModernTheme->isChecked());
        themeMgr->setModernAccentId(m_comboModernAccent->currentData().toString());
        themeMgr->setCompactRowDensity(m_comboRowDensity->currentData().toBool());
        themeMgr->reapplyModernTheme();
    }

#if (defined(Q_OS_UNIX) && !defined(Q_OS_MACOS))
    pref->useSystemIcons(m_ui->checkUseSystemIcon->isChecked());
#endif
    pref->setUseCustomUITheme(m_ui->checkUseCustomTheme->isChecked());
    pref->setCustomUIThemePath(m_ui->customThemeFilePath->selectedPath());

    pref->setConfirmTorrentDeletion(m_ui->confirmDeletion->isChecked());
    pref->setAlternatingRowColors(m_ui->checkAltRowColors->isChecked());
    pref->setUseTorrentStatesColors(m_ui->checkUseTorrentStatesColors->isChecked());
    pref->setProgressBarFollowsTextColor(m_ui->checkProgressBarFollowsTextColor->isChecked());
    pref->setHideZeroValues(m_ui->checkHideZero->isChecked());
    pref->setHideZeroComboValues(m_ui->comboHideZero->currentIndex());

    pref->setActionOnDblClOnTorrentDl(m_ui->actionTorrentDlOnDblClBox->currentData().toInt());
    pref->setActionOnDblClOnTorrentFn(m_ui->actionTorrentFnOnDblClBox->currentData().toInt());

    pref->setHideZeroStatusFilters(m_ui->checkBoxHideZeroStatusFilters->isChecked());
    pref->setUseSeparateTrackerStatusFilter(m_ui->checkBoxUseSeparateTrackerStatusFilter->isChecked());

    pref->setTorrentContentDragEnabled(m_ui->checkTorrentContentDrag->isChecked());

    pref->setSplashScreenDisabled(isSplashScreenDisabled());
    pref->setConfirmOnExit(m_ui->checkProgramExitConfirm->isChecked());
    pref->setDontConfirmAutoExit(!m_ui->checkProgramAutoExitConfirm->isChecked());

#ifdef Q_OS_WIN
    pref->setWinStartup(WinStartup());
#endif

#ifndef Q_OS_MACOS
    pref->setSystemTrayEnabled(m_ui->checkShowSystray->isChecked());
    UIThemeManager::instance()->setTrayIconStyle(TrayIconStyle(m_ui->comboTrayIcon->currentIndex()));
    pref->setCloseToTray(m_ui->checkCloseToSystray->isChecked());
    pref->setMinimizeToTray(m_ui->checkMinimizeToSysTray->isChecked());
#endif

#ifdef Q_OS_MACOS
    if (m_ui->checkAssociateTorrents->isChecked())
    {
        MacUtils::setTorrentFileAssoc();
        m_ui->checkAssociateTorrents->setChecked(MacUtils::isTorrentFileAssocSet());
        m_ui->checkAssociateTorrents->setEnabled(!m_ui->checkAssociateTorrents->isChecked());
    }
    if (m_ui->checkAssociateMagnetLinks->isChecked())
    {
        MacUtils::setMagnetLinkAssoc();
        m_ui->checkAssociateMagnetLinks->setChecked(MacUtils::isMagnetLinkAssocSet());
        m_ui->checkAssociateMagnetLinks->setEnabled(!m_ui->checkAssociateMagnetLinks->isChecked());
    }
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    pref->setUpdateCheckEnabled(m_ui->checkProgramUpdates->isChecked());
#endif

    pref->setPreventFromSuspendWhenDownloading(m_ui->checkPreventFromSuspendWhenDownloading->isChecked());
    pref->setPreventFromSuspendWhenSeeding(m_ui->checkPreventFromSuspendWhenSeeding->isChecked());

    app()->setFileLoggerPath(m_ui->textFileLogPath->selectedPath());
    app()->setFileLoggerBackup(m_ui->checkFileLogBackup->isChecked());
    app()->setFileLoggerMaxSize(m_ui->spinFileLogSize->value() * 1024);
    app()->setFileLoggerAge(m_ui->spinFileLogAge->value());
    app()->setFileLoggerAgeType(m_ui->comboFileLogAgeType->currentIndex());
    app()->setFileLoggerDeleteOld(m_ui->checkFileLogDelete->isChecked());
    app()->setFileLoggerEnabled(m_ui->checkFileLog->isChecked());

    app()->setStartUpWindowState(m_ui->windowStateComboBox->currentData().value<WindowState>());

    pref->setStatusbarFreeDiskSpaceDisplayed(m_ui->checkBoxFreeDiskSpaceStatusBar->isChecked());
    pref->setStatusbarExternalIPDisplayed(m_ui->checkBoxExternalIPStatusBar->isChecked());
    session->setPerformanceWarningEnabled(m_ui->checkBoxPerformanceWarning->isChecked());
}

void OptionsDialog::loadDownloadsTabOptions()
{
    const auto *pref = Preferences::instance();
    const auto *session = BitTorrent::Session::instance();

    m_ui->checkAdditionDialog->setChecked(pref->isAddNewTorrentDialogEnabled());
    m_ui->checkAdditionDialogFront->setChecked(pref->isAddNewTorrentDialogTopLevel());

    m_ui->contentLayoutComboBox->setCurrentIndex(static_cast<int>(session->torrentContentLayout()));
    m_ui->checkAddToQueueTop->setChecked(session->isAddTorrentToQueueTop());
    m_ui->checkAddStopped->setChecked(session->isAddTorrentStopped());

    m_ui->stopConditionComboBox->setToolTip(
                u"<html><body><p><b>" + tr("None") + u"</b> - " + tr("No stop condition is set.") + u"</p><p><b>" +
                tr("Metadata received") + u"</b> - " + tr("Torrent will stop after metadata is received.") +
                u" <em>" + tr("Torrents that have metadata initially will be added as stopped.") + u"</em></p><p><b>" +
                tr("Files checked") + u"</b> - " + tr("Torrent will stop after files are initially checked.") +
                u" <em>" + tr("This will also download metadata if it wasn't there initially.") + u"</em></p></body></html>");
    m_ui->stopConditionComboBox->setItemData(0, QVariant::fromValue(BitTorrent::Torrent::StopCondition::None));
    m_ui->stopConditionComboBox->setItemData(1, QVariant::fromValue(BitTorrent::Torrent::StopCondition::MetadataReceived));
    m_ui->stopConditionComboBox->setItemData(2, QVariant::fromValue(BitTorrent::Torrent::StopCondition::FilesChecked));
    m_ui->stopConditionComboBox->setCurrentIndex(m_ui->stopConditionComboBox->findData(QVariant::fromValue(session->torrentStopCondition())));
    m_ui->stopConditionLabel->setEnabled(!m_ui->checkAddStopped->isChecked());
    m_ui->stopConditionComboBox->setEnabled(!m_ui->checkAddStopped->isChecked());

    m_ui->checkMergeTrackers->setChecked(session->isMergeTrackersEnabled());
    m_ui->checkConfirmMergeTrackers->setEnabled(m_ui->checkAdditionDialog->isChecked());
    m_ui->checkConfirmMergeTrackers->setChecked(m_ui->checkConfirmMergeTrackers->isEnabled() ? pref->confirmMergeTrackers() : false);
    connect(m_ui->checkAdditionDialog, &QGroupBox::toggled, this, [this, pref]
    {
        m_ui->checkConfirmMergeTrackers->setEnabled(m_ui->checkAdditionDialog->isChecked());
        m_ui->checkConfirmMergeTrackers->setChecked(m_ui->checkConfirmMergeTrackers->isEnabled() ? pref->confirmMergeTrackers() : false);
    });

    m_ui->backupDirCheckBox->setChecked(session->isTorrentFileBackupEnabled());
    m_ui->backupDirPathEdit->setDialogCaption(tr("Choose backup directory"));
    m_ui->backupDirPathEdit->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->backupDirPathEdit->setBasePath(specialFolderLocation(SpecialFolder::Data));
    m_ui->backupDirPathEdit->setSelectedPath(session->torrentBackupDirectory());
    m_ui->backupDirPathEdit->setEnabled(m_ui->backupDirCheckBox->isChecked());
    m_ui->finishedBackupDirCheckBox->setChecked(session->isFinishedTorrentBackupDirectoryEnabled());
    m_ui->finishedBackupDirPathEdit->setDialogCaption(tr("Choose backup directory"));
    m_ui->finishedBackupDirPathEdit->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->finishedBackupDirPathEdit->setBasePath(specialFolderLocation(SpecialFolder::Data));
    m_ui->finishedBackupDirPathEdit->setSelectedPath(session->finishedTorrentBackupDirectory());
    m_ui->finishedBackupDirPathEdit->setEnabled(m_ui->finishedBackupDirCheckBox->isChecked());
    m_ui->removeBackupTorrentFileCheckBox->setChecked(session->removeTorrentFileBackup());

    const TorrentFileGuard::AutoDeleteMode autoDeleteMode = TorrentFileGuard::autoDeleteMode();
    m_ui->deleteTorrentBox->setChecked(autoDeleteMode != TorrentFileGuard::Never);
    m_ui->deleteCancelledTorrentBox->setChecked(autoDeleteMode == TorrentFileGuard::Always);
    m_ui->deleteTorrentWarningIcon->setPixmap(QApplication::style()->standardIcon(QStyle::SP_MessageBoxCritical).pixmap(16, 16));
    m_ui->deleteTorrentWarningIcon->hide();
    m_ui->deleteTorrentWarningLabel->hide();
    m_ui->deleteTorrentWarningLabel->setToolTip(u"<html><body><p>" +
        tr("By enabling these options, you can <strong>irrevocably lose</strong> your .torrent files!") +
        u"</p><p>" +
        tr("When these options are enabled, qBittorrent will <strong>delete</strong> .torrent files "
        "after they were successfully (the first option) or not (the second option) added to its "
        "download queue. This will be applied <strong>not only</strong> to the files opened via "
        "&ldquo;Add torrent&rdquo; menu action but to those opened via <strong>file type association</strong> as well") +
        u"</p><p>" +
        tr("If you enable the second option (&ldquo;Also when addition is cancelled&rdquo;) the "
        ".torrent file <strong>will be deleted</strong> even if you press &ldquo;<strong>Cancel</strong>&rdquo; in "
        "the &ldquo;Add torrent&rdquo; dialog") +
        u"</p></body></html>");

    m_ui->checkPreallocateAll->setChecked(session->isPreallocationEnabled());
    m_ui->checkAppendqB->setChecked(session->isAppendExtensionEnabled());
    m_ui->checkUnwantedFolder->setChecked(session->isUnwantedFolderEnabled());
    m_ui->checkRecursiveDownload->setChecked(pref->isRecursiveDownloadEnabled());

    m_ui->comboSavingMode->setCurrentIndex(!session->isAutoTMMDisabledByDefault());
    m_ui->comboTorrentCategoryChanged->setCurrentIndex(session->isDisableAutoTMMWhenCategoryChanged());
    m_ui->comboCategoryChanged->setCurrentIndex(session->isDisableAutoTMMWhenCategorySavePathChanged());
    m_ui->comboCategoryDefaultPathChanged->setCurrentIndex(session->isDisableAutoTMMWhenDefaultSavePathChanged());

    m_ui->checkUseCategoryPaths->setChecked(session->useCategoryPathsInManualMode());

    m_ui->textSavePath->setDialogCaption(tr("Choose a save directory"));
    m_ui->textSavePath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->textSavePath->setSelectedPath(session->savePath());

    m_ui->checkUseDownloadPath->setChecked(session->isDownloadPathEnabled());
    m_ui->textDownloadPath->setDialogCaption(tr("Choose a save directory"));
    m_ui->textDownloadPath->setEnabled(m_ui->checkUseDownloadPath->isChecked());
    m_ui->textDownloadPath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->textDownloadPath->setSelectedPath(session->downloadPath());

    auto *watchedFoldersModel = new WatchedFoldersModel(TorrentFilesWatcher::instance(), this);
    connect(watchedFoldersModel, &QAbstractListModel::dataChanged, this, &ThisType::enableApplyButton);
    m_ui->scanFoldersView->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_ui->scanFoldersView->setModel(watchedFoldersModel);
    connect(m_ui->scanFoldersView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &ThisType::handleWatchedFolderViewSelectionChanged);
    connect(m_ui->scanFoldersView, &QTreeView::doubleClicked, this, &ThisType::editWatchedFolderOptions);

    m_ui->groupExcludedFileNames->setChecked(session->isExcludedFileNamesEnabled());
    m_ui->textExcludedFileNames->setPlainText(session->excludedFileNames().join(u'\n'));
    m_ui->checkExcludeFilesWithoutExtension->setChecked(session->isExcludeFilesWithoutExtensionEnabled());

    m_ui->groupMailNotification->setChecked(pref->isMailNotificationEnabled());
    m_ui->senderEmailTxt->setText(pref->getMailNotificationSender());
    m_ui->senderEmailTxt->setToolTip(tr("Provide the sending email address."));
    m_ui->lineEditDestEmail->setText(pref->getMailNotificationEmail());
    m_ui->lineEditDestEmail->setToolTip(tr("Provide the recipient email address or addresses.")
        + u"\n\n"
        + tr("Separate multiple emails with a semicolon.")
        + u"\n"
        + tr("Separate multiple email addresses within each email with a comma.")
        + u"\n\n"
        + tr("Example:")
        + u"\n"
        + tr("a@x.com;b@y.com,c@z.com - send two emails: the first to just a@x.com, the second to both b@y.com and c@z.com")
        + u"\n\n"
        + tr("Note: b@y.com & c@z.com will both see each other's email addresses, whereas a@x.com will not see them nor be seen."));
    m_ui->lineEditSMTPServer->setText(pref->getMailNotificationSMTP());
    m_ui->lineEditSMTPServer->setToolTip(tr("Provide the SMTP server address for sending email notifications.")
        + u"\n\n"
        + tr("The server address can be entered either as a DNS name or an IP address (DNS name recommended).")
        + u"\n"
        + tr("To manually specify the server port, add a colon and then the port number to the end.")
        + u"\n\n"
        + tr("Example:")
        + u"\n"
        + tr("smtp.example.com:465 - connect to server smtp.example.com on port 465"));
    m_ui->comboSMTPEncryption->setToolTip(u"<html><body>"
        + u"<p>%1</p>"_s.arg(tr("Select the encryption type used when sending SMTP emails"))
        + u"<p>"
        + u"<b>%1</b>: %2<br>"_s.arg(tr("None"), tr("no encryption used when sending emails"))
        + u"<b>%1</b> <em>[%2] : [%3]</em>"_s.arg(tr("(last choice if no other option)"), tr("Default port"), QString::number(Net::SMTP_DEFAULT_PORT))
        + u"</p>"
        + u"<p>"
        + u"<b>%1</b>: %2<br>"_s.arg(tr("STARTTLS"), tr("use STARTTLS encryption when sending emails"))
        + u"<b>%1</b> <em>[%2] : [%3]</em>"_s.arg(tr("(alternative choice if supported)"), tr("Default port"), QString::number(Net::SMTP_DEFAULT_PORT_STARTTLS))
        + u"</p>"
        + u"<p>"
        + u"<b>%1</b>: %2<br>"_s.arg(tr("SMTPS"), tr("use SMTPS encryption when sending emails"))
        + u"<b>%1</b> <em>[%2] : [%3]</em>"_s.arg(tr("(best choice if supported)"), tr("Default port"), QString::number(Net::SMTP_DEFAULT_PORT_SSL))
        + u"</p>"
        + u"</body></html>");
    m_ui->comboSMTPEncryption->addItem(tr("None"), QVariant::fromValue(Net::SMTPEncryptionType::None));
    m_ui->comboSMTPEncryption->addItem(tr("STARTTLS"), QVariant::fromValue(Net::SMTPEncryptionType::STARTTLS));
    m_ui->comboSMTPEncryption->addItem(tr("SMTPS"), QVariant::fromValue(Net::SMTPEncryptionType::SMTPS));
    m_ui->comboSMTPEncryption->setCurrentIndex(m_ui->comboSMTPEncryption->findData(QVariant::fromValue(pref->getMailNotificationSMTPEncryptionType())));
    changeSMTPEncryptionPortInfoLabel();
    m_ui->groupMailNotifAuth->setChecked(pref->getMailNotificationSMTPAuth());
    m_ui->mailNotifUsername->setText(pref->getMailNotificationSMTPUsername());

    m_ui->groupBoxRunOnAdded->setChecked(pref->isAutoRunOnTorrentAddedEnabled());
    m_ui->groupBoxRunOnFinished->setChecked(pref->isAutoRunOnTorrentFinishedEnabled());
    m_ui->lineEditRunOnAdded->setText(pref->getAutoRunOnTorrentAddedProgram());
    m_ui->lineEditRunOnFinished->setText(pref->getAutoRunOnTorrentFinishedProgram());
#if defined(Q_OS_WIN)
    m_ui->autoRunConsole->setChecked(pref->isAutoRunConsoleEnabled());
#else
    m_ui->autoRunConsole->hide();
#endif
    const auto autoRunStr = u"%1\n    %2\n    %3\n    %4\n    %5\n    %6\n    %7\n    %8\n    %9\n    %10\n    %11\n    %12\n    %13\n    %14\n%15"_s
        .arg(tr("Supported parameters (case sensitive):")
            , tr("%N: Torrent name")
            , tr("%L: Category")
            , tr("%G: Tags (separated by comma)")
            , tr("%F: Content path (same as root path for multifile torrent)")
            , tr("%R: Root path (first torrent subdirectory path)")
            , tr("%D: Save path")
            , tr("%C: Number of files")
            , tr("%Z: Torrent size (bytes)"))
        .arg(tr("%T: Current tracker")
            , tr("%I: Info hash v1 (or '-' if unavailable)")
            , tr("%J: Info hash v2 (or '-' if unavailable)")
            , tr("%K: Torrent ID (either sha-1 info hash for v1 torrent or truncated sha-256 info hash for v2/hybrid torrent)")
            , tr("%M: Comment")
            , tr("Tip: Encapsulate parameter with quotation marks to avoid text being cut off at whitespace (e.g., \"%N\")"));
    m_ui->labelAutoRunParam->setText(autoRunStr);

    connect(m_ui->checkAdditionDialog, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkAdditionDialogFront, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->contentLayoutComboBox, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkAddToQueueTop, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkAddStopped, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkAddStopped, &QAbstractButton::toggled, this, [this](const bool checked)
    {
        m_ui->stopConditionLabel->setEnabled(!checked);
        m_ui->stopConditionComboBox->setEnabled(!checked);
    });
    connect(m_ui->stopConditionComboBox, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkMergeTrackers, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkConfirmMergeTrackers, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->backupDirCheckBox, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->backupDirCheckBox, &QAbstractButton::toggled, m_ui->backupDirPathEdit, &QWidget::setEnabled);
    connect(m_ui->finishedBackupDirCheckBox, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->finishedBackupDirCheckBox, &QAbstractButton::toggled, m_ui->finishedBackupDirPathEdit, &QWidget::setEnabled);
    connect(m_ui->backupDirPathEdit, &FileSystemPathEdit::selectedPathChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->finishedBackupDirPathEdit, &FileSystemPathEdit::selectedPathChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->removeBackupTorrentFileCheckBox, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->deleteTorrentBox, &QGroupBox::toggled, m_ui->deleteTorrentWarningIcon, &QWidget::setVisible);
    connect(m_ui->deleteTorrentBox, &QGroupBox::toggled, m_ui->deleteTorrentWarningLabel, &QWidget::setVisible);
    connect(m_ui->deleteTorrentBox, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->deleteCancelledTorrentBox, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->checkPreallocateAll, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkAppendqB, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkUnwantedFolder, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkRecursiveDownload, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->comboSavingMode, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboTorrentCategoryChanged, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboCategoryChanged, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboCategoryDefaultPathChanged, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkUseCategoryPaths, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->textSavePath, &FileSystemPathEdit::selectedPathChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->textDownloadPath, &FileSystemPathEdit::selectedPathChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkUseDownloadPath, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkUseDownloadPath, &QAbstractButton::toggled, m_ui->textDownloadPath, &QWidget::setEnabled);

    connect(m_ui->addWatchedFolderButton, &QAbstractButton::clicked, this, &ThisType::enableApplyButton);

    connect(m_ui->groupExcludedFileNames, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textExcludedFileNames, &QPlainTextEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkExcludeFilesWithoutExtension, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->removeWatchedFolderButton, &QAbstractButton::clicked, this, &ThisType::enableApplyButton);

    connect(m_ui->groupMailNotification, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->senderEmailTxt, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->lineEditDestEmail, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->lineEditSMTPServer, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboSMTPEncryption, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboSMTPEncryption, qComboBoxCurrentIndexChanged, this, &ThisType::changeSMTPEncryptionPortInfoLabel);
    connect(m_ui->groupMailNotifAuth, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->mailNotifUsername, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->mailNotifPassword, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->sendTestEmail, &QPushButton::clicked, this, [this]
    {
        app()->sendTestEmail();
        QMessageBox::information(this, tr("Test email"), tr("Attempted to send test email.\nCheck your inbox to confirm success.\nCheck the Execution Log for errors."));
    });

    connect(m_ui->groupBoxRunOnAdded, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->lineEditRunOnAdded, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->groupBoxRunOnFinished, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->lineEditRunOnFinished, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->autoRunConsole, &QCheckBox::toggled, this, &ThisType::enableApplyButton);
}

void OptionsDialog::saveDownloadsTabOptions() const
{
    auto *pref = Preferences::instance();
    auto *session = BitTorrent::Session::instance();

    pref->setAddNewTorrentDialogEnabled(useAdditionDialog());
    pref->setAddNewTorrentDialogTopLevel(m_ui->checkAdditionDialogFront->isChecked());

    session->setTorrentContentLayout(static_cast<BitTorrent::TorrentContentLayout>(m_ui->contentLayoutComboBox->currentIndex()));

    session->setAddTorrentToQueueTop(m_ui->checkAddToQueueTop->isChecked());
    session->setAddTorrentStopped(addTorrentsStopped());
    session->setTorrentStopCondition(m_ui->stopConditionComboBox->currentData().value<BitTorrent::Torrent::StopCondition>());

    session->setTorrentFileBackupEnabled(m_ui->backupDirCheckBox->isChecked());
    session->setTorrentBackupDirectory(m_ui->backupDirPathEdit->selectedPath());
    session->setFinishedTorrentBackupDirectoryEnabled(m_ui->finishedBackupDirCheckBox->isChecked());
    session->setFinishedTorrentBackupDirectory(m_ui->finishedBackupDirPathEdit->selectedPath());
    session->setRemoveTorrentFileBackup(m_ui->removeBackupTorrentFileCheckBox->isChecked());

    TorrentFileGuard::setAutoDeleteMode(!m_ui->deleteTorrentBox->isChecked() ? TorrentFileGuard::Never
            : !m_ui->deleteCancelledTorrentBox->isChecked() ? TorrentFileGuard::IfAdded
            : TorrentFileGuard::Always);

    session->setMergeTrackersEnabled(m_ui->checkMergeTrackers->isChecked());
    if (m_ui->checkConfirmMergeTrackers->isEnabled())
        pref->setConfirmMergeTrackers(m_ui->checkConfirmMergeTrackers->isChecked());

    session->setPreallocationEnabled(preAllocateAllFiles());
    session->setAppendExtensionEnabled(m_ui->checkAppendqB->isChecked());
    session->setUnwantedFolderEnabled(m_ui->checkUnwantedFolder->isChecked());
    pref->setRecursiveDownloadEnabled(m_ui->checkRecursiveDownload->isChecked());

    session->setAutoTMMDisabledByDefault(m_ui->comboSavingMode->currentIndex() == 0);
    session->setDisableAutoTMMWhenCategoryChanged(m_ui->comboTorrentCategoryChanged->currentIndex() == 1);
    session->setDisableAutoTMMWhenCategorySavePathChanged(m_ui->comboCategoryChanged->currentIndex() == 1);
    session->setDisableAutoTMMWhenDefaultSavePathChanged(m_ui->comboCategoryDefaultPathChanged->currentIndex() == 1);

    session->setUseCategoryPathsInManualMode(m_ui->checkUseCategoryPaths->isChecked());

    session->setSavePath(Path(m_ui->textSavePath->selectedPath()));
    session->setDownloadPathEnabled(m_ui->checkUseDownloadPath->isChecked());
    session->setDownloadPath(m_ui->textDownloadPath->selectedPath());

    auto *watchedFoldersModel = static_cast<WatchedFoldersModel *>(m_ui->scanFoldersView->model());
    watchedFoldersModel->apply();

    session->setExcludedFileNamesEnabled(m_ui->groupExcludedFileNames->isChecked());
    session->setExcludedFileNames(m_ui->textExcludedFileNames->toPlainText().split(u'\n', Qt::SkipEmptyParts));
    session->setExcludeFilesWithoutExtensionEnabled(m_ui->checkExcludeFilesWithoutExtension->isChecked());

    pref->setMailNotificationEnabled(m_ui->groupMailNotification->isChecked());
    pref->setMailNotificationSender(m_ui->senderEmailTxt->text());
    pref->setMailNotificationEmail(m_ui->lineEditDestEmail->text());
    pref->setMailNotificationSMTP(m_ui->lineEditSMTPServer->text());
    pref->setMailNotificationSMTPEncryptionType(m_ui->comboSMTPEncryption->currentData().value<Net::SMTPEncryptionType>());
    pref->setMailNotificationSMTPAuth(m_ui->groupMailNotifAuth->isChecked());
    pref->setMailNotificationSMTPUsername(m_ui->mailNotifUsername->text());
    if (const QString password = m_ui->mailNotifPassword->text(); !password.isEmpty())
        pref->setMailNotificationSMTPPassword(password);

    pref->setAutoRunOnTorrentAddedEnabled(m_ui->groupBoxRunOnAdded->isChecked());
    pref->setAutoRunOnTorrentAddedProgram(m_ui->lineEditRunOnAdded->text().trimmed());
    pref->setAutoRunOnTorrentFinishedEnabled(m_ui->groupBoxRunOnFinished->isChecked());
    pref->setAutoRunOnTorrentFinishedProgram(m_ui->lineEditRunOnFinished->text().trimmed());
#if defined(Q_OS_WIN)
    pref->setAutoRunConsoleEnabled(m_ui->autoRunConsole->isChecked());
#endif
}

void OptionsDialog::loadConnectionTabOptions()
{
    const auto *session = BitTorrent::Session::instance();

    m_ui->comboProtocol->setCurrentIndex(static_cast<int>(session->btProtocol()));
    m_ui->spinPort->setValue(session->port());
    m_ui->checkUPnP->setChecked(Net::PortForwarder::instance()->isEnabled());

    int intValue = session->maxConnections();
    if (intValue > 0)
    {
        // enable
        m_ui->checkMaxConnections->setChecked(true);
        m_ui->spinMaxConnec->setEnabled(true);
        m_ui->spinMaxConnec->setValue(intValue);
    }
    else
    {
        // disable
        m_ui->checkMaxConnections->setChecked(false);
        m_ui->spinMaxConnec->setEnabled(false);
    }
    intValue = session->maxConnectionsPerTorrent();
    if (intValue > 0)
    {
        // enable
        m_ui->checkMaxConnectionsPerTorrent->setChecked(true);
        m_ui->spinMaxConnecPerTorrent->setEnabled(true);
        m_ui->spinMaxConnecPerTorrent->setValue(intValue);
    }
    else
    {
        // disable
        m_ui->checkMaxConnectionsPerTorrent->setChecked(false);
        m_ui->spinMaxConnecPerTorrent->setEnabled(false);
    }
    intValue = session->maxUploads();
    if (intValue > 0)
    {
        // enable
        m_ui->checkMaxUploads->setChecked(true);
        m_ui->spinMaxUploads->setEnabled(true);
        m_ui->spinMaxUploads->setValue(intValue);
    }
    else
    {
        // disable
        m_ui->checkMaxUploads->setChecked(false);
        m_ui->spinMaxUploads->setEnabled(false);
    }
    intValue = session->maxUploadsPerTorrent();
    if (intValue > 0)
    {
        // enable
        m_ui->checkMaxUploadsPerTorrent->setChecked(true);
        m_ui->spinMaxUploadsPerTorrent->setEnabled(true);
        m_ui->spinMaxUploadsPerTorrent->setValue(intValue);
    }
    else
    {
        // disable
        m_ui->checkMaxUploadsPerTorrent->setChecked(false);
        m_ui->spinMaxUploadsPerTorrent->setEnabled(false);
    }

#if defined(QBT_USES_LIBTORRENT2) && TORRENT_USE_I2P
    m_ui->textI2PHost->setText(session->I2PAddress());
    m_ui->spinI2PPort->setValue(session->I2PPort());
    m_ui->checkI2PMixed->setChecked(session->I2PMixedMode());
    m_ui->groupI2P->setChecked(session->isI2PEnabled());
#if LIBTORRENT_VERSION_NUM >= 20100
    m_ui->checkI2PPeX->setChecked(session->isI2PPeXEnabled());
#else
    m_ui->checkI2PPeX->hide();
#endif // LIBTORRENT_VERSION_NUM >= 20100
#else
    m_ui->groupI2P->hide();
#endif

    const auto *proxyConfigManager = Net::ProxyConfigurationManager::instance();
    const Net::ProxyConfiguration proxyConf = proxyConfigManager->proxyConfiguration();

    m_ui->comboProxyType->addItem(tr("(None)"), QVariant::fromValue(Net::ProxyType::None));
    m_ui->comboProxyType->addItem(tr("SOCKS4"), QVariant::fromValue(Net::ProxyType::SOCKS4));
    m_ui->comboProxyType->addItem(tr("SOCKS5"), QVariant::fromValue(Net::ProxyType::SOCKS5));
    m_ui->comboProxyType->addItem(tr("HTTP"), QVariant::fromValue(Net::ProxyType::HTTP));
    m_ui->comboProxyType->setCurrentIndex(m_ui->comboProxyType->findData(QVariant::fromValue(proxyConf.type)));
    adjustProxyOptions();

    m_ui->textProxyIP->setText(proxyConf.ip);
    m_ui->spinProxyPort->setValue(proxyConf.port);
    m_ui->textProxyUsername->setText(proxyConf.username);
    m_ui->checkProxyAuth->setChecked(proxyConf.authEnabled);
    m_ui->checkProxyHostnameLookup->setChecked(proxyConf.hostnameLookupEnabled);

    m_ui->checkProxyPeerConnections->setChecked(session->isProxyPeerConnectionsEnabled());
    m_ui->checkProxyBitTorrent->setChecked(Preferences::instance()->useProxyForBT());
    m_ui->checkProxyRSS->setChecked(Preferences::instance()->useProxyForRSS());
    m_ui->checkProxyMisc->setChecked(Preferences::instance()->useProxyForGeneralPurposes());

    m_ui->checkIPFilter->setChecked(session->isIPFilteringEnabled());
    m_ui->textFilterPath->setDialogCaption(tr("Choose an IP filter file"));
    m_ui->textFilterPath->setEnabled(m_ui->checkIPFilter->isChecked());
    m_ui->textFilterPath->setFileNameFilter(tr("All supported filters") + u" (*.dat *.p2p *.p2b);;.dat (*.dat);;.p2p (*.p2p);;.p2b (*.p2b)");
    m_ui->textFilterPath->setSelectedPath(session->IPFilterFile());

    m_ui->IpFilterRefreshBtn->setIcon(UIThemeManager::instance()->getIcon(u"view-refresh"_s));
    m_ui->IpFilterRefreshBtn->setEnabled(m_ui->checkIPFilter->isChecked());
    m_ui->checkIpFilterTrackers->setChecked(session->isTrackerFilteringEnabled());

    connect(m_ui->comboProtocol, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinPort, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkUPnP, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->checkMaxConnections, &QAbstractButton::toggled, m_ui->spinMaxConnec, &QWidget::setEnabled);
    connect(m_ui->checkMaxConnections, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkMaxConnectionsPerTorrent, &QAbstractButton::toggled, m_ui->spinMaxConnecPerTorrent, &QWidget::setEnabled);
    connect(m_ui->checkMaxConnectionsPerTorrent, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkMaxUploads, &QAbstractButton::toggled, m_ui->spinMaxUploads, &QWidget::setEnabled);
    connect(m_ui->checkMaxUploads, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkMaxUploadsPerTorrent, &QAbstractButton::toggled, m_ui->spinMaxUploadsPerTorrent, &QWidget::setEnabled);
    connect(m_ui->checkMaxUploadsPerTorrent, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxConnec, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxConnecPerTorrent, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxUploads, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxUploadsPerTorrent, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->comboProxyType, qComboBoxCurrentIndexChanged, this, &ThisType::adjustProxyOptions);
    connect(m_ui->comboProxyType, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->textProxyIP, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinProxyPort, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);

#if defined(QBT_USES_LIBTORRENT2) && TORRENT_USE_I2P
    connect(m_ui->textI2PHost, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinI2PPort, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkI2PMixed, &QCheckBox::toggled, this, &ThisType::enableApplyButton);
#if LIBTORRENT_VERSION_NUM >= 20100
    connect(m_ui->checkI2PPeX, &QCheckBox::toggled, this, &ThisType::enableApplyButton);
#endif // LIBTORRENT_VERSION_NUM >= 20100
    connect(m_ui->groupI2P, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
#endif

    connect(m_ui->checkProxyBitTorrent, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkProxyBitTorrent, &QGroupBox::toggled, this, &ThisType::adjustProxyOptions);
    connect(m_ui->checkProxyPeerConnections, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkProxyHostnameLookup, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkProxyRSS, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkProxyMisc, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->checkProxyAuth, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textProxyUsername, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->textProxyPassword, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkIPFilter, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkIPFilter, &QAbstractButton::toggled, m_ui->textFilterPath, &QWidget::setEnabled);
    connect(m_ui->checkIPFilter, &QAbstractButton::toggled, m_ui->IpFilterRefreshBtn, &QWidget::setEnabled);
    connect(m_ui->textFilterPath, &FileSystemPathEdit::selectedPathChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkIpFilterTrackers, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
}

void OptionsDialog::saveConnectionTabOptions() const
{
    auto *session = BitTorrent::Session::instance();

    session->setBTProtocol(static_cast<BitTorrent::BTProtocol>(m_ui->comboProtocol->currentIndex()));
    session->setPort(getPort());
    Net::PortForwarder::instance()->setEnabled(isUPnPEnabled());

    session->setMaxConnections(getMaxConnections());
    session->setMaxConnectionsPerTorrent(getMaxConnectionsPerTorrent());
    session->setMaxUploads(getMaxUploads());
    session->setMaxUploadsPerTorrent(getMaxUploadsPerTorrent());

#if defined(QBT_USES_LIBTORRENT2) && TORRENT_USE_I2P
    session->setI2PEnabled(m_ui->groupI2P->isChecked());
    session->setI2PAddress(m_ui->textI2PHost->text().trimmed());
    session->setI2PPort(m_ui->spinI2PPort->value());
    session->setI2PMixedMode(m_ui->checkI2PMixed->isChecked());
#if LIBTORRENT_VERSION_NUM >= 20100
    session->setI2PPeXEnabled(m_ui->checkI2PPeX->isChecked());
#endif // LIBTORRENT_VERSION_NUM >= 20100
#endif

    auto *proxyConfigManager = Net::ProxyConfigurationManager::instance();
    Net::ProxyConfiguration proxyConf = proxyConfigManager->proxyConfiguration();
    proxyConf.type = getProxyType();
    proxyConf.ip = getProxyIp();
    proxyConf.port = getProxyPort();
    proxyConf.authEnabled = m_ui->checkProxyAuth->isChecked();
    proxyConf.username = getProxyUsername();
    if (const QString password = getProxyPassword(); !password.isEmpty())
        proxyConf.password = password;
    proxyConf.hostnameLookupEnabled = m_ui->checkProxyHostnameLookup->isChecked();
    proxyConfigManager->setProxyConfiguration(proxyConf);

    Preferences::instance()->setUseProxyForBT(m_ui->checkProxyBitTorrent->isChecked());
    Preferences::instance()->setUseProxyForRSS(m_ui->checkProxyRSS->isChecked());
    Preferences::instance()->setUseProxyForGeneralPurposes(m_ui->checkProxyMisc->isChecked());

    session->setProxyPeerConnectionsEnabled(m_ui->checkProxyPeerConnections->isChecked());

    // IPFilter
    session->setIPFilteringEnabled(isIPFilteringEnabled());
    session->setTrackerFilteringEnabled(m_ui->checkIpFilterTrackers->isChecked());
    session->setIPFilterFile(m_ui->textFilterPath->selectedPath());
}

void OptionsDialog::loadSpeedTabOptions()
{
    const auto *pref = Preferences::instance();
    const auto *session = BitTorrent::Session::instance();

    m_ui->labelGlobalRate->setPixmap(UIThemeManager::instance()->getScaledPixmap(u"slow_off"_s, Utils::Gui::mediumIconSize(this).height()));
    m_ui->spinUploadLimit->setValue(session->globalUploadSpeedLimit() / 1024);
    m_ui->spinDownloadLimit->setValue(session->globalDownloadSpeedLimit() / 1024);

    m_ui->labelAltRate->setPixmap(UIThemeManager::instance()->getScaledPixmap(u"slow"_s, Utils::Gui::mediumIconSize(this).height()));
    m_ui->spinUploadLimitAlt->setValue(session->altGlobalUploadSpeedLimit() / 1024);
    m_ui->spinDownloadLimitAlt->setValue(session->altGlobalDownloadSpeedLimit() / 1024);

    m_ui->comboBoxScheduleDays->addItems(translatedWeekdayNames());

    m_ui->groupBoxSchedule->setChecked(session->isBandwidthSchedulerEnabled());
    m_ui->timeEditScheduleFrom->setTime(pref->getSchedulerStartTime());
    m_ui->timeEditScheduleTo->setTime(pref->getSchedulerEndTime());
    m_ui->comboBoxScheduleDays->setCurrentIndex(static_cast<int>(pref->getSchedulerDays()));

    m_ui->checkLimituTPConnections->setChecked(session->isUTPRateLimited());
    m_ui->checkLimitTransportOverhead->setChecked(session->includeOverheadInLimits());
    m_ui->checkLimitLocalPeerRate->setChecked(!session->ignoreLimitsOnLAN());

#ifdef Q_OS_MACOS
    m_ui->checkShowSpeedInDock->setChecked(pref->isSpeedInDockEnabled());
    m_ui->checkShowMenuBarIcon->setChecked(pref->isMacOSMenuBarIconEnabled());
#else
    m_ui->checkShowSpeedInDock->hide();
    m_ui->checkShowMenuBarIcon->hide();
#endif

    connect(m_ui->spinUploadLimit, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinDownloadLimit, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->spinUploadLimitAlt, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinDownloadLimitAlt, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->groupBoxSchedule, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->timeEditScheduleFrom, &QDateTimeEdit::timeChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->timeEditScheduleTo, &QDateTimeEdit::timeChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->comboBoxScheduleDays, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkLimituTPConnections, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkLimitTransportOverhead, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkLimitLocalPeerRate, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

#ifdef Q_OS_MACOS
    connect(m_ui->checkShowSpeedInDock, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkShowMenuBarIcon, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
#endif
}

void OptionsDialog::saveSpeedTabOptions() const
{
    auto *pref = Preferences::instance();
    auto *session = BitTorrent::Session::instance();

    session->setGlobalUploadSpeedLimit(m_ui->spinUploadLimit->value() * 1024);
    session->setGlobalDownloadSpeedLimit(m_ui->spinDownloadLimit->value() * 1024);

    session->setAltGlobalUploadSpeedLimit(m_ui->spinUploadLimitAlt->value() * 1024);
    session->setAltGlobalDownloadSpeedLimit(m_ui->spinDownloadLimitAlt->value() * 1024);

    session->setBandwidthSchedulerEnabled(m_ui->groupBoxSchedule->isChecked());
    pref->setSchedulerStartTime(m_ui->timeEditScheduleFrom->time());
    pref->setSchedulerEndTime(m_ui->timeEditScheduleTo->time());
    pref->setSchedulerDays(static_cast<Scheduler::Days>(m_ui->comboBoxScheduleDays->currentIndex()));

    session->setUTPRateLimited(m_ui->checkLimituTPConnections->isChecked());
    session->setIncludeOverheadInLimits(m_ui->checkLimitTransportOverhead->isChecked());
    session->setIgnoreLimitsOnLAN(!m_ui->checkLimitLocalPeerRate->isChecked());

#ifdef Q_OS_MACOS
    pref->setSpeedInDockEnabled(m_ui->checkShowSpeedInDock->isChecked());
    pref->setMacOSMenuBarIconEnabled(m_ui->checkShowMenuBarIcon->isChecked());
#endif
}

void OptionsDialog::loadBittorrentTabOptions()
{
    const auto *session = BitTorrent::Session::instance();

    m_ui->checkDHT->setChecked(session->isDHTEnabled());
    m_ui->checkPeX->setChecked(session->isPeXEnabled());
    m_ui->checkLSD->setChecked(session->isLSDEnabled());
    m_ui->comboEncryption->setCurrentIndex(session->encryption());
    m_ui->checkAnonymousMode->setChecked(session->isAnonymousModeEnabled());

    m_ui->spinBoxMaxActiveCheckingTorrents->setValue(session->maxActiveCheckingTorrents());

    m_ui->checkEnableQueueing->setChecked(session->isQueueingSystemEnabled());
    m_ui->spinMaxActiveDownloads->setValue(session->maxActiveDownloads());
    m_ui->spinMaxActiveUploads->setValue(session->maxActiveUploads());
    m_ui->spinMaxActiveTorrents->setValue(session->maxActiveTorrents());

    m_ui->checkIgnoreSlowTorrentsForQueueing->setChecked(session->ignoreSlowTorrentsForQueueing());
    const QString slowTorrentsExplanation = u"<html><body><p>"
            + tr("A torrent will be considered slow if its download and upload rates stay below these values for \"Torrent inactivity timer\" seconds")
            + u"</p></body></html>";
    m_ui->labelDownloadRateForSlowTorrents->setToolTip(slowTorrentsExplanation);
    m_ui->labelUploadRateForSlowTorrents->setToolTip(slowTorrentsExplanation);
    m_ui->labelSlowTorrentInactivityTimer->setToolTip(slowTorrentsExplanation);
    m_ui->spinDownloadRateForSlowTorrents->setValue(session->downloadRateForSlowTorrents());
    m_ui->spinUploadRateForSlowTorrents->setValue(session->uploadRateForSlowTorrents());
    m_ui->spinSlowTorrentsInactivityTimer->setValue(session->slowTorrentsInactivityTimer());

    m_ui->spinMaxRatio->setMaximum(std::numeric_limits<int>::max());

    const BitTorrent::ShareLimits &shareLimits = session->shareLimits();
    if (shareLimits.ratioLimit >= 0.)
    {
        // Enable
        m_ui->checkMaxRatio->setChecked(true);
        m_ui->spinMaxRatio->setEnabled(true);
        m_ui->spinMaxRatio->setValue(shareLimits.ratioLimit);
    }
    else
    {
        // Disable
        m_ui->checkMaxRatio->setChecked(false);
        m_ui->spinMaxRatio->setEnabled(false);
    }
    if (shareLimits.seedingTimeLimit >= 0)
    {
        // Enable
        m_ui->checkMaxSeedingMinutes->setChecked(true);
        m_ui->spinMaxSeedingMinutes->setEnabled(true);
        m_ui->spinMaxSeedingMinutes->setValue(shareLimits.seedingTimeLimit);
    }
    else
    {
        // Disable
        m_ui->checkMaxSeedingMinutes->setChecked(false);
        m_ui->spinMaxSeedingMinutes->setEnabled(false);
    }
    if (shareLimits.inactiveSeedingTimeLimit >= 0)
    {
        // Enable
        m_ui->checkMaxInactiveSeedingMinutes->setChecked(true);
        m_ui->spinMaxInactiveSeedingMinutes->setEnabled(true);
        m_ui->spinMaxInactiveSeedingMinutes->setValue(shareLimits.inactiveSeedingTimeLimit);
    }
    else
    {
        // Disable
        m_ui->checkMaxInactiveSeedingMinutes->setChecked(false);
        m_ui->spinMaxInactiveSeedingMinutes->setEnabled(false);
    }
    m_ui->comboRatioLimitAct->setEnabled((shareLimits.ratioLimit >= 0.) || (shareLimits.seedingTimeLimit >= 0) || (shareLimits.inactiveSeedingTimeLimit >= 0));

    const QHash<BitTorrent::ShareLimitAction, int> actIndex =
    {
        {BitTorrent::ShareLimitAction::Stop, 0},
        {BitTorrent::ShareLimitAction::Remove, 1},
        {BitTorrent::ShareLimitAction::RemoveWithContent, 2},
        {BitTorrent::ShareLimitAction::EnableSuperSeeding, 3}
    };
    m_ui->comboRatioLimitAct->setCurrentIndex(actIndex.value(shareLimits.action));

    if (shareLimits.mode == BitTorrent::ShareLimitsMode::MatchAll)
        m_ui->radioButtonShareLimitsModeAll->setChecked(true);
    else
        m_ui->radioButtonShareLimitsModeAny->setChecked(true);

    m_ui->checkEnableAddTrackers->setChecked(session->isAddTrackersEnabled());
    m_ui->textTrackers->setPlainText(session->additionalTrackers());

    m_ui->checkAddTrackersFromURL->setChecked(session->isAddTrackersFromURLEnabled());
    m_ui->textTrackersURL->setText(session->additionalTrackersURL());
    m_ui->textTrackersFromURL->setPlainText(session->additionalTrackersFromURL());

    connect(m_ui->checkDHT, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkPeX, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkLSD, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->comboEncryption, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkAnonymousMode, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);

    connect(m_ui->spinBoxMaxActiveCheckingTorrents, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkEnableQueueing, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxActiveDownloads, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxActiveUploads, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxActiveTorrents, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkIgnoreSlowTorrentsForQueueing, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->spinDownloadRateForSlowTorrents, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinUploadRateForSlowTorrents, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinSlowTorrentsInactivityTimer, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkMaxRatio, &QAbstractButton::toggled, m_ui->spinMaxRatio, &QWidget::setEnabled);
    connect(m_ui->checkMaxRatio, &QAbstractButton::toggled, this, &ThisType::toggleComboRatioLimitAct);
    connect(m_ui->checkMaxRatio, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxRatio, &QDoubleSpinBox::valueChanged,this, &ThisType::enableApplyButton);
    connect(m_ui->radioButtonShareLimitsModeAny, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkMaxSeedingMinutes, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkMaxSeedingMinutes, &QAbstractButton::toggled, m_ui->spinMaxSeedingMinutes, &QWidget::setEnabled);
    connect(m_ui->checkMaxSeedingMinutes, &QAbstractButton::toggled, this, &ThisType::toggleComboRatioLimitAct);
    connect(m_ui->checkMaxSeedingMinutes, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxSeedingMinutes, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkMaxInactiveSeedingMinutes, &QAbstractButton::toggled, m_ui->spinMaxInactiveSeedingMinutes, &QWidget::setEnabled);
    connect(m_ui->checkMaxInactiveSeedingMinutes, &QAbstractButton::toggled, this, &ThisType::toggleComboRatioLimitAct);
    connect(m_ui->checkMaxInactiveSeedingMinutes, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->spinMaxInactiveSeedingMinutes, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkEnableAddTrackers, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textTrackers, &QPlainTextEdit::textChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkAddTrackersFromURL, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textTrackersURL, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
}

void OptionsDialog::saveBittorrentTabOptions() const
{
    auto *session = BitTorrent::Session::instance();

    session->setDHTEnabled(isDHTEnabled());
    session->setPeXEnabled(m_ui->checkPeX->isChecked());
    session->setLSDEnabled(isLSDEnabled());
    session->setEncryption(getEncryptionSetting());
    session->setAnonymousModeEnabled(m_ui->checkAnonymousMode->isChecked());

    session->setMaxActiveCheckingTorrents(m_ui->spinBoxMaxActiveCheckingTorrents->value());
    // Queueing system
    session->setQueueingSystemEnabled(isQueueingSystemEnabled());
    session->setMaxActiveDownloads(m_ui->spinMaxActiveDownloads->value());
    session->setMaxActiveUploads(m_ui->spinMaxActiveUploads->value());
    session->setMaxActiveTorrents(m_ui->spinMaxActiveTorrents->value());
    session->setIgnoreSlowTorrentsForQueueing(m_ui->checkIgnoreSlowTorrentsForQueueing->isChecked());
    session->setDownloadRateForSlowTorrents(m_ui->spinDownloadRateForSlowTorrents->value());
    session->setUploadRateForSlowTorrents(m_ui->spinUploadRateForSlowTorrents->value());
    session->setSlowTorrentsInactivityTimer(m_ui->spinSlowTorrentsInactivityTimer->value());

    const QList<BitTorrent::ShareLimitAction> actIndex =
    {
        BitTorrent::ShareLimitAction::Stop,
        BitTorrent::ShareLimitAction::Remove,
        BitTorrent::ShareLimitAction::RemoveWithContent,
        BitTorrent::ShareLimitAction::EnableSuperSeeding
    };
    session->setShareLimits({
        .ratioLimit = getMaxRatio(),
        .seedingTimeLimit = getMaxSeedingMinutes(),
        .inactiveSeedingTimeLimit = getMaxInactiveSeedingMinutes(),
        .mode = (m_ui->radioButtonShareLimitsModeAll->isChecked() ? BitTorrent::ShareLimitsMode::MatchAll : BitTorrent::ShareLimitsMode::MatchAny),
        .action = actIndex.value(m_ui->comboRatioLimitAct->currentIndex())
    });

    session->setAddTrackersEnabled(m_ui->checkEnableAddTrackers->isChecked());
    session->setAdditionalTrackers(m_ui->textTrackers->toPlainText());

    session->setAddTrackersFromURLEnabled(m_ui->checkAddTrackersFromURL->isChecked());
    session->setAdditionalTrackersURL(m_ui->textTrackersURL->text());
}

void OptionsDialog::loadRSSTabOptions()
{
    const auto *rssSession = RSS::Session::instance();
    const auto *autoDownloader = RSS::AutoDownloader::instance();

    m_ui->checkRSSEnable->setChecked(rssSession->isProcessingEnabled());
    m_ui->spinRSSRefreshInterval->setValue(rssSession->refreshInterval());
    m_ui->spinRSSFetchDelay->setValue(rssSession->fetchDelay().count());
    m_ui->spinRSSMaxArticlesPerFeed->setValue(rssSession->maxArticlesPerFeed());
    m_ui->checkRSSAutoDownloaderEnable->setChecked(autoDownloader->isProcessingEnabled());
    m_ui->textSmartEpisodeFilters->setPlainText(autoDownloader->smartEpisodeFilters().join(u'\n'));
    m_ui->checkSmartFilterDownloadRepacks->setChecked(autoDownloader->downloadRepacks());

    connect(m_ui->checkRSSEnable, &QCheckBox::toggled, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->checkRSSAutoDownloaderEnable, &QCheckBox::toggled, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->btnEditRules, &QPushButton::clicked, this, [this]()
    {
        auto *downloader = new AutomatedRssDownloader(this);
        downloader->setAttribute(Qt::WA_DeleteOnClose);
        downloader->open();
    });
    connect(m_ui->textSmartEpisodeFilters, &QPlainTextEdit::textChanged, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->checkSmartFilterDownloadRepacks, &QCheckBox::toggled, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->spinRSSRefreshInterval, qSpinBoxValueChanged, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->spinRSSFetchDelay, qSpinBoxValueChanged, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->spinRSSMaxArticlesPerFeed, qSpinBoxValueChanged, this, &OptionsDialog::enableApplyButton);
}

void OptionsDialog::saveRSSTabOptions() const
{
    auto *rssSession = RSS::Session::instance();
    auto *autoDownloader = RSS::AutoDownloader::instance();

    rssSession->setProcessingEnabled(m_ui->checkRSSEnable->isChecked());
    rssSession->setRefreshInterval(m_ui->spinRSSRefreshInterval->value());
    rssSession->setFetchDelay(std::chrono::seconds(m_ui->spinRSSFetchDelay->value()));
    rssSession->setMaxArticlesPerFeed(m_ui->spinRSSMaxArticlesPerFeed->value());
    autoDownloader->setProcessingEnabled(m_ui->checkRSSAutoDownloaderEnable->isChecked());
    autoDownloader->setSmartEpisodeFilters(m_ui->textSmartEpisodeFilters->toPlainText().split(u'\n', Qt::SkipEmptyParts));
    autoDownloader->setDownloadRepacks(m_ui->checkSmartFilterDownloadRepacks->isChecked());
}

void OptionsDialog::loadSearchTabOptions()
{
    const auto *pref = Preferences::instance();

    m_ui->groupStoreSearchJobs->setChecked(pref->storeSearchJobs());
    m_ui->checkStoreSearchJobResults->setChecked(pref->storeSearchJobResults());
    m_ui->searchHistoryLengthSpinBox->setValue(pref->searchHistoryLength());
    m_ui->checkCloseSearchTabWithMiddleClick->setChecked(pref->closeSearchTabWithMiddleClick());

    connect(m_ui->groupStoreSearchJobs, &QGroupBox::toggled, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->checkStoreSearchJobResults, &QCheckBox::toggled, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->searchHistoryLengthSpinBox, qSpinBoxValueChanged, this, &OptionsDialog::enableApplyButton);
    connect(m_ui->checkCloseSearchTabWithMiddleClick, &QCheckBox::toggled, this, &OptionsDialog::enableApplyButton);
}

void OptionsDialog::saveSearchTabOptions() const
{
    auto *pref = Preferences::instance();

    pref->setStoreSearchJobs(m_ui->groupStoreSearchJobs->isChecked());
    pref->setStoreSearchJobResults(m_ui->checkStoreSearchJobResults->isChecked());
    pref->setSearchHistoryLength(m_ui->searchHistoryLengthSpinBox->value());
    pref->setCloseSearchTabWithMiddleClick(m_ui->checkCloseSearchTabWithMiddleClick->isChecked());
}

#ifndef DISABLE_WEBUI
void OptionsDialog::loadWebUITabOptions()
{
    const auto *pref = Preferences::instance();

    m_ui->textWebUIHttpsCert->setMode(FileSystemPathEdit::Mode::FileOpen);
    m_ui->textWebUIHttpsCert->setFileNameFilter(tr("Certificate") + u" (*.cer *.crt *.pem)");
    m_ui->textWebUIHttpsCert->setDialogCaption(tr("Select certificate"));
    m_ui->textWebUIHttpsKey->setMode(FileSystemPathEdit::Mode::FileOpen);
    m_ui->textWebUIHttpsKey->setFileNameFilter(tr("Private key") + u" (*.key *.pem)");
    m_ui->textWebUIHttpsKey->setDialogCaption(tr("Select private key"));
    m_ui->textWebUIRootFolder->setMode(FileSystemPathEdit::Mode::DirectoryOpen);
    m_ui->textWebUIRootFolder->setDialogCaption(tr("Choose Alternative UI files location"));

    if (app()->webUI()->isErrored())
        m_ui->labelWebUIError->setText(tr("WebUI configuration failed. Reason: %1").arg(app()->webUI()->errorMessage()));
    else
        m_ui->labelWebUIError->hide();

    m_ui->checkWebUI->setChecked(pref->isWebUIEnabled());
    m_ui->textWebUIAddress->setText(pref->getWebUIAddress());
    m_ui->spinWebUIPort->setValue(pref->getWebUIPort());
    m_ui->checkWebUIUPnP->setChecked(pref->useUPnPForWebUIPort());
    m_ui->checkWebUIHttps->setChecked(pref->isWebUIHttpsEnabled());
    webUIHttpsCertChanged(pref->getWebUIHttpsCertificatePath());
    webUIHttpsKeyChanged(pref->getWebUIHttpsKeyPath());
    m_ui->textWebUIUsername->setText(pref->getWebUIUsername());

    // API Key
    if (const QString apiKey = pref->getWebUIApiKey(); Utils::APIKey::isValid(apiKey))
        m_currentAPIKey = apiKey;
    else
        m_currentAPIKey.clear();
    setupWebUIAPIKey();

    m_ui->checkBypassLocalAuth->setChecked(!pref->isWebUILocalAuthEnabled());
    m_ui->checkBypassAuthSubnetWhitelist->setChecked(pref->isWebUIAuthSubnetWhitelistEnabled());
    m_ui->IPSubnetWhitelistButton->setEnabled(m_ui->checkBypassAuthSubnetWhitelist->isChecked());
    m_ui->spinBanCounter->setValue(pref->getWebUIMaxAuthFailCount());
    m_ui->spinBanDuration->setValue(pref->getWebUIBanDuration().count());
    m_ui->spinSessionTimeout->setValue(pref->getWebUISessionTimeout());
    m_ui->spinBoxWebUISessionsCountLimit->setValue(pref->getWebUISessionsCountLimit());
    // Alternative UI
    m_ui->groupAltWebUI->setChecked(pref->isAltWebUIEnabled());
    m_ui->textWebUIRootFolder->setSelectedPath(pref->getWebUIRootFolder());
    // Security
    m_ui->checkClickjacking->setChecked(pref->isWebUIClickjackingProtectionEnabled());
    m_ui->checkCSRFProtection->setChecked(pref->isWebUICSRFProtectionEnabled());
    m_ui->checkSecureCookie->setChecked(pref->isWebUISecureCookieEnabled());
    m_ui->groupHostHeaderValidation->setChecked(pref->isWebUIHostHeaderValidationEnabled());
    m_ui->textServerDomains->setText(pref->getServerDomains());
    // Custom HTTP headers
    m_ui->groupWebUIAddCustomHTTPHeaders->setChecked(pref->isWebUICustomHTTPHeadersEnabled());
    m_ui->textWebUICustomHTTPHeaders->setPlainText(pref->getWebUICustomHTTPHeaders());
    // Reverse proxy
    m_ui->groupEnableReverseProxySupport->setChecked(pref->isWebUIReverseProxySupportEnabled());
    m_ui->textTrustedReverseProxiesList->setText(pref->getWebUITrustedReverseProxiesList());
    // DynDNS
    m_ui->checkDynDNS->setChecked(pref->isDynDNSEnabled());
    m_ui->comboDNSService->setCurrentIndex(static_cast<int>(pref->getDynDNSService()));
    m_ui->domainNameTxt->setText(pref->getDynDomainName());
    m_ui->DNSUsernameTxt->setText(pref->getDynDNSUsername());

    connect(m_ui->checkWebUI, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textWebUIAddress, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinWebUIPort, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->checkWebUIUPnP, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkWebUIHttps, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textWebUIHttpsCert, &FileSystemPathLineEdit::selectedPathChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->textWebUIHttpsCert, &FileSystemPathLineEdit::selectedPathChanged, this, &OptionsDialog::webUIHttpsCertChanged);
    connect(m_ui->textWebUIHttpsKey, &FileSystemPathLineEdit::selectedPathChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->textWebUIHttpsKey, &FileSystemPathLineEdit::selectedPathChanged, this, &OptionsDialog::webUIHttpsKeyChanged);

    connect(m_ui->textWebUIUsername, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->textWebUIPassword, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->btnWebUIAPIKeyCopy, &QPushButton::clicked, this, &ThisType::onBtnWebUIAPIKeyCopyClicked);
    connect(m_ui->btnWebUIAPIKeyRotate, &QPushButton::clicked, this, &ThisType::onBtnWebUIAPIKeyRotateClicked);
    connect(m_ui->btnWebUIAPIKeyDelete, &QPushButton::clicked, this, &ThisType::onBtnWebUIAPIKeyDeleteClicked);

    connect(m_ui->checkBypassLocalAuth, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkBypassAuthSubnetWhitelist, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkBypassAuthSubnetWhitelist, &QAbstractButton::toggled, m_ui->IPSubnetWhitelistButton, &QWidget::setEnabled);
    connect(m_ui->spinBanCounter, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinBanDuration, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinSessionTimeout, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->spinBoxWebUISessionsCountLimit, qSpinBoxValueChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->groupAltWebUI, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textWebUIRootFolder, &FileSystemPathLineEdit::selectedPathChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkClickjacking, &QCheckBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkCSRFProtection, &QCheckBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->checkSecureCookie, &QCheckBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->groupHostHeaderValidation, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textServerDomains, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->groupWebUIAddCustomHTTPHeaders, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textWebUICustomHTTPHeaders, &QPlainTextEdit::textChanged, this, &OptionsDialog::enableApplyButton);

    connect(m_ui->groupEnableReverseProxySupport, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->textTrustedReverseProxiesList, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);

    connect(m_ui->checkDynDNS, &QGroupBox::toggled, this, &ThisType::enableApplyButton);
    connect(m_ui->comboDNSService, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->domainNameTxt, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->DNSUsernameTxt, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
    connect(m_ui->DNSPasswordTxt, &QLineEdit::textChanged, this, &ThisType::enableApplyButton);
}

void OptionsDialog::saveWebUITabOptions() const
{
    auto *pref = Preferences::instance();

    const bool webUIEnabled = isWebUIEnabled();

    pref->setWebUIEnabled(webUIEnabled);
    pref->setWebUIAddress(m_ui->textWebUIAddress->text());
    pref->setWebUIPort(m_ui->spinWebUIPort->value());
    pref->setUPnPForWebUIPort(m_ui->checkWebUIUPnP->isChecked());
    pref->setWebUIHttpsEnabled(m_ui->checkWebUIHttps->isChecked());
    pref->setWebUIHttpsCertificatePath(m_ui->textWebUIHttpsCert->selectedPath());
    pref->setWebUIHttpsKeyPath(m_ui->textWebUIHttpsKey->selectedPath());
    pref->setWebUIMaxAuthFailCount(m_ui->spinBanCounter->value());
    pref->setWebUIBanDuration(std::chrono::seconds {m_ui->spinBanDuration->value()});
    pref->setWebUISessionTimeout(m_ui->spinSessionTimeout->value());
    pref->setWebUISessionsCountLimit(m_ui->spinBoxWebUISessionsCountLimit->value());
    // Authentication
    if (const QString username = webUIUsername(); isValidWebUIUsernameLength(username) && isValidWebUIUsernameCharacterSet(username))
        pref->setWebUIUsername(username);
    if (const QString password = webUIPassword(); isValidWebUIPasswordLength(password))
        pref->setWebUIPassword(Utils::Password::PBKDF2::generate(password));
    pref->setWebUILocalAuthEnabled(!m_ui->checkBypassLocalAuth->isChecked());
    pref->setWebUIAuthSubnetWhitelistEnabled(m_ui->checkBypassAuthSubnetWhitelist->isChecked());
    // Alternative UI
    pref->setAltWebUIEnabled(m_ui->groupAltWebUI->isChecked());
    pref->setWebUIRootFolder(m_ui->textWebUIRootFolder->selectedPath());
    // Security
    pref->setWebUIClickjackingProtectionEnabled(m_ui->checkClickjacking->isChecked());
    pref->setWebUICSRFProtectionEnabled(m_ui->checkCSRFProtection->isChecked());
    pref->setWebUISecureCookieEnabled(m_ui->checkSecureCookie->isChecked());
    pref->setWebUIHostHeaderValidationEnabled(m_ui->groupHostHeaderValidation->isChecked());
    pref->setServerDomains(m_ui->textServerDomains->text());
    // Custom HTTP headers
    pref->setWebUICustomHTTPHeadersEnabled(m_ui->groupWebUIAddCustomHTTPHeaders->isChecked());
    pref->setWebUICustomHTTPHeaders(m_ui->textWebUICustomHTTPHeaders->toPlainText());
    // Reverse proxy
    pref->setWebUIReverseProxySupportEnabled(m_ui->groupEnableReverseProxySupport->isChecked());
    pref->setWebUITrustedReverseProxiesList(m_ui->textTrustedReverseProxiesList->text());
    // DynDNS
    pref->setDynDNSEnabled(m_ui->checkDynDNS->isChecked());
    pref->setDynDNSService(static_cast<DNS::Service>(m_ui->comboDNSService->currentIndex()));
    pref->setDynDomainName(m_ui->domainNameTxt->text());
    pref->setDynDNSUsername(m_ui->DNSUsernameTxt->text());
    if (const QString password = m_ui->DNSPasswordTxt->text(); !password.isEmpty())
        pref->setDynDNSPassword(password);
}

void OptionsDialog::onBtnWebUIAPIKeyCopyClicked()
{
    if (!m_currentAPIKey.isEmpty())
        QApplication::clipboard()->setText(m_currentAPIKey);
}

void OptionsDialog::onBtnWebUIAPIKeyRotateClicked()
{
    const QString title = m_currentAPIKey.isEmpty()
        ? tr("Generate API key")
        : tr("Rotate API key");
    const QString message = m_currentAPIKey.isEmpty()
        ? tr("Generate an API key? This key can be used to interact with qBittorrent's API.")
        : tr("Rotate this API key? The current key will immediately stop working and a new key will be generated.");

    const QMessageBox::StandardButton button = QMessageBox::question(
        this, title, message, (QMessageBox::Yes | QMessageBox::No), QMessageBox::No);

    if (button == QMessageBox::Yes)
    {
        m_currentAPIKey = Utils::APIKey::generate();
        setupWebUIAPIKey();

        auto *preferences = Preferences::instance();
        preferences->setWebUIApiKey(m_currentAPIKey);
        preferences->apply();
    }
}

void OptionsDialog::onBtnWebUIAPIKeyDeleteClicked()
{
    const QString title = tr("Delete API key");
    const QString message = tr("Delete this API key? The current key will immediately stop working.");
    const QMessageBox::StandardButton button = QMessageBox::question(
        this, title, message, (QMessageBox::Yes | QMessageBox::No), QMessageBox::No);

    if (button == QMessageBox::Yes)
    {
        m_currentAPIKey.clear();
        setupWebUIAPIKey();

        auto *preferences = Preferences::instance();
        preferences->setWebUIApiKey(m_currentAPIKey);
        preferences->apply();
    }
}

void OptionsDialog::setupWebUIAPIKey()
{
    if (Utils::APIKey::isValid(m_currentAPIKey))
    {
        m_ui->textWebUIAPIKey->setText(maskAPIKey(m_currentAPIKey));
        m_ui->textWebUIAPIKey->setEnabled(true);
        m_ui->btnWebUIAPIKeyCopy->setEnabled(true);
        m_ui->btnWebUIAPIKeyRotate->setToolTip(tr("Rotate API key"));
        m_ui->btnWebUIAPIKeyDelete->setEnabled(true);
    }
    else
    {
        m_ui->textWebUIAPIKey->clear();
        m_ui->textWebUIAPIKey->setEnabled(false);
        m_ui->btnWebUIAPIKeyCopy->setEnabled(false);
        m_ui->btnWebUIAPIKeyRotate->setToolTip(tr("Generate API key"));
        m_ui->btnWebUIAPIKeyDelete->setEnabled(false);
    }
}
#endif // DISABLE_WEBUI

void OptionsDialog::initializeLanguageCombo()
{
    // List language files
    const QStringList langFiles = QDir(u":/lang"_s).entryList({u"qbittorrent_*.qm"_s}, QDir::Files, QDir::Name);
    for (const QString &langFile : langFiles)
    {
        const QString langCode = QStringView(langFile).sliced(12).chopped(3).toString(); // remove "qbittorrent_" and ".qm"
        m_ui->comboLanguage->addItem(Utils::Misc::languageToLocalizedString(langCode), langCode);
    }
}

void OptionsDialog::changePage(QListWidgetItem *current, QListWidgetItem *previous)
{
    if (!current)
        current = previous;
    const int row = m_ui->tabSelection->row(current);
    m_ui->tabOption->setCurrentIndex(row);
    if (m_modernLayoutActive)
        syncModernNavigation(row);
}

void OptionsDialog::loadSplitterState()
{
    if (m_modernLayoutActive)
        return;

    // width has been modified, use height as width reference instead
    const int width = m_ui->tabSelection->item(TAB_UI)->sizeHint().height() * 2;
    const QStringList defaultSizes = {QString::number(width), QString::number(m_ui->hsplitter->width() - width)};

    QList<int> splitterSizes;
    for (const QString &string : asConst(m_storeHSplitterSize.get(defaultSizes)))
        splitterSizes.append(string.toInt());

    m_ui->hsplitter->setSizes(splitterSizes);
}

void OptionsDialog::showEvent(QShowEvent *e)
{
    QDialog::showEvent(e);

    loadSplitterState();
    if (m_modernLayoutActive)
    {
        fitProxyCredentialLayout();
        packModernSettingsLayout();
    }
    Utils::Gui::constrainToScreen(this);
}

void OptionsDialog::saveOptions() const
{
    auto *pref = Preferences::instance();

    saveBehaviorTabOptions();
    saveDownloadsTabOptions();
    saveConnectionTabOptions();
    saveSpeedTabOptions();
    saveBittorrentTabOptions();
    saveRSSTabOptions();
    saveSearchTabOptions();
#ifndef DISABLE_WEBUI
    saveWebUITabOptions();
#endif
    m_advancedSettings->saveAdvancedSettings();

    // Assume that user changed multiple settings
    // so it's best to save immediately
    pref->apply();
}

bool OptionsDialog::isIPFilteringEnabled() const
{
    return m_ui->checkIPFilter->isChecked();
}

Net::ProxyType OptionsDialog::getProxyType() const
{
    return m_ui->comboProxyType->currentData().value<Net::ProxyType>();
}

int OptionsDialog::getPort() const
{
    return m_ui->spinPort->value();
}

void OptionsDialog::on_randomButton_clicked()
{
    // Range [1024: 65535]
    m_ui->spinPort->setValue(Utils::Random::rand(1024, 65535));
}

int OptionsDialog::getEncryptionSetting() const
{
    return m_ui->comboEncryption->currentIndex();
}

int OptionsDialog::getMaxActiveDownloads() const
{
    return m_ui->spinMaxActiveDownloads->value();
}

int OptionsDialog::getMaxActiveUploads() const
{
    return m_ui->spinMaxActiveUploads->value();
}

int OptionsDialog::getMaxActiveTorrents() const
{
    return m_ui->spinMaxActiveTorrents->value();
}

bool OptionsDialog::isQueueingSystemEnabled() const
{
    return m_ui->checkEnableQueueing->isChecked();
}

bool OptionsDialog::isDHTEnabled() const
{
    return m_ui->checkDHT->isChecked();
}

bool OptionsDialog::isLSDEnabled() const
{
    return m_ui->checkLSD->isChecked();
}

bool OptionsDialog::isUPnPEnabled() const
{
    return m_ui->checkUPnP->isChecked();
}

// Return Share ratio
qreal OptionsDialog::getMaxRatio() const
{
    if (m_ui->checkMaxRatio->isChecked())
        return m_ui->spinMaxRatio->value();
    return -1;
}

// Return Seeding Minutes
int OptionsDialog::getMaxSeedingMinutes() const
{
    if (m_ui->checkMaxSeedingMinutes->isChecked())
        return m_ui->spinMaxSeedingMinutes->value();
    return -1;
}

// Return Inactive Seeding Minutes
int OptionsDialog::getMaxInactiveSeedingMinutes() const
{
    return m_ui->checkMaxInactiveSeedingMinutes->isChecked()
        ? m_ui->spinMaxInactiveSeedingMinutes->value()
        : -1;
}

// Return max connections number
int OptionsDialog::getMaxConnections() const
{
    if (!m_ui->checkMaxConnections->isChecked())
        return -1;

    return m_ui->spinMaxConnec->value();
}

int OptionsDialog::getMaxConnectionsPerTorrent() const
{
    if (!m_ui->checkMaxConnectionsPerTorrent->isChecked())
        return -1;

    return m_ui->spinMaxConnecPerTorrent->value();
}

int OptionsDialog::getMaxUploads() const
{
    if (!m_ui->checkMaxUploads->isChecked())
        return -1;

    return m_ui->spinMaxUploads->value();
}

int OptionsDialog::getMaxUploadsPerTorrent() const
{
    if (!m_ui->checkMaxUploadsPerTorrent->isChecked())
        return -1;

    return m_ui->spinMaxUploadsPerTorrent->value();
}

void OptionsDialog::on_buttonBox_accepted()
{
    if (m_applyButton->isEnabled())
    {
        if (!applySettings())
            return;

        m_applyButton->setEnabled(false);
    }

    accept();
}

bool OptionsDialog::applySettings()
{
    if (!schedTimesOk())
    {
        m_ui->tabSelection->setCurrentRow(TAB_SPEED);
        return false;
    }
#ifndef DISABLE_WEBUI
    if (isWebUIEnabled() && !webUIAuthenticationOk())
    {
        m_ui->tabSelection->setCurrentRow(TAB_WEBUI);
        return false;
    }
    if (!isAlternativeWebUIPathValid())
    {
        m_ui->tabSelection->setCurrentRow(TAB_WEBUI);
        return false;
    }
#endif

    saveOptions();
    return true;
}

void OptionsDialog::on_buttonBox_rejected()
{
    reject();
}

bool OptionsDialog::useAdditionDialog() const
{
    return m_ui->checkAdditionDialog->isChecked();
}

void OptionsDialog::enableApplyButton()
{
    m_applyButton->setEnabled(true);
}

void OptionsDialog::toggleComboRatioLimitAct()
{
    // Verify if the share action button must be enabled
    m_ui->comboRatioLimitAct->setEnabled(m_ui->checkMaxRatio->isChecked() || m_ui->checkMaxSeedingMinutes->isChecked() || m_ui->checkMaxInactiveSeedingMinutes->isChecked());
}

void OptionsDialog::adjustProxyOptions()
{
    const auto currentProxyType = m_ui->comboProxyType->currentData().value<Net::ProxyType>();
    const bool isAuthSupported = ((currentProxyType == Net::ProxyType::SOCKS5)
            || (currentProxyType == Net::ProxyType::HTTP));

    m_ui->checkProxyAuth->setEnabled(isAuthSupported);

    if (currentProxyType == Net::ProxyType::None)
    {
        m_ui->labelProxyTypeUnavailable->setVisible(false);

        m_ui->lblProxyIP->setEnabled(false);
        m_ui->textProxyIP->setEnabled(false);
        m_ui->lblProxyPort->setEnabled(false);
        m_ui->spinProxyPort->setEnabled(false);

        m_ui->checkProxyHostnameLookup->setEnabled(false);
        m_ui->checkProxyRSS->setEnabled(false);
        m_ui->checkProxyMisc->setEnabled(false);
        m_ui->checkProxyBitTorrent->setEnabled(false);
        m_ui->checkProxyPeerConnections->setEnabled(false);
    }
    else
    {
        m_ui->lblProxyIP->setEnabled(true);
        m_ui->textProxyIP->setEnabled(true);
        m_ui->lblProxyPort->setEnabled(true);
        m_ui->spinProxyPort->setEnabled(true);

        m_ui->checkProxyBitTorrent->setEnabled(true);
        m_ui->checkProxyPeerConnections->setEnabled(true);

        if (currentProxyType == Net::ProxyType::SOCKS4)
        {
            m_ui->labelProxyTypeUnavailable->setVisible(true);

            m_ui->checkProxyHostnameLookup->setEnabled(false);
            m_ui->checkProxyRSS->setEnabled(false);
            m_ui->checkProxyMisc->setEnabled(false);
        }
        else
        {
            // SOCKS5 or HTTP
            m_ui->labelProxyTypeUnavailable->setVisible(false);

            m_ui->checkProxyHostnameLookup->setEnabled(true);
            m_ui->checkProxyRSS->setEnabled(true);
            m_ui->checkProxyMisc->setEnabled(true);
        }
    }
}

void OptionsDialog::changeSMTPEncryptionPortInfoLabel()
{
    const Net::SMTPEncryptionType encryptionType = m_ui->comboSMTPEncryption->currentData().value<Net::SMTPEncryptionType>();
    int port = 0;
    switch (encryptionType)
    {
    case Net::SMTPEncryptionType::None:
        port = Net::SMTP_DEFAULT_PORT;
        break;
    case Net::SMTPEncryptionType::STARTTLS:
        port = Net::SMTP_DEFAULT_PORT_STARTTLS;
        break;
    case Net::SMTPEncryptionType::SMTPS:
        port = Net::SMTP_DEFAULT_PORT_SSL;
        break;
    }
    m_ui->labelSMTPEncryptionPortInfo->setText(tr("Default port: %1").arg(QString::number(port)));
}

bool OptionsDialog::isSplashScreenDisabled() const
{
    return !m_ui->checkShowSplash->isChecked();
}

void OptionsDialog::initializeStyleCombo()
{
#ifdef Q_OS_WIN
    m_ui->labelStyleHint->setText(tr("%1 is recommended for best compatibility with Windows dark mode"
            , "Fusion is recommended for best compatibility with Windows dark mode").arg(u"Fusion"_s));
#else
    m_ui->labelStyleHint->hide();
    m_ui->layoutStyle->removeWidget(m_ui->labelStyleHint);
#endif

    m_ui->comboStyle->addItem(tr("System", "System default Qt style"), u"system"_s);
    m_ui->comboStyle->setItemData(0, tr("Let Qt decide the style for this system"), Qt::ToolTipRole);
    m_ui->comboStyle->insertSeparator(1);

    QStringList styleNames = QStyleFactory::keys();
    std::ranges::sort(styleNames, Utils::Compare::NaturalLessThan<Qt::CaseInsensitive>());
    for (const QString &styleName : asConst(styleNames))
        m_ui->comboStyle->addItem(styleName, styleName);

    const QString prefStyleName = Preferences::instance()->getStyle();
    const QString selectedStyleName = prefStyleName.isEmpty() ? QApplication::style()->name() : prefStyleName;
    const int styleIndex = m_ui->comboStyle->findData(selectedStyleName, Qt::UserRole, Qt::MatchFixedString);
    m_ui->comboStyle->setCurrentIndex(std::max(0, styleIndex));
}

void OptionsDialog::initializeColorSchemeOptions()
{
    m_ui->comboColorScheme->addItem(tr("Dark", "Dark color scheme"), QVariant::fromValue(ColorScheme::Dark));
    m_ui->comboColorScheme->addItem(tr("Light", "Light color scheme"), QVariant::fromValue(ColorScheme::Light));
    m_ui->comboColorScheme->addItem(tr("System", "System color scheme"), QVariant::fromValue(ColorScheme::System));
    m_ui->comboColorScheme->setCurrentIndex(m_ui->comboColorScheme->findData(QVariant::fromValue(UIThemeManager::instance()->colorScheme())));
}

#ifdef Q_OS_WIN
bool OptionsDialog::WinStartup() const
{
    return m_ui->checkStartup->isChecked();
}
#endif

bool OptionsDialog::preAllocateAllFiles() const
{
    return m_ui->checkPreallocateAll->isChecked();
}

bool OptionsDialog::addTorrentsStopped() const
{
    return m_ui->checkAddStopped->isChecked();
}

// Proxy settings
bool OptionsDialog::isProxyEnabled() const
{
    return m_ui->comboProxyType->currentIndex();
}

QString OptionsDialog::getProxyIp() const
{
    return m_ui->textProxyIP->text().trimmed();
}

unsigned short OptionsDialog::getProxyPort() const
{
    return m_ui->spinProxyPort->value();
}

QString OptionsDialog::getProxyUsername() const
{
    return m_ui->textProxyUsername->text().trimmed();
}

QString OptionsDialog::getProxyPassword() const
{
    return m_ui->textProxyPassword->text().trimmed();
}

// Locale Settings
QString OptionsDialog::getLocale() const
{
    return m_ui->comboLanguage->itemData(m_ui->comboLanguage->currentIndex(), Qt::UserRole).toString();
}

void OptionsDialog::setLocale(const QString &localeStr)
{
    QString name;
    if (localeStr.startsWith(u"eo", Qt::CaseInsensitive))
    {
        name = u"eo"_s;
    }
    else if (localeStr.startsWith(u"ltg", Qt::CaseInsensitive))
    {
        name = u"ltg"_s;
    }
    else
    {
        QLocale locale(localeStr);
        if (locale.language() == QLocale::Uzbek)
            name = u"uz@Latn"_s;
        else if (locale.language() == QLocale::Azerbaijani)
            name = u"az@latin"_s;
        else if ((locale.language() == QLocale::Serbian) && localeStr.contains(u"latin", Qt::CaseInsensitive))
            name = u"sr@latin"_s;
        else
            name = locale.name();
    }
    // Attempt to find exact match
    int index = m_ui->comboLanguage->findData(name, Qt::UserRole);
    if (index < 0)
    {
        //Attempt to find a language match without a country
        const qsizetype pos = name.indexOf(u'_');
        if (pos > -1)
        {
            const QString lang = name.first(pos);
            index = m_ui->comboLanguage->findData(lang, Qt::UserRole);
        }
    }
    if (index < 0)
    {
        // Unrecognized, use US English
        index = m_ui->comboLanguage->findData(u"en"_s, Qt::UserRole);
        Q_ASSERT(index >= 0);
    }
    m_ui->comboLanguage->setCurrentIndex(index);
}

void OptionsDialog::on_addWatchedFolderButton_clicked()
{
    Preferences *const pref = Preferences::instance();
    const Path dir {QFileDialog::getExistingDirectory(
                this, tr("Select folder to monitor"), pref->getScanDirsLastPath().parentPath().toString())};
    if (dir.isEmpty())
        return;

    auto *dialog = new WatchedFolderOptionsDialog({}, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog, dir, pref]()
    {
        try
        {
            auto *watchedFoldersModel = static_cast<WatchedFoldersModel *>(m_ui->scanFoldersView->model());
            watchedFoldersModel->addFolder(dir, dialog->watchedFolderOptions());

            pref->setScanDirsLastPath(dir);

            for (int i = 0; i < watchedFoldersModel->columnCount(); ++i)
                m_ui->scanFoldersView->resizeColumnToContents(i);

            enableApplyButton();
        }
        catch (const RuntimeError &err)
        {
            QMessageBox::critical(this, tr("Adding entry failed"), err.message());
        }
    });

    dialog->open();
}

void OptionsDialog::on_editWatchedFolderButton_clicked()
{
    const QModelIndex selected
        = m_ui->scanFoldersView->selectionModel()->selectedIndexes().at(0);

    editWatchedFolderOptions(selected);
}

void OptionsDialog::on_removeWatchedFolderButton_clicked()
{
    const QModelIndexList selected
        = m_ui->scanFoldersView->selectionModel()->selectedIndexes();

    for (const QModelIndex &index : selected)
        m_ui->scanFoldersView->model()->removeRow(index.row());
}

void OptionsDialog::handleWatchedFolderViewSelectionChanged()
{
    const QModelIndexList selectedIndexes = m_ui->scanFoldersView->selectionModel()->selectedIndexes();
    m_ui->removeWatchedFolderButton->setEnabled(!selectedIndexes.isEmpty());
    m_ui->editWatchedFolderButton->setEnabled(selectedIndexes.count() == 1);
}

void OptionsDialog::editWatchedFolderOptions(const QModelIndex &index)
{
    if (!index.isValid())
        return;

    auto *watchedFoldersModel = static_cast<WatchedFoldersModel *>(m_ui->scanFoldersView->model());
    auto *dialog = new WatchedFolderOptionsDialog(watchedFoldersModel->folderOptions(index.row()), this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog, index, watchedFoldersModel]()
    {
        if (index.isValid())
        {
            // The index could be invalidated while the dialog was displayed,
            // for example, if you deleted the folder using the Web API.
            watchedFoldersModel->setFolderOptions(index.row(), dialog->watchedFolderOptions());
            enableApplyButton();
        }
    });

    dialog->open();
}

// Return Filter object to apply to BT session
Path OptionsDialog::getFilter() const
{
    return m_ui->textFilterPath->selectedPath();
}

#ifndef DISABLE_WEBUI
void OptionsDialog::webUIHttpsCertChanged(const Path &path)
{
    const auto readResult = Utils::IO::readFile(path, Utils::Net::MAX_SSL_FILE_SIZE);
    const bool isCertValid = Utils::Net::isSSLCertificatesValid(readResult.value_or(QByteArray()));

    m_ui->textWebUIHttpsCert->setSelectedPath(path);
    m_ui->lblSslCertStatus->setPixmap(UIThemeManager::instance()->getScaledPixmap(
        (isCertValid ? u"security-high"_s : u"security-low"_s), 24));
}

void OptionsDialog::webUIHttpsKeyChanged(const Path &path)
{
    const auto readResult = Utils::IO::readFile(path, Utils::Net::MAX_SSL_FILE_SIZE);
    const bool isKeyValid = !Utils::SSLKey::load(readResult.value_or(QByteArray())).isNull();

    m_ui->textWebUIHttpsKey->setSelectedPath(path);
    m_ui->lblSslKeyStatus->setPixmap(UIThemeManager::instance()->getScaledPixmap(
        (isKeyValid ? u"security-high"_s : u"security-low"_s), 24));
}

bool OptionsDialog::isWebUIEnabled() const
{
    return m_ui->checkWebUI->isChecked();
}

QString OptionsDialog::webUIUsername() const
{
    return m_ui->textWebUIUsername->text();
}

QString OptionsDialog::webUIPassword() const
{
    return m_ui->textWebUIPassword->text();
}

bool OptionsDialog::webUIAuthenticationOk()
{
    const QString username = webUIUsername();
    if (!isValidWebUIUsernameLength(username))
    {
        QMessageBox::warning(this, tr("Length Error"), tr("The WebUI username must be at least 3 characters long."));
        return false;
    }
    if (!isValidWebUIUsernameCharacterSet(username))
    {
        QMessageBox::warning(this, tr("Character Error"), tr("The WebUI username must not contain a colon."));
        return false;
    }

    const bool dontChangePassword = webUIPassword().isEmpty() && !Preferences::instance()->getWebUIPassword().isEmpty();
    if (!isValidWebUIPasswordLength(webUIPassword()) && !dontChangePassword)
    {
        QMessageBox::warning(this, tr("Length Error"), tr("The WebUI password must be at least 6 characters long."));
        return false;
    }
    return true;
}

bool OptionsDialog::isAlternativeWebUIPathValid()
{
    if (m_ui->groupAltWebUI->isChecked() && m_ui->textWebUIRootFolder->selectedPath().isEmpty())
    {
        QMessageBox::warning(this, tr("Location Error"), tr("The alternative WebUI files location cannot be blank."));
        return false;
    }
    return true;
}
#endif

void OptionsDialog::showConnectionTab()
{
    m_ui->tabSelection->setCurrentRow(TAB_CONNECTION);
}

void OptionsDialog::showSpeedWidgetSetting()
{
    m_ui->tabSelection->setCurrentRow(TAB_ADVANCED);
    m_advancedSettings->showSpeedWidgetSetting();
}

void OptionsDialog::showRSSTab()
{
    m_ui->tabSelection->setCurrentRow(TAB_RSS);
}

#ifndef DISABLE_WEBUI
void OptionsDialog::on_registerDNSBtn_clicked()
{
    const auto service = static_cast<DNS::Service>(m_ui->comboDNSService->currentIndex());
    QDesktopServices::openUrl(Net::DNSUpdater::getRegistrationUrl(service));
}
#endif

void OptionsDialog::on_IpFilterRefreshBtn_clicked()
{
    if (m_refreshingIpFilter) return;
    m_refreshingIpFilter = true;
    // Updating program preferences
    BitTorrent::Session *const session = BitTorrent::Session::instance();
    session->setIPFilteringEnabled(true);
    session->setIPFilterFile({}); // forcing Session reload filter file
    session->setIPFilterFile(getFilter());
    connect(session, &BitTorrent::Session::IPFilterParsed, this, &OptionsDialog::handleIPFilterParsed);
    setCursor(QCursor(Qt::WaitCursor));
}

void OptionsDialog::handleIPFilterParsed(bool error, int ruleCount)
{
    setCursor(QCursor(Qt::ArrowCursor));
    if (error)
        QMessageBox::warning(this, tr("Parsing error"), tr("Failed to parse the provided IP filter"));
    else
        QMessageBox::information(this, tr("Successfully refreshed"), tr("Successfully parsed the provided IP filter: %1 rules were applied.", "%1 is a number").arg(ruleCount));
    m_refreshingIpFilter = false;
    disconnect(BitTorrent::Session::instance(), &BitTorrent::Session::IPFilterParsed, this, &OptionsDialog::handleIPFilterParsed);
}

bool OptionsDialog::schedTimesOk()
{
    if (m_ui->timeEditScheduleFrom->time() == m_ui->timeEditScheduleTo->time())
    {
        QMessageBox::warning(this, tr("Time Error"), tr("The start time and the end time can't be the same."));
        return false;
    }
    return true;
}

void OptionsDialog::on_banListButton_clicked()
{
    auto *dialog = new BanListOptionsDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, &OptionsDialog::enableApplyButton);
    dialog->open();
}

void OptionsDialog::on_IPSubnetWhitelistButton_clicked()
{
    auto *dialog = new IPSubnetWhitelistOptionsDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, &OptionsDialog::enableApplyButton);
    dialog->open();
}

void OptionsDialog::setupModernAppearanceControls()
{
    QWidget *interfaceContainer = m_ui->checkUseCustomTheme ? m_ui->checkUseCustomTheme->parentWidget() : nullptr;
    auto *interfaceLayout = interfaceContainer ? qobject_cast<QVBoxLayout *>(interfaceContainer->layout()) : nullptr;
    if (!interfaceLayout)
        return;

    auto *modernGroup = new QGroupBox(tr("Modern Appearance"), interfaceContainer);
    auto *formLayout = new QFormLayout(modernGroup);
    formLayout->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    formLayout->setContentsMargins(0, 4, 0, 4);
    formLayout->setHorizontalSpacing(14);
    formLayout->setVerticalSpacing(8);

    m_checkModernTheme = new QCheckBox(tr("Use modern theme"), modernGroup);
    m_checkModernTheme->setToolTip(tr("Restart qBittorrent to apply layout changes."));
    m_comboModernAccent = new QComboBox(modernGroup);
    m_comboModernAccent->setFixedWidth(220);
    m_comboRowDensity = new QComboBox(modernGroup);
    m_comboRowDensity->setFixedWidth(220);

    for (const ModernTheme::AccentSpec &accent : ModernTheme::accents())
    {
        QPixmap swatch(12, 12);
        swatch.fill(accent.base);
        m_comboModernAccent->addItem(QIcon(swatch), accent.name, accent.id);
    }

    m_comboRowDensity->addItem(tr("Comfortable"), false);
    m_comboRowDensity->addItem(tr("Compact"), true);

    const auto *themeMgr = UIThemeManager::instance();
    m_checkModernTheme->setChecked(themeMgr->isModernThemeEnabled());
    if (const int idx = m_comboModernAccent->findData(themeMgr->modernAccentId()); idx >= 0)
        m_comboModernAccent->setCurrentIndex(idx);
    m_comboRowDensity->setCurrentIndex(themeMgr->isCompactRowDensity() ? 1 : 0);

    const auto updateEnabledState = [this]()
    {
        const bool enabled = m_checkModernTheme->isChecked() && !m_ui->checkUseCustomTheme->isChecked();
        m_comboModernAccent->setEnabled(enabled);
        m_comboRowDensity->setEnabled(enabled);
    };
    updateEnabledState();

    connect(m_checkModernTheme, &QAbstractButton::toggled, this, &ThisType::enableApplyButton);
    connect(m_checkModernTheme, &QAbstractButton::toggled, this, updateEnabledState);
    connect(m_ui->checkUseCustomTheme, &QGroupBox::toggled, this, updateEnabledState);
    connect(m_comboModernAccent, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);
    connect(m_comboRowDensity, qComboBoxCurrentIndexChanged, this, &ThisType::enableApplyButton);

    formLayout->addRow(m_checkModernTheme);
    auto *accentLbl = new QLabel(tr("Accent color:"), modernGroup);
    accentLbl->setMinimumWidth(130);
    accentLbl->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    auto *densityLbl = new QLabel(tr("Row density:"), modernGroup);
    densityLbl->setMinimumWidth(130);
    densityLbl->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    formLayout->addRow(accentLbl, m_comboModernAccent);
    formLayout->addRow(densityLbl, m_comboRowDensity);

    const int insertIdx = interfaceLayout->indexOf(m_ui->checkUseCustomTheme);
    if (insertIdx >= 0)
        interfaceLayout->insertWidget(insertIdx, modernGroup);
    else
        interfaceLayout->addWidget(modernGroup);
}

namespace
{
    struct ModernSettingsCategory
    {
        int titleTabIndex = -1; // -1 = General, -2 = Search / RSS
        QList<int> pageTabs;
    };

    QList<ModernSettingsCategory> modernSettingsCategories()
    {
        return {
            {-1, {0, 1}},         // General: Behavior + Downloads
            {2, {2, 3, 4}},       // Connection: Connection + Speed + BitTorrent
            {-2, {5, 6}},         // Search / RSS
#ifdef DISABLE_WEBUI
            {8, {8}}              // Advanced
#else
            {8, {7, 8}}           // Advanced: WebUI + Advanced
#endif
        };
    }

    int categoryForTab(const int tabIndex)
    {
        const auto categories = modernSettingsCategories();
        for (int c = 0; c < categories.size(); ++c)
        {
            if (categories[c].pageTabs.contains(tabIndex))
                return c;
        }
        return 0;
    }

    void expandPathEditor(FileSystemPathEdit *pathEdit, const int width = 460)
    {
        if (!pathEdit)
            return;

        // The path field must fill its control. A leading alignment on the
        // inner row leaves the editor at its size hint and clips the path.
        pathEdit->setFixedWidth(width);
        auto *layout = qobject_cast<QBoxLayout *>(pathEdit->layout());
        if (!layout)
            return;

        layout->setAlignment(Qt::Alignment());
        for (int idx = 0; idx < layout->count(); ++idx)
        {
            QWidget *widget = layout->itemAt(idx)->widget();
            if (!widget)
                continue;
            if (qobject_cast<QToolButton *>(widget))
            {
                layout->setStretch(idx, 0);
                continue;
            }
            layout->setStretch(idx, 1);
            widget->setMinimumWidth(0);
            widget->setMaximumWidth(QWIDGETSIZE_MAX);
            widget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            // Paths are left-to-right. Keep the start of the path visible.
            widget->setLayoutDirection(Qt::LeftToRight);
            if (auto *lineEdit = qobject_cast<QLineEdit *>(widget))
            {
                lineEdit->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
                // A long path leaves the cursor at the end, which hides the drive letter.
                lineEdit->setCursorPosition(0);
            }
        }
    }

    bool groupBoxMatchesQuery(const QGroupBox *box, const QString &query)
    {
        const QString savedTitle = box->property("_rtlSavedTitle").toString();
        const QString title = savedTitle.isEmpty() ? box->title() : savedTitle;
        if (title.contains(query, Qt::CaseInsensitive))
            return true;

        for (const QLabel *lbl : box->findChildren<QLabel *>())
        {
            if (lbl->text().contains(query, Qt::CaseInsensitive))
                return true;
        }
        for (const QAbstractButton *btn : box->findChildren<QAbstractButton *>())
        {
            if (btn->text().contains(query, Qt::CaseInsensitive))
                return true;
        }
        for (const QGroupBox *childBox : box->findChildren<QGroupBox *>())
        {
            const QString savedChildTitle = childBox->property("_rtlSavedTitle").toString();
            const QString childTitle = savedChildTitle.isEmpty() ? childBox->title() : savedChildTitle;
            if (childTitle.contains(query, Qt::CaseInsensitive))
                return true;
        }
        return false;
    }
}

void OptionsDialog::fitProxyCredentialLayout()
{
    // Pack credential labels against their fields. A stretched grid otherwise
    // centers the labels and pushes the fields to the far edge.
    if (m_ui->textProxyUsername)
        m_ui->textProxyUsername->setFixedWidth(280);
    if (m_ui->textProxyPassword)
        m_ui->textProxyPassword->setFixedWidth(280);

    const auto fitProxyLabel = [](QLabel *label)
    {
        if (!label)
            return;
        label->setAlignment(Qt::AlignTrailing | Qt::AlignVCenter);
        label->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
        label->setFixedWidth(label->fontMetrics().horizontalAdvance(label->text()) + 8);
    };
    fitProxyLabel(m_ui->lblProxyUsername);
    fitProxyLabel(m_ui->lblProxyPassword);

    if (!m_ui->gridLayout_12)
        return;

    m_ui->gridLayout_12->setHorizontalSpacing(10);
    m_ui->gridLayout_12->setColumnStretch(0, 0);
    m_ui->gridLayout_12->setColumnStretch(1, 0);
    m_ui->gridLayout_12->setAlignment(Qt::AlignLeading | Qt::AlignTop);
    if (m_ui->lblProxyUsername)
        m_ui->gridLayout_12->setAlignment(m_ui->lblProxyUsername, Qt::AlignTrailing | Qt::AlignVCenter);
    if (m_ui->lblProxyPassword)
        m_ui->gridLayout_12->setAlignment(m_ui->lblProxyPassword, Qt::AlignTrailing | Qt::AlignVCenter);
    if (m_ui->textProxyUsername)
        m_ui->gridLayout_12->setAlignment(m_ui->textProxyUsername, Qt::AlignLeading | Qt::AlignVCenter);
    if (m_ui->textProxyPassword)
        m_ui->gridLayout_12->setAlignment(m_ui->textProxyPassword, Qt::AlignLeading | Qt::AlignVCenter);

#ifndef DISABLE_WEBUI
    if (m_ui->textWebUIUsername)
        m_ui->textWebUIUsername->setFixedWidth(280);
    if (m_ui->textWebUIPassword)
        m_ui->textWebUIPassword->setFixedWidth(280);
    fitProxyLabel(m_ui->lblWebUIUsername);
    fitProxyLabel(m_ui->lblWebUIPassword);
    if (m_ui->gridLayoutUser)
    {
        m_ui->gridLayoutUser->setHorizontalSpacing(10);
        m_ui->gridLayoutUser->setColumnStretch(0, 0);
        m_ui->gridLayoutUser->setColumnStretch(1, 0);
        m_ui->gridLayoutUser->setAlignment(Qt::AlignLeading | Qt::AlignTop);
        if (m_ui->lblWebUIUsername)
            m_ui->gridLayoutUser->setAlignment(m_ui->lblWebUIUsername, Qt::AlignTrailing | Qt::AlignVCenter);
        if (m_ui->lblWebUIPassword)
            m_ui->gridLayoutUser->setAlignment(m_ui->lblWebUIPassword, Qt::AlignTrailing | Qt::AlignVCenter);
        if (m_ui->textWebUIUsername)
            m_ui->gridLayoutUser->setAlignment(m_ui->textWebUIUsername, Qt::AlignLeading | Qt::AlignVCenter);
        if (m_ui->textWebUIPassword)
            m_ui->gridLayoutUser->setAlignment(m_ui->textWebUIPassword, Qt::AlignLeading | Qt::AlignVCenter);
    }
#endif
}

void OptionsDialog::packModernSettingsLayout()
{
    if (!m_modernLayoutActive)
        return;

    for (int pageIdx = 0; pageIdx < m_ui->tabOption->count(); ++pageIdx)
    {
        QWidget *page = m_ui->tabOption->widget(pageIdx);
        if (!page || (pageIdx == TAB_ADVANCED))
            continue;

        for (QLabel *label : page->findChildren<QLabel *>())
        {
            if (!label->wordWrap() && label->pixmap().isNull() && !label->text().isEmpty()
                && !label->text().contains(u'<'))
            {
                label->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
                label->setFixedWidth(label->fontMetrics().horizontalAdvance(label->text()) + 8);
            }
        }

        for (QGridLayout *grid : page->findChildren<QGridLayout *>())
        {
            grid->setHorizontalSpacing(10);
            for (int col = 0; col < grid->columnCount(); ++col)
                grid->setColumnStretch(col, 0);
            grid->setAlignment(Qt::AlignLeading | Qt::AlignTop);
            for (int idx = 0; idx < grid->count(); ++idx)
            {
                QLayoutItem *item = grid->itemAt(idx);
                QWidget *widget = item ? item->widget() : nullptr;
                if (!widget)
                    continue;

                // A shared label column is as wide as its longest label.
                // Keep the shorter label or checkbox beside its field.
                int row = 0;
                int column = 0;
                int rowSpan = 0;
                int columnSpan = 0;
                grid->getItemPosition(idx, &row, &column, &rowSpan, &columnSpan);
                bool fieldFollows = false;
                if (qobject_cast<QLabel *>(widget) || qobject_cast<QCheckBox *>(widget))
                {
                    for (int otherIdx = 0; otherIdx < grid->count(); ++otherIdx)
                    {
                        int otherRow = 0;
                        int otherColumn = 0;
                        int otherRowSpan = 0;
                        int otherColumnSpan = 0;
                        grid->getItemPosition(otherIdx, &otherRow, &otherColumn, &otherRowSpan, &otherColumnSpan);
                        QLayoutItem *otherItem = grid->itemAt(otherIdx);
                        if ((otherRow == row) && (otherColumn >= (column + columnSpan))
                            && otherItem && (otherItem->widget() || otherItem->layout()))
                        {
                            fieldFollows = true;
                            break;
                        }
                    }
                }
                const Qt::Alignment horizontal = fieldFollows ? Qt::AlignTrailing : Qt::AlignLeading;
                grid->setAlignment(widget, horizontal | Qt::AlignVCenter);
            }
        }

        for (QHBoxLayout *hbox : page->findChildren<QHBoxLayout *>())
        {
            if (qobject_cast<FileSystemPathEdit *>(hbox->parentWidget()))
                continue;

            bool hasCappedInput = false;
            bool hasExpandingView = false;
            QList<QLayoutItem *> expandingSpacers;
            for (int idx = hbox->count() - 1; idx >= 0; --idx)
            {
                QLayoutItem *item = hbox->itemAt(idx);
                if (!item)
                    continue;
                if (QSpacerItem *spacer = item->spacerItem())
                {
                    if (spacer->expandingDirections() & Qt::Horizontal)
                        expandingSpacers.prepend(hbox->takeAt(idx));
                    continue;
                }
                if (QWidget *widget = item->widget())
                {
                    if (qobject_cast<FileSystemPathEdit *>(widget))
                    {
                        hbox->setStretch(idx, 1);
                        hasExpandingView = true;
                    }
                    else
                    {
                        hbox->setStretch(idx, 0);
                    }
                    if (qobject_cast<QLineEdit *>(widget)
                        || qobject_cast<QComboBox *>(widget) || qobject_cast<QAbstractSpinBox *>(widget))
                    {
                        hasCappedInput = true;
                    }
                    if (qobject_cast<QPlainTextEdit *>(widget) || qobject_cast<QTextEdit *>(widget)
                        || qobject_cast<QAbstractItemView *>(widget))
                    {
                        hasExpandingView = true;
                    }
                }
            }
            for (QLayoutItem *spacer : expandingSpacers)
                hbox->addItem(spacer);
            if (hasCappedInput && expandingSpacers.isEmpty() && !hasExpandingView)
                hbox->addStretch(1);
            hbox->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
        }
    }

    fitProxyCredentialLayout();

    for (FileSystemPathEdit *pathEdit : findChildren<FileSystemPathEdit *>())
        expandPathEditor(pathEdit);

    // These two paths are longer than the other path fields, and their labels
    // leave enough room for a wider control without a horizontal scrollbar.
    expandPathEditor(m_ui->textSavePath, 494);
    expandPathEditor(m_ui->textDownloadPath, 494);
}

void OptionsDialog::setupModernLayout()
{
    m_modernLayoutActive = true;

    // Hide legacy vertical sidebar while preserving it as the canonical tab index model
    m_ui->tabSelection->setVisible(false);
    m_ui->hsplitter->setHandleWidth(0);

    // Move verbose style hint into tooltip so it does not float across the dialog
    if (m_ui->labelStyleHint && m_ui->comboStyle)
    {
        if (!m_ui->labelStyleHint->text().isEmpty())
            m_ui->comboStyle->setToolTip(m_ui->labelStyleHint->text());
        m_ui->labelStyleHint->setVisible(false);
    }

    // Keep the unencrypted-password note off the page; the password field tooltip holds it
    if (m_ui->label_23 && m_ui->textProxyPassword)
    {
        if (!m_ui->label_23->text().isEmpty() && m_ui->textProxyPassword->toolTip().isEmpty())
            m_ui->textProxyPassword->setToolTip(m_ui->label_23->text());
        m_ui->label_23->setVisible(false);
    }

    // Keep the interface restart notice off the page
    if (m_ui->labelRestartRequired && m_ui->comboLanguage)
    {
        if (!m_ui->labelRestartRequired->text().isEmpty() && m_ui->comboLanguage->toolTip().isEmpty())
            m_ui->comboLanguage->setToolTip(m_ui->labelRestartRequired->text());
        m_ui->labelRestartRequired->setVisible(false);
    }

    // Hide legacy decorative speedometer pixmaps on the Speed page
    if (m_ui->labelGlobalRate)
        m_ui->labelGlobalRate->setVisible(false);
    if (m_ui->labelAltRate)
        m_ui->labelAltRate->setVisible(false);

    // Strip outer frames on all scroll areas, flatten nested QGroupBoxes, and normalize input geometry
    for (int pageIdx = 0; pageIdx < m_ui->tabOption->count(); ++pageIdx)
    {
        QWidget *page = m_ui->tabOption->widget(pageIdx);
        if (!page || (pageIdx == TAB_ADVANCED))
            continue;

        for (QScrollArea *area : page->findChildren<QScrollArea *>())
        {
            area->setFrameShape(QFrame::NoFrame);
            if (area->viewport())
                area->viewport()->setAutoFillBackground(false);
            if (QWidget *content = area->widget())
            {
                if (QLayout *contentLayout = content->layout())
                {
                    contentLayout->setContentsMargins(22, 8, 22, 20);
                    contentLayout->setSpacing(10);
                }
            }
        }

        for (QGroupBox *box : page->findChildren<QGroupBox *>())
        {
            QWidget *ancestor = box->parentWidget();
            while (ancestor && (ancestor != page))
            {
                if (qobject_cast<QGroupBox *>(ancestor))
                {
                    box->setProperty("modernNestedGroup", true);
                    box->setFlat(true);
                    box->style()->unpolish(box);
                    box->style()->polish(box);
                    break;
                }
                ancestor = ancestor->parentWidget();
            }
        }

        for (QFormLayout *fl : page->findChildren<QFormLayout *>())
        {
            fl->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
            fl->setHorizontalSpacing(14);
            fl->setVerticalSpacing(8);
        }

        for (QComboBox *cb : page->findChildren<QComboBox *>())
        {
            if (cb->parentWidget() && qobject_cast<FileSystemPathEdit *>(cb->parentWidget()))
                continue;
            cb->setFixedHeight(28);
            int contentWidth = 96;
            for (int itemIdx = 0; itemIdx < cb->count(); ++itemIdx)
            {
                contentWidth = std::max(contentWidth
                    , cb->fontMetrics().horizontalAdvance(cb->itemText(itemIdx)) + 52);
            }
            cb->setFixedWidth(std::clamp(contentWidth, 96, 480));
            if (cb->view())
                cb->view()->setMinimumWidth(cb->width());
        }

        for (QSpinBox *sb : page->findChildren<QSpinBox *>())
        {
            sb->setFixedHeight(28);
            sb->setMinimumWidth(120);
            sb->setMaximumWidth(150);
            sb->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        }

        for (QDoubleSpinBox *dsb : page->findChildren<QDoubleSpinBox *>())
        {
            dsb->setFixedHeight(28);
            dsb->setMinimumWidth(120);
            dsb->setMaximumWidth(150);
            dsb->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        }

        for (QTimeEdit *te : page->findChildren<QTimeEdit *>())
        {
            te->setFixedHeight(28);
            te->setMinimumWidth(100);
            te->setMaximumWidth(116);
            te->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        }

        for (FileSystemPathEdit *pathEdit : page->findChildren<FileSystemPathEdit *>())
        {
            expandPathEditor(pathEdit);
            for (QLineEdit *innerEdit : pathEdit->findChildren<QLineEdit *>())
                innerEdit->setFixedHeight(28);
            for (QToolButton *innerBtn : pathEdit->findChildren<QToolButton *>())
                innerBtn->setFixedHeight(28);
        }

        for (QLineEdit *le : page->findChildren<QLineEdit *>())
        {
            QWidget *p = le->parentWidget();
            if (p && (qobject_cast<QAbstractSpinBox *>(p) || qobject_cast<QComboBox *>(p) || qobject_cast<FileSystemPathEdit *>(p)))
                continue;
            le->setFixedHeight(28);
            if (le->maximumWidth() > 360)
                le->setMaximumWidth(340);
            if (le->minimumWidth() < 180)
                le->setMinimumWidth(200);
            const int fieldWidth = std::clamp(std::max(le->minimumWidth(), le->sizeHint().width())
                , le->minimumWidth(), le->maximumWidth());
            le->setFixedWidth(fieldWidth);
        }

        for (QCheckBox *cb : page->findChildren<QCheckBox *>())
        {
            cb->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        }
        for (QRadioButton *rb : page->findChildren<QRadioButton *>())
        {
            rb->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        }

        for (QGridLayout *grid : page->findChildren<QGridLayout *>())
        {
            grid->setHorizontalSpacing(10);
            for (int col = 0; col < grid->columnCount(); ++col)
                grid->setColumnStretch(col, 0);
            grid->setAlignment(Qt::AlignLeading | Qt::AlignTop);
        }

        for (QPushButton *pb : page->findChildren<QPushButton *>())
        {
            pb->setAutoDefault(false);
            pb->setDefault(false);
            pb->setFixedHeight(28);
        }

        // Enforce logical leading alignment on labels so English/untranslated text aligns properly in RTL
        for (QLabel *lbl : page->findChildren<QLabel *>())
        {
            if (lbl->pixmap().isNull() && !(lbl->alignment() & Qt::AlignHCenter))
            {
                const Qt::Alignment vAlign = (lbl->alignment() & Qt::AlignVertical_Mask)
                    ? (lbl->alignment() & Qt::AlignVertical_Mask)
                    : Qt::AlignVCenter;
                lbl->setAlignment(Qt::AlignLeading | vAlign);
                if (lbl->wordWrap())
                    continue;
                lbl->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
            }
        }

        // Keep labels and fields together. Extra space belongs after the row.
        for (QHBoxLayout *hbox : page->findChildren<QHBoxLayout *>())
        {
            if (qobject_cast<FileSystemPathEdit *>(hbox->parentWidget()))
                continue;

            bool hasCappedInput = false;
            bool hasExpandingView = false;
            QList<QLayoutItem *> expandingSpacers;
            for (int idx = hbox->count() - 1; idx >= 0; --idx)
            {
                QLayoutItem *item = hbox->itemAt(idx);
                if (!item)
                    continue;
                if (QSpacerItem *spacer = item->spacerItem())
                {
                    if (spacer->expandingDirections() & Qt::Horizontal)
                        expandingSpacers.prepend(hbox->takeAt(idx));
                    continue;
                }
                if (QWidget *w = item->widget())
                {
                    if (qobject_cast<FileSystemPathEdit *>(w))
                    {
                        hbox->setStretch(idx, 1);
                        hasExpandingView = true;
                    }
                    else
                    {
                        hbox->setStretch(idx, 0);
                    }
                    if (qobject_cast<QLineEdit *>(w)
                        || qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w))
                        hasCappedInput = true;
                    if (qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QTextEdit *>(w)
                        || qobject_cast<QAbstractItemView *>(w))
                        hasExpandingView = true;
                }
            }
            for (QLayoutItem *spacer : expandingSpacers)
                hbox->addItem(spacer);
            if (hasCappedInput && expandingSpacers.isEmpty() && !hasExpandingView)
                hbox->addStretch(1);
            hbox->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
        }
    }

    // Behavior tab: align Interface dropdown column uniformly
    if (m_ui->labelLanguage)
        m_ui->labelLanguage->setMinimumWidth(130);
    if (m_ui->labelStyle)
        m_ui->labelStyle->setMinimumWidth(130);
    if (m_ui->labelColorScheme)
        m_ui->labelColorScheme->setMinimumWidth(130);
    if (m_ui->customThemeFilePath)
        m_ui->customThemeFilePath->setFixedWidth(360);
    if (m_ui->textSavePath)
        m_ui->textSavePath->setFixedWidth(380);
    if (m_ui->textDownloadPath)
        m_ui->textDownloadPath->setFixedWidth(380);

    // Downloads tab: eliminate dead gap between backup checkboxes and path pickers
    if (m_ui->backupDirPathEdit)
        m_ui->backupDirPathEdit->setFixedWidth(320);
    if (m_ui->finishedBackupDirPathEdit)
        m_ui->finishedBackupDirPathEdit->setFixedWidth(320);
    if (m_ui->backupTorrentFileLayout)
    {
        m_ui->backupTorrentFileLayout->setHorizontalSpacing(10);
        m_ui->backupTorrentFileLayout->setColumnStretch(0, 0);
        m_ui->backupTorrentFileLayout->setColumnStretch(1, 0);
        m_ui->backupTorrentFileLayout->setColumnStretch(2, 1);
    }

    // BitTorrent tab: align "then [Stop torrent]" to leading edge and group URL label + input
    if (m_ui->labelRatioLimitAct)
        m_ui->labelRatioLimitAct->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);
    if (m_ui->textTrackersURL)
        m_ui->textTrackersURL->setFixedWidth(360);
    if (m_ui->horizontalLayout_21)
        m_ui->horizontalLayout_21->setSpacing(8);
    if (m_ui->labeltrackersFromURL)
        m_ui->labeltrackersFromURL->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);

#ifndef DISABLE_WEBUI
    // WebUI tab: pair IP + Port tightly, pair HTTPS shield icons + labels + paths, and align Auth inputs
    if (m_ui->textWebUIAddress)
        m_ui->textWebUIAddress->setFixedWidth(200);
    if (m_ui->horizontalLayout_2)
        m_ui->horizontalLayout_2->setSpacing(8);
    if (m_ui->lblSslCertStatus)
        m_ui->lblSslCertStatus->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    if (m_ui->lblSslKeyStatus)
        m_ui->lblSslKeyStatus->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    if (m_ui->lblWebUICrt)
        m_ui->lblWebUICrt->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    if (m_ui->lblWebUIKey)
        m_ui->lblWebUIKey->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    if (m_ui->textWebUIHttpsCert)
        m_ui->textWebUIHttpsCert->setFixedWidth(340);
    if (m_ui->textWebUIHttpsKey)
        m_ui->textWebUIHttpsKey->setFixedWidth(340);
    if (m_ui->gridLayout_11)
    {
        m_ui->gridLayout_11->setHorizontalSpacing(8);
        m_ui->gridLayout_11->setColumnStretch(0, 0);
        m_ui->gridLayout_11->setColumnStretch(1, 0);
        m_ui->gridLayout_11->setColumnStretch(2, 0);
        m_ui->gridLayout_11->setColumnStretch(3, 1);
    }
    if (m_ui->lblWebUIUsername)
        m_ui->lblWebUIUsername->setMinimumWidth(110);
    if (m_ui->lblWebUIPassword)
        m_ui->lblWebUIPassword->setMinimumWidth(110);
    if (m_ui->textWebUIUsername)
        m_ui->textWebUIUsername->setFixedWidth(280);
    if (m_ui->textWebUIPassword)
        m_ui->textWebUIPassword->setFixedWidth(280);
    if (m_ui->gridLayoutUser)
    {
        m_ui->gridLayoutUser->setHorizontalSpacing(10);
        m_ui->gridLayoutUser->setColumnStretch(0, 0);
        m_ui->gridLayoutUser->setColumnStretch(1, 0);
        m_ui->gridLayoutUser->setColumnStretch(2, 1);
    }
#endif

    if (m_ui->textProxyIP)
        m_ui->textProxyIP->setFixedWidth(240);
    if (m_ui->textI2PHost)
        m_ui->textI2PHost->setFixedWidth(240);
    fitProxyCredentialLayout();
    packModernSettingsLayout();

    // Ensure QGroupBox titles and indicators render on the leading edge in RTL
    ModernTheme::installRtlGroupBoxFix(this);

    // Row 1: Primary 4 categories + live search input
    auto *topBar = new QFrame(this);
    topBar->setObjectName(u"modernSettingsTopBar"_s);
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(14, 2, 14, 0);
    topLayout->setSpacing(4);

    const auto categories = modernSettingsCategories();
    m_modernCategoryBtns.clear();
    for (int i = 0; i < categories.size(); ++i)
    {
        QString title;
        if (categories[i].titleTabIndex == -1)
            title = QCoreApplication::translate("PropTabBar", "General");
        else if (categories[i].titleTabIndex == -2)
            title = m_ui->tabSelection->item(TAB_SEARCH)->text() + u" / "_s + m_ui->tabSelection->item(TAB_RSS)->text();
        else
            title = m_ui->tabSelection->item(categories[i].titleTabIndex)->text();

        auto *btn = new QPushButton(title, topBar);
        btn->setProperty("modernPropTab", true);
        btn->setAutoDefault(false);
        btn->setDefault(false);
        btn->setFlat(true);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, [this, i]() { selectModernCategory(i); });
        topLayout->addWidget(btn);
        m_modernCategoryBtns.append(btn);
    }

    topLayout->addStretch(1);

    m_modernSearchEdit = new LineEdit(topBar);
    m_modernSearchEdit->setPlaceholderText(QCoreApplication::translate("MainWindow", "Search"));
    m_modernSearchEdit->setFixedWidth(190);
    m_modernSearchEdit->setFixedHeight(28);
    m_modernSearchEdit->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(m_modernSearchEdit, &LineEdit::textChanged, this, &ThisType::filterModernSettings);
    topLayout->addWidget(m_modernSearchEdit);

    const auto *focusSearchHotkey = new QShortcut(QKeySequence::Find, this);
    connect(focusSearchHotkey, &QShortcut::activated, this, [this]()
    {
        if (m_modernSearchEdit)
        {
            m_modernSearchEdit->setFocus();
            m_modernSearchEdit->selectAll();
        }
    });

    // Row 2: Sub-tab pill bar
    auto *subBar = new QFrame(this);
    subBar->setObjectName(u"modernSettingsSubBar"_s);
    m_modernSubTabLayout = new QHBoxLayout(subBar);
    m_modernSubTabLayout->setContentsMargins(14, 6, 14, 6);
    m_modernSubTabLayout->setSpacing(6);
    m_modernSubTabLayout->addStretch(1);

    // Clean bordered footer bar for buttonBox
    auto *footerFrame = new QFrame(this);
    footerFrame->setObjectName(u"modernPropTabFrame"_s);
    auto *footerLayout = new QHBoxLayout(footerFrame);
    footerLayout->setContentsMargins(14, 8, 14, 8);
    footerLayout->addWidget(m_ui->buttonBox);

    if (QPushButton *okBtn = m_ui->buttonBox->button(QDialogButtonBox::Ok))
    {
        okBtn->setFixedHeight(28);
        okBtn->setDefault(true);
    }
    if (QPushButton *cancelBtn = m_ui->buttonBox->button(QDialogButtonBox::Cancel))
    {
        cancelBtn->setFixedHeight(28);
        cancelBtn->setAutoDefault(false);
    }
    if (m_applyButton)
    {
        m_applyButton->setFixedHeight(28);
        m_applyButton->setAutoDefault(false);
    }

    m_ui->verticalLayout_3->setContentsMargins(0, 0, 0, 0);
    m_ui->verticalLayout_3->setSpacing(0);
    m_ui->verticalLayout_3->insertWidget(0, topBar);
    m_ui->verticalLayout_3->insertWidget(1, subBar);
    m_ui->verticalLayout_3->addWidget(footerFrame);

    connect(UIThemeManager::instance(), &UIThemeManager::themeChanged, this, [this]()
    {
        if (const auto *mgr = UIThemeManager::instance(); mgr && mgr->isModernThemeActive())
            ModernTheme::applyWindowTitleBarTheme(this, mgr->isModernDarkMode());
    });
}

void OptionsDialog::selectModernCategory(const int categoryIndex)
{
    const auto categories = modernSettingsCategories();
    if ((categoryIndex < 0) || (categoryIndex >= categories.size()))
        return;

    const int currentRow = m_ui->tabSelection->currentRow();
    if (categories[categoryIndex].pageTabs.contains(currentRow))
    {
        syncModernNavigation(currentRow);
        return;
    }

    m_ui->tabSelection->setCurrentRow(categories[categoryIndex].pageTabs.first());
}

void OptionsDialog::syncModernNavigation(const int tabIndex)
{
    if (!m_modernLayoutActive || !m_modernSubTabLayout)
        return;

    const auto categories = modernSettingsCategories();
    const int activeCategory = categoryForTab(tabIndex);

    for (int i = 0; i < m_modernCategoryBtns.size(); ++i)
    {
        QPushButton *btn = m_modernCategoryBtns[i];
        btn->setProperty("modernPropTabActive", i == activeCategory);
        btn->style()->unpolish(btn);
        btn->style()->polish(btn);
    }

    // Rebuild sub-tab pills safely (never synchronously delete the sender inside clicked())
    for (QPushButton *oldBtn : asConst(m_modernSubTabBtns))
    {
        m_modernSubTabLayout->removeWidget(oldBtn);
        oldBtn->hide();
        oldBtn->deleteLater();
    }
    m_modernSubTabBtns.clear();

    const QList<int> &subTabs = categories[activeCategory].pageTabs;
    for (int i = 0; i < subTabs.size(); ++i)
    {
        const int pageIdx = subTabs[i];
        if ((pageIdx < 0) || (pageIdx >= m_ui->tabSelection->count()) || m_ui->tabSelection->item(pageIdx)->isHidden())
            continue;

        auto *pill = new QPushButton(m_ui->tabSelection->item(pageIdx)->text(), m_modernSubTabLayout->parentWidget());
        pill->setProperty("modernSubTab", true);
        pill->setProperty("modernSubTabActive", pageIdx == tabIndex);
        pill->setAutoDefault(false);
        pill->setDefault(false);
        pill->setFlat(true);
        pill->setCursor(Qt::PointingHandCursor);
        connect(pill, &QPushButton::clicked, this, [this, pageIdx]()
        {
            m_ui->tabSelection->setCurrentRow(pageIdx);
        });
        m_modernSubTabLayout->insertWidget(m_modernSubTabBtns.size(), pill);
        m_modernSubTabBtns.append(pill);
    }
}

void OptionsDialog::filterModernSettings(const QString &query)
{
    const QString trimmed = query.trimmed();
    int firstMatchingPage = -1;
    bool currentPageHasMatch = false;
    const int currentRow = m_ui->tabSelection->currentRow();

    for (int pageIdx = 0; pageIdx < m_ui->tabOption->count(); ++pageIdx)
    {
        QWidget *page = m_ui->tabOption->widget(pageIdx);
        if (!page)
            continue;

        if (pageIdx == TAB_ADVANCED)
        {
            const bool pageMatches = trimmed.isEmpty()
                || m_ui->tabSelection->item(TAB_ADVANCED)->text().contains(trimmed, Qt::CaseInsensitive);
            if (pageMatches && (firstMatchingPage < 0))
                firstMatchingPage = pageIdx;
            if (pageMatches && (pageIdx == currentRow))
                currentPageHasMatch = true;
            continue;
        }

        bool pageMatched = trimmed.isEmpty()
            || m_ui->tabSelection->item(pageIdx)->text().contains(trimmed, Qt::CaseInsensitive);

        for (QGroupBox *box : page->findChildren<QGroupBox *>())
        {
            // Only toggle visibility of top-level QGroupBoxes (not nested ones)
            if (box->property("modernNestedGroup").toBool())
                continue;

            const bool boxMatch = trimmed.isEmpty() || groupBoxMatchesQuery(box, trimmed);
            box->setVisible(boxMatch);
            if (boxMatch)
                pageMatched = true;
        }

        if (pageMatched)
        {
            if (firstMatchingPage < 0)
                firstMatchingPage = pageIdx;
            if (pageIdx == currentRow)
                currentPageHasMatch = true;
        }
    }

    if (!trimmed.isEmpty() && !currentPageHasMatch && (firstMatchingPage >= 0))
        m_ui->tabSelection->setCurrentRow(firstMatchingPage);
}
