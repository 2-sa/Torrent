/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2022-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2012  Christophe Dumez <chris@qbittorrent.org>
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

#include "addnewtorrentdialog.h"

#include <algorithm>
#include <functional>

#include <QAction>
#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QFuture>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSize>
#include <QStackedWidget>
#include <QString>
#include <QStyle>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include "base/bittorrent/addtorrentparams.h"
#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/lttypecast.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/torrentcontenthandler.h"
#include "base/bittorrent/torrentcontentlayout.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/global.h"
#include "base/preferences.h"
#include "base/settingsstorage.h"
#include "base/torrentfileguard.h"
#include "base/utils/compare.h"
#include "base/utils/fs.h"
#include "base/utils/misc.h"
#include "base/utils/string.h"
#include "filterpatternformatmenu.h"
#include "lineedit.h"
#include "moderntheme.h"
#include "torrenttagsdialog.h"
#include "uithememanager.h"
#include "utils.h"

#include "ui_addnewtorrentdialog.h"

namespace
{
#define SETTINGS_KEY(name) u"AddNewTorrentDialog/" name
    const QString KEY_SAVEPATHHISTORY = SETTINGS_KEY(u"SavePathHistory"_s);
    const QString KEY_DOWNLOADPATHHISTORY = SETTINGS_KEY(u"DownloadPathHistory"_s);

    // just a shortcut
    inline SettingsStorage *settings()
    {
        return SettingsStorage::instance();
    }

    // savePath is a folder, not an absolute file path
    int indexOfPath(const FileSystemPathComboEdit *fsPathEdit, const Path &savePath)
    {
        for (qsizetype i = 0; i < fsPathEdit->count(); ++i)
        {
            if (fsPathEdit->item(i) == savePath)
                return i;
        }
        return -1;
    }

    void setPath(FileSystemPathComboEdit *fsPathEdit, const Path &newPath)
    {
        int existingIndex = indexOfPath(fsPathEdit, newPath);
        if (existingIndex < 0)
        {
            // New path, prepend to combo box
            fsPathEdit->insertItem(0, newPath);
            existingIndex = 0;
        }

        fsPathEdit->setCurrentIndex(existingIndex);
    }

    void updatePathHistory(const QString &settingsKey, const Path &path, const qsizetype maxLength)
    {
        // Add last used save path to the front of history

        auto pathList = settings()->loadValue<QStringList>(settingsKey);

        const qsizetype selectedSavePathIndex = pathList.indexOf(path.toString());
        if (selectedSavePathIndex > -1)
            pathList.move(selectedSavePathIndex, 0);
        else
            pathList.prepend(path.toString());

        if (pathList.size() > maxLength)
            pathList.resize(maxLength);

        settings()->storeValue(settingsKey, pathList);
    }
}

class AddNewTorrentDialog::TorrentContentAdaptor final : public BitTorrent::TorrentContentHandler
{
public:
    TorrentContentAdaptor(const BitTorrent::TorrentInfo &torrentInfo, PathList &filePaths
            , QList<BitTorrent::DownloadPriority> &filePriorities, std::function<void ()> onFilePrioritiesChanged);

    bool hasMetadata() const override;
    int filesCount() const override;
    qlonglong fileSize(int index) const override;
    Path filePath(int index) const override;
    PathList filePaths() const;
    QList<BitTorrent::DownloadPriority> filePriorities() const override;
    QList<qreal> filesProgress() const override;
    QFuture<QList<qreal>> fetchAvailableFileFractions() const override;
    Path actualStorageLocation() const override;
    Path actualFilePath(int fileIndex) const override;
    void flushCache() const override;

    void renameFile(int index, const Path &newFilePath) override;
    void applyContentLayout(const BitTorrent::TorrentContentLayout contentLayout);
    void prioritizeFiles(const QList<BitTorrent::DownloadPriority> &priorities) override;

private:
    void doRenameFolder(const Path &oldFolderPath, const Path &newFolderPath) override;
    void doRenameFile(int index, const Path &newFilePath);

    const BitTorrent::TorrentInfo &m_torrentInfo;
    PathList &m_filePaths;
    QList<BitTorrent::DownloadPriority> &m_filePriorities;
    std::function<void ()> m_onFilePrioritiesChanged;
    Path m_originalRootFolder;
    BitTorrent::TorrentContentLayout m_currentContentLayout;
};

struct AddNewTorrentDialog::Context
{
    BitTorrent::TorrentDescriptor torrentDescr;
    BitTorrent::AddTorrentParams torrentParams;
};

AddNewTorrentDialog::AddNewTorrentDialog(const BitTorrent::TorrentDescriptor &torrentDescr
        , const BitTorrent::AddTorrentParams &inParams, QWidget *parent)
    : QDialog(parent)
    , m_ui {new Ui::AddNewTorrentDialog}
    , m_filterLine {new LineEdit(this)}
    , m_storeDialogSize {SETTINGS_KEY(u"DialogSize"_s)}
    , m_storeModernDialogSize {SETTINGS_KEY(u"ModernDialogSize"_s)}
    , m_storeDefaultCategory {SETTINGS_KEY(u"DefaultCategory"_s)}
    , m_storeRememberLastSavePath {SETTINGS_KEY(u"RememberLastSavePath"_s)}
    , m_storeTreeHeaderState {u"GUI/Qt6/" SETTINGS_KEY(u"TreeHeaderState"_s)}
    , m_storeSplitterState {u"GUI/Qt6/" SETTINGS_KEY(u"SplitterState"_s)}
    , m_storeFilterPatternFormat {u"GUI/" SETTINGS_KEY(u"FilterPatternFormat"_s)}
{
    m_ui->setupUi(this);
    Utils::Gui::nameNestedGroupBoxes(this);

    m_ui->scrollArea->viewport()->setAutoFillBackground(false);
    m_ui->scrollAreaWidgetContents->setAutoFillBackground(false);

    m_ui->savePath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->savePath->setDialogCaption(tr("Choose save path"));
    m_ui->savePath->setMaxVisibleItems(20);

    m_ui->downloadPath->setMode(FileSystemPathEdit::Mode::DirectorySave);
    m_ui->downloadPath->setDialogCaption(tr("Choose save path"));
    m_ui->downloadPath->setMaxVisibleItems(20);

    m_ui->stopConditionComboBox->setToolTip(
            u"<html><body><p><b>" + tr("None") + u"</b> - " + tr("No stop condition is set.") + u"</p><p><b>"
            + tr("Metadata received") + u"</b> - " + tr("Torrent will stop after metadata is received.")
            + u" <em>" + tr("Torrents that have metadata initially will be added as stopped.") + u"</em></p><p><b>"
            + tr("Files checked") + u"</b> - " + tr("Torrent will stop after files are initially checked.")
            + u" <em>" + tr("This will also download metadata if it wasn't there initially.") + u"</em></p></body></html>");
    m_ui->stopConditionComboBox->addItem(tr("None"), QVariant::fromValue(BitTorrent::Torrent::StopCondition::None));
    m_ui->stopConditionComboBox->addItem(tr("Files checked"), QVariant::fromValue(BitTorrent::Torrent::StopCondition::FilesChecked));

    m_ui->checkBoxRememberLastSavePath->setChecked(m_storeRememberLastSavePath);
    m_ui->doNotDeleteTorrentCheckBox->setVisible(TorrentFileGuard::autoDeleteMode() != TorrentFileGuard::Never);

    // Torrent content filtering
    m_filterLine->setPlaceholderText(tr("Filter files..."));
    if (UIThemeManager::instance()->isModernThemeActive())
    {
        m_filterLine->setFixedWidth(190);
        m_filterLine->setFixedHeight(28);
        m_filterLine->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        m_ui->buttonSelectAll->setFixedHeight(28);
        m_ui->buttonSelectNone->setFixedHeight(28);
        m_ui->contentTreeView->setFrameShape(QFrame::NoFrame);
    }
    else
    {
        m_filterLine->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    m_filterLine->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_filterLine, &QWidget::customContextMenuRequested, this, &AddNewTorrentDialog::showContentFilterContextMenu);
    m_ui->contentFilterLayout->insertWidget(3, m_filterLine);
    const auto *focusSearchHotkey = new QShortcut(QKeySequence::Find, this);
    connect(focusSearchHotkey, &QShortcut::activated, this, [this]()
    {
        if (m_modernLayoutActive)
            setModernTabIndex(1);
        m_filterLine->setFocus();
        m_filterLine->selectAll();
    });

    if (UIThemeManager::instance()->isModernThemeActive())
        setupModernLayout();

    loadState();

    if (const QByteArray state = m_storeTreeHeaderState; !state.isEmpty())
        m_ui->contentTreeView->header()->restoreState(state);
    // Hide useless columns after loading the header state
    m_ui->contentTreeView->hideColumn(TorrentContentWidget::Progress);
    m_ui->contentTreeView->hideColumn(TorrentContentWidget::Remaining);
    m_ui->contentTreeView->hideColumn(TorrentContentWidget::Availability);
    m_ui->contentTreeView->setColumnsVisibilityMode(TorrentContentWidget::ColumnsVisibilityMode::Locked);
    m_ui->contentTreeView->setDoubleClickAction(TorrentContentWidget::DoubleClickAction::Rename);

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_ui->buttonSave, &QPushButton::clicked, this, &AddNewTorrentDialog::saveTorrentFile);
    connect(m_ui->savePath, &FileSystemPathEdit::selectedPathChanged, this, &AddNewTorrentDialog::onSavePathChanged);
    connect(m_ui->downloadPath, &FileSystemPathEdit::selectedPathChanged, this, &AddNewTorrentDialog::onDownloadPathChanged);
    connect(m_ui->groupBoxDownloadPath, &QGroupBox::toggled, this, &AddNewTorrentDialog::onUseDownloadPathChanged);
    connect(m_ui->comboTMM, &QComboBox::currentIndexChanged, this, &AddNewTorrentDialog::TMMChanged);
    connect(m_ui->startTorrentCheckBox, &QCheckBox::toggled, this, [this](const bool checked)
    {
        m_ui->stopConditionLabel->setEnabled(checked);
        m_ui->stopConditionComboBox->setEnabled(checked);
    });
    connect(m_ui->contentLayoutComboBox, &QComboBox::currentIndexChanged, this, &AddNewTorrentDialog::contentLayoutChanged);
    connect(m_ui->categoryComboBox, &QComboBox::currentIndexChanged, this, &AddNewTorrentDialog::categoryChanged);
    connect(m_ui->tagsEditButton, &QAbstractButton::clicked, this, [this]
    {
        auto *dlg = new TorrentTagsDialog(m_currentContext->torrentParams.tags, this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &TorrentTagsDialog::accepted, this, [this, dlg]
        {
            m_currentContext->torrentParams.tags = dlg->tags();
            m_ui->tagsLineEdit->setText(Utils::String::joinIntoString(m_currentContext->torrentParams.tags, u", "_s));
        });
        dlg->open();
    });
    connect(m_filterLine, &LineEdit::textUpdated, this, &AddNewTorrentDialog::setContentFilterPattern);
    connect(m_ui->buttonSelectAll, &QPushButton::clicked, m_ui->contentTreeView, &TorrentContentWidget::checkAll);
    connect(m_ui->buttonSelectNone, &QPushButton::clicked, m_ui->contentTreeView, &TorrentContentWidget::checkNone);
    connect(Preferences::instance(), &Preferences::changed, this, []
    {
        const int length = Preferences::instance()->addNewTorrentDialogSavePathHistoryLength();
        settings()->storeValue(KEY_SAVEPATHHISTORY, settings()->loadValue<QStringList>(KEY_SAVEPATHHISTORY).mid(0, length));
    });

    setCurrentContext(std::make_shared<Context>(Context {torrentDescr, inParams}));
}

AddNewTorrentDialog::~AddNewTorrentDialog()
{
    delete m_ui;
}

bool AddNewTorrentDialog::isDoNotDeleteTorrentChecked() const
{
    return m_ui->doNotDeleteTorrentCheckBox->isChecked();
}

void AddNewTorrentDialog::loadState()
{
    if (m_modernLayoutActive)
    {
        updateModernDialogSize();
        return;
    }

    if (const QSize dialogSize = m_storeDialogSize; dialogSize.isValid())
        resize(dialogSize);

    m_ui->splitter->restoreState(m_storeSplitterState);
}

void AddNewTorrentDialog::saveState()
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    const BitTorrent::TorrentDescriptor &torrentDescr = m_currentContext->torrentDescr;
    const bool hasMetadata = torrentDescr.info().has_value();

    if (m_modernLayoutActive)
    {
        if (m_modernStack && (m_modernStack->currentIndex() == 1))
            m_storeModernDialogSize = size();
    }
    else
    {
        m_storeDialogSize = size();
        m_storeSplitterState = m_ui->splitter->saveState();
    }
    if (hasMetadata)
        m_storeTreeHeaderState = m_ui->contentTreeView->header()->saveState();
}

void AddNewTorrentDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    Utils::Gui::constrainToScreen(this);
    if (!Preferences::instance()->isAddNewTorrentDialogTopLevel())
        return;

    activateWindow();
    raise();
}

void AddNewTorrentDialog::setCurrentContext(const std::shared_ptr<Context> context)
{
    Q_ASSERT(context);
    if (!context) [[unlikely]]
        return;

    m_currentContext = context;

    const QSignalBlocker comboTMMSignalBlocker {m_ui->comboTMM};
    const QSignalBlocker startTorrentCheckBoxSignalBlocker {m_ui->startTorrentCheckBox};
    const QSignalBlocker contentLayoutComboBoxSignalBlocker {m_ui->contentLayoutComboBox};
    const QSignalBlocker categoryComboBoxSignalBlocker {m_ui->categoryComboBox};

    const BitTorrent::AddTorrentParams &addTorrentParams = m_currentContext->torrentParams;
    const auto *session = BitTorrent::Session::instance();

    // TODO: set dialog file properties using m_torrentParams.filePriorities

    m_ui->comboTMM->setCurrentIndex(addTorrentParams.useAutoTMM.value_or(!session->isAutoTMMDisabledByDefault()) ? 1 : 0);
    m_ui->addToQueueTopCheckBox->setChecked(addTorrentParams.addToQueueTop.value_or(session->isAddTorrentToQueueTop()));
    m_ui->startTorrentCheckBox->setChecked(!addTorrentParams.addStopped.value_or(session->isAddTorrentStopped()));
    m_ui->stopConditionLabel->setEnabled(m_ui->startTorrentCheckBox->isChecked());
    m_ui->stopConditionComboBox->setEnabled(m_ui->startTorrentCheckBox->isChecked());
    m_ui->contentLayoutComboBox->setCurrentIndex(
            static_cast<int>(addTorrentParams.contentLayout.value_or(session->torrentContentLayout())));
    m_ui->sequentialCheckBox->setChecked(addTorrentParams.sequential);
    m_ui->firstLastCheckBox->setChecked(addTorrentParams.firstLastPiecePriority);
    m_ui->seedModeCheckBox->setChecked(addTorrentParams.seedMode);
    m_ui->tagsLineEdit->setText(Utils::String::joinIntoString(addTorrentParams.tags, u", "_s));

    // Load categories
    QStringList categories = session->categories();
    std::ranges::sort(categories, Utils::Compare::NaturalLessThan<Qt::CaseInsensitive>());
    const QString defaultCategory = m_storeDefaultCategory;

    if (!addTorrentParams.category.isEmpty())
        m_ui->categoryComboBox->addItem(addTorrentParams.category);
    if (!defaultCategory.isEmpty())
        m_ui->categoryComboBox->addItem(defaultCategory);
    m_ui->categoryComboBox->addItem(u""_s);

    for (const QString &category : asConst(categories))
    {
        if ((category != defaultCategory) && (category != addTorrentParams.category))
            m_ui->categoryComboBox->addItem(category);
    }

    m_filterLine->blockSignals(true);
    m_filterLine->clear();

    // Default focus
    if (m_ui->comboTMM->currentIndex() == 0) // 0 is Manual mode
        m_ui->savePath->setFocus();
    else
        m_ui->categoryComboBox->setFocus();

    const BitTorrent::TorrentDescriptor &torrentDescr = m_currentContext->torrentDescr;
    const BitTorrent::InfoHash infoHash = torrentDescr.infoHash();
    const bool hasMetadata = torrentDescr.info().has_value();

    if (hasMetadata)
        m_ui->stopConditionComboBox->removeItem(m_ui->stopConditionComboBox->findData(QVariant::fromValue(BitTorrent::Torrent::StopCondition::MetadataReceived)));
    else
        m_ui->stopConditionComboBox->insertItem(1, tr("Metadata received"), QVariant::fromValue(BitTorrent::Torrent::StopCondition::MetadataReceived));
    const auto stopCondition = addTorrentParams.stopCondition.value_or(session->torrentStopCondition());
    if (hasMetadata && (stopCondition == BitTorrent::Torrent::StopCondition::MetadataReceived))
    {
        m_ui->startTorrentCheckBox->setChecked(false);
        m_ui->stopConditionComboBox->setCurrentIndex(m_ui->stopConditionComboBox->findData(QVariant::fromValue(BitTorrent::Torrent::StopCondition::None)));
    }
    else
    {
        m_ui->startTorrentCheckBox->setChecked(!addTorrentParams.addStopped.value_or(session->isAddTorrentStopped()));
        m_ui->stopConditionComboBox->setCurrentIndex(m_ui->stopConditionComboBox->findData(QVariant::fromValue(stopCondition)));
    }

    m_ui->labelInfohash1Data->setText(infoHash.v1().isValid() ? infoHash.v1().toString() : tr("N/A"));
    m_ui->labelInfohash2Data->setText(infoHash.v2().isValid() ? infoHash.v2().toString() : tr("N/A"));

    if (hasMetadata)
    {
        m_ui->lblMetaLoading->setVisible(false);
        m_ui->progMetaLoading->setVisible(false);
        m_ui->buttonSave->setVisible(true);
        setupTreeview();
    }
    else
    {
        // Set dialog title
        const QString torrentName = torrentDescr.name();
        setWindowTitle(torrentName.isEmpty() ? tr("Magnet link") : torrentName);
        m_ui->labelCommentData->setText(tr("Not Available", "This comment is unavailable"));
        m_ui->labelDateData->setText(tr("Not Available", "This date is unavailable"));
        updateDiskSpaceLabel();
        setMetadataProgressIndicator(true, tr("Retrieving metadata..."));
        m_ui->buttonSave->setVisible(false);
    }

    TMMChanged(m_ui->comboTMM->currentIndex());
}

void AddNewTorrentDialog::updateCurrentContext()
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    BitTorrent::AddTorrentParams &addTorrentParams = m_currentContext->torrentParams;

    addTorrentParams.seedMode = m_ui->seedModeCheckBox->isChecked();

    // Category
    addTorrentParams.category = m_ui->categoryComboBox->currentText();
    if (m_ui->defaultCategoryCheckbox->isChecked())
        m_storeDefaultCategory = addTorrentParams.category;

    m_storeRememberLastSavePath = m_ui->checkBoxRememberLastSavePath->isChecked();

    addTorrentParams.addToQueueTop = m_ui->addToQueueTopCheckBox->isChecked();
    addTorrentParams.addStopped = !m_ui->startTorrentCheckBox->isChecked();
    addTorrentParams.stopCondition = m_ui->stopConditionComboBox->currentData().value<BitTorrent::Torrent::StopCondition>();
    addTorrentParams.contentLayout = static_cast<BitTorrent::TorrentContentLayout>(m_ui->contentLayoutComboBox->currentIndex());

    addTorrentParams.sequential = m_ui->sequentialCheckBox->isChecked();
    addTorrentParams.firstLastPiecePriority = m_ui->firstLastCheckBox->isChecked();

    const bool useAutoTMM = (m_ui->comboTMM->currentIndex() == 1); // 1 is Automatic mode. Handle all non 1 values as manual mode.
    addTorrentParams.useAutoTMM = useAutoTMM;
    if (!useAutoTMM)
    {
        const int savePathHistoryLength = Preferences::instance()->addNewTorrentDialogSavePathHistoryLength();
        const Path savePath = m_ui->savePath->selectedPath();
        addTorrentParams.savePath = savePath;
        updatePathHistory(KEY_SAVEPATHHISTORY, savePath, savePathHistoryLength);

        addTorrentParams.useDownloadPath = m_ui->groupBoxDownloadPath->isChecked();
        if (addTorrentParams.useDownloadPath)
        {
            const Path downloadPath = m_ui->downloadPath->selectedPath();
            addTorrentParams.downloadPath = downloadPath;
            updatePathHistory(KEY_DOWNLOADPATHHISTORY, downloadPath, savePathHistoryLength);
        }
        else
        {
            addTorrentParams.downloadPath = Path();
        }
    }
    else
    {
        addTorrentParams.savePath = Path();
        addTorrentParams.downloadPath = Path();
        addTorrentParams.useDownloadPath = std::nullopt;
    }
}

void AddNewTorrentDialog::updateDiskSpaceLabel()
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    const BitTorrent::TorrentDescriptor &torrentDescr = m_currentContext->torrentDescr;
    const bool hasMetadata = torrentDescr.info().has_value();

    // Determine torrent size
    qlonglong torrentSize = 0;
    qsizetype selectedFilesCount = 0;
    if (hasMetadata)
    {
        const auto torrentInfo = *torrentDescr.info();
        const QList<BitTorrent::DownloadPriority> &priorities = m_contentAdaptor->filePriorities();
        Q_ASSERT(priorities.size() == torrentInfo.filesCount());
        for (qsizetype i = 0; i < priorities.size(); ++i)
        {
            if (priorities[i] > BitTorrent::DownloadPriority::Ignored)
            {
                torrentSize += torrentInfo.fileSize(i);
                ++selectedFilesCount;
            }
        }
    }

    const QString freeSpace = Utils::Misc::friendlyUnit(Utils::Fs::freeDiskSpaceOnPath(m_ui->savePath->selectedPath()));
    const QString sizeString = tr("%1 (Free space on disk: %2)").arg(
        ((torrentSize > 0) ? Utils::Misc::friendlyUnit(torrentSize) : tr("Not available", "This size is unavailable."))
        , freeSpace);
    m_ui->labelSizeData->setText(sizeString);

    if (m_modernLayoutActive && m_modernFilesTabBtn)
    {
        const QString filesTabTitle = QCoreApplication::translate("PropertiesWidget", "Content");
        m_modernFilesTabBtn->setText(hasMetadata
            ? u"%1 (%2)"_s.arg(filesTabTitle).arg(selectedFilesCount)
            : filesTabTitle);
    }
}

void AddNewTorrentDialog::onSavePathChanged([[maybe_unused]] const Path &newPath)
{
    // Remember index
    m_savePathIndex = m_ui->savePath->currentIndex();
    updateDiskSpaceLabel();
}

void AddNewTorrentDialog::onDownloadPathChanged([[maybe_unused]] const Path &newPath)
{
    // Remember index
    const int currentPathIndex = m_ui->downloadPath->currentIndex();
    if (currentPathIndex >= 0)
        m_downloadPathIndex = m_ui->downloadPath->currentIndex();
}

void AddNewTorrentDialog::onUseDownloadPathChanged(const bool checked)
{
    m_useDownloadPath = checked;
    m_ui->downloadPath->setCurrentIndex(checked ? m_downloadPathIndex : -1);
}

void AddNewTorrentDialog::categoryChanged([[maybe_unused]] const int index)
{
    if (m_ui->comboTMM->currentIndex() == 1)
    {
        const auto *btSession = BitTorrent::Session::instance();
        const QString categoryName = m_ui->categoryComboBox->currentText();

        const Path savePath = btSession->categorySavePath(categoryName);
        m_ui->savePath->setSelectedPath(savePath);

        const Path downloadPath = btSession->categoryDownloadPath(categoryName);
        m_ui->downloadPath->setSelectedPath(downloadPath);

        m_ui->groupBoxDownloadPath->setChecked(!m_ui->downloadPath->selectedPath().isEmpty());

        updateDiskSpaceLabel();
    }
}

void AddNewTorrentDialog::contentLayoutChanged()
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    const BitTorrent::TorrentDescriptor &torrentDescr = m_currentContext->torrentDescr;
    const bool hasMetadata = torrentDescr.info().has_value();

    if (!hasMetadata)
        return;

    const auto contentLayout = static_cast<BitTorrent::TorrentContentLayout>(m_ui->contentLayoutComboBox->currentIndex());
    m_contentAdaptor->applyContentLayout(contentLayout);
}

void AddNewTorrentDialog::saveTorrentFile()
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    const BitTorrent::TorrentDescriptor &torrentDescr = m_currentContext->torrentDescr;
    const bool hasMetadata = torrentDescr.info().has_value();

    Q_ASSERT(hasMetadata);
    if (!hasMetadata) [[unlikely]]
        return;

    const auto torrentInfo = *torrentDescr.info();

    const QString filter {tr("Torrent file (*%1)").arg(TORRENT_FILE_EXTENSION)};

    Path path {QFileDialog::getSaveFileName(this, tr("Save as torrent file")
            , QDir::home().absoluteFilePath(torrentInfo.name() + TORRENT_FILE_EXTENSION)
            , filter)};
    if (path.isEmpty())
        return;

    if (!path.hasExtension(TORRENT_FILE_EXTENSION))
        path += TORRENT_FILE_EXTENSION;

    if (const auto result = torrentDescr.saveToFile(path); !result)
    {
        QMessageBox::critical(this, tr("I/O Error")
                , tr("Couldn't export torrent metadata file '%1'. Reason: %2.").arg(path.toString(), result.error()));
    }
}

void AddNewTorrentDialog::showContentFilterContextMenu()
{
    QMenu *menu = m_filterLine->createStandardContextMenu();

    auto *formatMenu = new FilterPatternFormatMenu(m_storeFilterPatternFormat.get(FilterPatternFormat::Wildcards), menu);
    connect(formatMenu, &FilterPatternFormatMenu::patternFormatChanged, this, [this](const FilterPatternFormat format)
    {
        m_storeFilterPatternFormat = format;
        setContentFilterPattern();
    });

    menu->addSeparator();
    menu->addMenu(formatMenu);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(QCursor::pos());
}

void AddNewTorrentDialog::setContentFilterPattern()
{
    m_ui->contentTreeView->setFilterPattern(m_filterLine->text(), m_storeFilterPatternFormat.get(FilterPatternFormat::Wildcards));
}

void AddNewTorrentDialog::populateSavePaths()
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    const BitTorrent::AddTorrentParams &addTorrentParams = m_currentContext->torrentParams;
    const auto *btSession = BitTorrent::Session::instance();

    m_ui->savePath->blockSignals(true);
    m_ui->savePath->clear();
    const auto savePathHistory = settings()->loadValue<QStringList>(KEY_SAVEPATHHISTORY);
    if (savePathHistory.size() > 0)
    {
        for (const QString &path : savePathHistory)
            m_ui->savePath->addItem(Path(path));
    }
    else
    {
        m_ui->savePath->addItem(btSession->savePath());
    }

    if (m_savePathIndex >= 0)
    {
        m_ui->savePath->setCurrentIndex(std::min(m_savePathIndex, (m_ui->savePath->count() - 1)));
    }
    else
    {
        if (!addTorrentParams.savePath.isEmpty())
            setPath(m_ui->savePath, addTorrentParams.savePath);
        else if (!m_storeRememberLastSavePath)
            setPath(m_ui->savePath, btSession->savePath());
        else
            m_ui->savePath->setCurrentIndex(0);

        m_savePathIndex = m_ui->savePath->currentIndex();
    }

    m_ui->savePath->blockSignals(false);

    m_ui->downloadPath->blockSignals(true);
    m_ui->downloadPath->clear();
    const auto downloadPathHistory = settings()->loadValue<QStringList>(KEY_DOWNLOADPATHHISTORY);
    if (downloadPathHistory.size() > 0)
    {
        for (const QString &path : downloadPathHistory)
            m_ui->downloadPath->addItem(Path(path));
    }
    else
    {
        m_ui->downloadPath->addItem(btSession->downloadPath());
    }

    if (m_downloadPathIndex >= 0)
    {
        m_ui->downloadPath->setCurrentIndex(m_useDownloadPath ? std::min(m_downloadPathIndex, (m_ui->downloadPath->count() - 1)) : -1);
        m_ui->groupBoxDownloadPath->setChecked(m_useDownloadPath);
    }
    else
    {
        const bool useDownloadPath = addTorrentParams.useDownloadPath.value_or(btSession->isDownloadPathEnabled());
        m_ui->groupBoxDownloadPath->setChecked(useDownloadPath);

        if (!addTorrentParams.downloadPath.isEmpty())
            setPath(m_ui->downloadPath, addTorrentParams.downloadPath);
        else if (!m_storeRememberLastSavePath)
            setPath(m_ui->downloadPath, btSession->downloadPath());
        else
            m_ui->downloadPath->setCurrentIndex(0);

        m_downloadPathIndex = m_ui->downloadPath->currentIndex();
        if (!useDownloadPath)
            m_ui->downloadPath->setCurrentIndex(-1);
    }

    m_ui->downloadPath->blockSignals(false);
    m_ui->groupBoxDownloadPath->blockSignals(false);
}

void AddNewTorrentDialog::accept()
{
    // Check "Save at" path selected is valid (only in Manual mode)
    if ((m_ui->comboTMM->currentIndex() == 0) && (!m_ui->savePath->selectedPath().isValid()))
    {
        QMessageBox::warning(this, tr("Invalid save path"),
                             tr("The \"Save at\" path contains invalid characters."));
        return;
    }

    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    updateCurrentContext();
    emit torrentAccepted(m_currentContext->torrentDescr, m_currentContext->torrentParams);

    Preferences::instance()->setAddNewTorrentDialogEnabled(!m_ui->checkBoxNeverShow->isChecked());

    QDialog::accept();
}

void AddNewTorrentDialog::reject()
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    emit torrentRejected(m_currentContext->torrentDescr);

    const BitTorrent::TorrentDescriptor &torrentDescr = m_currentContext->torrentDescr;
    const bool hasMetadata = torrentDescr.info().has_value();
    if (!hasMetadata)
    {
        setMetadataProgressIndicator(false);
        BitTorrent::Session::instance()->cancelDownloadMetadata(torrentDescr.infoHash().toTorrentID());
    }

    QDialog::reject();
}

void AddNewTorrentDialog::done(const int result)
{
    saveState();
    QDialog::done(result);
}

void AddNewTorrentDialog::updateMetadata(const BitTorrent::TorrentInfo &metadata)
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    Q_ASSERT(metadata.isValid());
    if (!metadata.isValid()) [[unlikely]]
        return;

    BitTorrent::TorrentDescriptor &torrentDescr = m_currentContext->torrentDescr;
    if (torrentDescr.info())
        return;

    Q_ASSERT(metadata.matchesInfoHash(torrentDescr.infoHash()));
    if (!metadata.matchesInfoHash(torrentDescr.infoHash())) [[unlikely]]
        return;

    torrentDescr.setTorrentInfo(metadata);
    setMetadataProgressIndicator(true, tr("Parsing metadata..."));

    // Update UI
    setupTreeview();
    setMetadataProgressIndicator(false, tr("Metadata retrieval complete"));

    if (const auto stopCondition = m_ui->stopConditionComboBox->currentData().value<BitTorrent::Torrent::StopCondition>()
            ; stopCondition == BitTorrent::Torrent::StopCondition::MetadataReceived)
    {
        m_ui->startTorrentCheckBox->setChecked(false);

        const auto index = m_ui->stopConditionComboBox->currentIndex();
        m_ui->stopConditionComboBox->setCurrentIndex(m_ui->stopConditionComboBox->findData(
                QVariant::fromValue(BitTorrent::Torrent::StopCondition::None)));
        m_ui->stopConditionComboBox->removeItem(index);
    }

    m_ui->buttonSave->setVisible(true);
    if (torrentDescr.infoHash().v2().isValid())
    {
        m_ui->buttonSave->setEnabled(false);
        m_ui->buttonSave->setToolTip(tr("Cannot create v2 torrent until its data is fully downloaded."));
    }
}

void AddNewTorrentDialog::setMetadataProgressIndicator(bool visibleIndicator, const QString &labelText)
{
    // Always show info label when waiting for metadata
    m_ui->lblMetaLoading->setVisible(true);
    m_ui->lblMetaLoading->setText(labelText);
    m_ui->progMetaLoading->setVisible(visibleIndicator);
}

void AddNewTorrentDialog::setupTreeview()
{
    Q_ASSERT(m_currentContext);
    if (!m_currentContext) [[unlikely]]
        return;

    const BitTorrent::TorrentDescriptor &torrentDescr = m_currentContext->torrentDescr;
    const bool hasMetadata = torrentDescr.info().has_value();

    Q_ASSERT(hasMetadata);
    if (!hasMetadata) [[unlikely]]
        return;

    // Set dialog title
    setWindowTitle(torrentDescr.name());

    // Set torrent information
    m_ui->labelCommentData->setText(Utils::Misc::parseHtmlLinks(torrentDescr.comment().toHtmlEscaped()));
    m_ui->labelDateData->setText(!torrentDescr.creationDate().isNull() ? QLocale().toString(torrentDescr.creationDate(), QLocale::ShortFormat) : tr("Not available"));

    const auto &torrentInfo = *torrentDescr.info();

    BitTorrent::AddTorrentParams &addTorrentParams = m_currentContext->torrentParams;
    if (addTorrentParams.filePaths.isEmpty())
        addTorrentParams.filePaths = torrentInfo.filePaths();

    if (addTorrentParams.filePriorities.isEmpty())
    {
        lt::add_torrent_params p = torrentDescr.ltAddTorrentParams();
        if (p.file_priorities.empty())
        {
            // Use qBittorrent default priority rather than libtorrent's (4)
            addTorrentParams.filePriorities.resize(torrentInfo.filesCount(), BitTorrent::DownloadPriority::Normal);
        }
        else
        {
            addTorrentParams.filePriorities.resize(torrentInfo.filesCount(), BitTorrent::DownloadPriority::Ignored);
            const auto nativeIndexes = torrentInfo.nativeIndexes();
            for (qsizetype i = 0; i < nativeIndexes.size(); ++i)
            {
                const auto ordIndex = static_cast<std::size_t>(BitTorrent::LT::toUnderlyingType(nativeIndexes[i]));
                if (ordIndex < p.file_priorities.size())
                    addTorrentParams.filePriorities[i] = BitTorrent::LT::fromNative(p.file_priorities[ordIndex]);
            }
        }
    }

    m_contentAdaptor = std::make_unique<TorrentContentAdaptor>(torrentInfo, addTorrentParams.filePaths
            , addTorrentParams.filePriorities, [this] { updateDiskSpaceLabel(); });

    const auto contentLayout = static_cast<BitTorrent::TorrentContentLayout>(m_ui->contentLayoutComboBox->currentIndex());
    m_contentAdaptor->applyContentLayout(contentLayout);

    if (BitTorrent::Session::instance()->isExcludedFileNamesEnabled())
    {
        // Check file name blacklist for torrents that are manually added
        QList<BitTorrent::DownloadPriority> priorities = m_contentAdaptor->filePriorities();
        BitTorrent::Session::instance()->applyFilenameFilter(m_contentAdaptor->filePaths(), priorities);
        m_contentAdaptor->prioritizeFiles(priorities);
    }

    m_ui->contentTreeView->setContentHandler(m_contentAdaptor.get());
    if (m_modernLayoutActive && m_storeTreeHeaderState.get().isEmpty())
    {
        m_ui->contentTreeView->setColumnWidth(TorrentContentWidget::Name, 360);
        m_ui->contentTreeView->setColumnWidth(TorrentContentWidget::Size, 90);
        m_ui->contentTreeView->setColumnWidth(TorrentContentWidget::Priority, 85);
    }

    m_filterLine->blockSignals(false);

    updateDiskSpaceLabel();
}

void AddNewTorrentDialog::TMMChanged(int index)
{
    const bool manualMode = (index != 1);
    if (manualMode)
    { // 0 is Manual mode and 1 is Automatic mode. Handle all non 1 values as manual mode.
        populateSavePaths();
        m_ui->groupBoxSavePath->setEnabled(true);
    }
    else
    {
        const auto *session = BitTorrent::Session::instance();

        m_ui->groupBoxSavePath->setEnabled(false);

        m_ui->savePath->blockSignals(true);
        m_ui->savePath->clear();
        const Path savePath = session->categorySavePath(m_ui->categoryComboBox->currentText());
        m_ui->savePath->addItem(savePath);

        m_ui->downloadPath->blockSignals(true);
        m_ui->downloadPath->clear();
        const Path downloadPath = session->categoryDownloadPath(m_ui->categoryComboBox->currentText());
        m_ui->downloadPath->addItem(downloadPath);

        m_ui->groupBoxDownloadPath->blockSignals(true);
        m_ui->groupBoxDownloadPath->setChecked(!downloadPath.isEmpty());
    }

    if (m_modernLayoutActive)
    {
        m_ui->savePath->setEnabled(manualMode);
        m_ui->groupBoxDownloadPath->setEnabled(manualMode);
        m_ui->checkBoxRememberLastSavePath->setEnabled(manualMode);
    }

    updateDiskSpaceLabel();
}

void AddNewTorrentDialog::setupModernLayout()
{
    m_modernLayoutActive = true;

    // Top tab strip (Settings / Content)
    auto *tabFrame = new QFrame(this);
    tabFrame->setObjectName(u"modernPropTabFrame"_s);
    auto *tabLayout = new QHBoxLayout(tabFrame);
    tabLayout->setContentsMargins(12, 0, 12, 0);
    tabLayout->setSpacing(4);

    const auto makeTabButton = [tabFrame](const QString &text)
    {
        auto *btn = new QPushButton(text, tabFrame);
        btn->setProperty("modernPropTab", true);
        btn->setAutoDefault(false);
        btn->setDefault(false);
        btn->setFlat(true);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    m_modernSettingsTabBtn = makeTabButton(m_ui->groupBoxSettings->title());
    m_modernFilesTabBtn = makeTabButton(QCoreApplication::translate("PropertiesWidget", "Content"));
    tabLayout->addWidget(m_modernSettingsTabBtn);
    tabLayout->addWidget(m_modernFilesTabBtn);
    tabLayout->addStretch(1);

    connect(m_modernSettingsTabBtn, &QPushButton::clicked, this, [this]() { setModernTabIndex(0); });
    connect(m_modernFilesTabBtn, &QPushButton::clicked, this, [this]() { setModernTabIndex(1); });

    // Stacked pages
    m_modernStack = new QStackedWidget(this);

    // Page 0: Compact single-column settings
    auto *settingsScroll = new QScrollArea(m_modernStack);
    settingsScroll->setFrameShape(QFrame::NoFrame);
    settingsScroll->setWidgetResizable(true);
    settingsScroll->viewport()->setAutoFillBackground(false);

    auto *settingsPage = new QWidget(settingsScroll);
    m_modernSettingsPage = settingsPage;
    auto *settingsLayout = new QVBoxLayout(settingsPage);
    settingsLayout->setContentsMargins(14, 12, 14, 10);
    settingsLayout->setSpacing(10);

    // Summary card (Size & Free Disk Space — shown once)
    auto *summaryCard = new QFrame(settingsPage);
    summaryCard->setObjectName(u"modernAddSummaryCard"_s);
    auto *summaryLayout = new QHBoxLayout(summaryCard);
    summaryLayout->setContentsMargins(12, 7, 12, 7);
    summaryLayout->setSpacing(8);
    m_ui->labelSize->setObjectName(u"modernSectionHeading"_s);
    m_ui->labelSizeData->setWordWrap(true);
    summaryLayout->addWidget(m_ui->labelSize);
    summaryLayout->addWidget(m_ui->labelSizeData, 1);
    settingsLayout->addWidget(summaryCard);

    // Essential: Save at
    auto *saveSection = new QVBoxLayout;
    saveSection->setSpacing(4);
    auto *saveLabel = new QLabel(m_ui->groupBoxSavePath->title(), settingsPage);
    saveLabel->setObjectName(u"modernSectionHeading"_s);
    saveLabel->setBuddy(m_ui->savePath);
    m_ui->savePath->setMinimumHeight(28);
    saveSection->addWidget(saveLabel);
    saveSection->addWidget(m_ui->savePath);
    settingsLayout->addLayout(saveSection);

    // Essential: Category & Tags side-by-side
    auto *metaRow = new QHBoxLayout;
    metaRow->setSpacing(10);

    auto *categoryCol = new QVBoxLayout;
    categoryCol->setSpacing(4);
    m_ui->labelCategory->setObjectName(u"modernSectionHeading"_s);
    m_ui->categoryComboBox->setFixedHeight(28);
    categoryCol->addWidget(m_ui->labelCategory);
    categoryCol->addWidget(m_ui->categoryComboBox);

    auto *tagsCol = new QVBoxLayout;
    tagsCol->setSpacing(4);
    m_ui->tagsLabel->setObjectName(u"modernSectionHeading"_s);
    m_ui->tagsLineEdit->setFixedHeight(28);
    m_ui->tagsEditButton->setFixedSize(28, 28);
    auto *tagsInputRow = new QHBoxLayout;
    tagsInputRow->setSpacing(4);
    tagsInputRow->addWidget(m_ui->tagsLineEdit, 1);
    tagsInputRow->addWidget(m_ui->tagsEditButton);
    tagsCol->addWidget(m_ui->tagsLabel);
    tagsCol->addLayout(tagsInputRow);

    metaRow->addLayout(categoryCol, 1);
    metaRow->addLayout(tagsCol, 1);
    settingsLayout->addLayout(metaRow);

    // Essential: Start torrent
    settingsLayout->addWidget(m_ui->startTorrentCheckBox);

    // Helper for collapsible hairline sections
    const auto makeCollapsibleHeader = [settingsPage](const QString &title)
    {
        auto *btn = new QToolButton(settingsPage);
        btn->setProperty("modernCollapsibleHeader", true);
        btn->setText(title);
        btn->setCheckable(true);
        btn->setChecked(false);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setIconSize(QSize(13, 13));
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    // Collapsible 1: Advanced options (collapsed by default)
    m_modernAdvancedToggle = makeCollapsibleHeader(QCoreApplication::translate("OptionsDialog", "Advanced"));
    m_modernAdvancedPanel = new QWidget(settingsPage);
    auto *advLayout = new QVBoxLayout(m_modernAdvancedPanel);
    advLayout->setContentsMargins(0, 6, 0, 4);
    advLayout->setSpacing(8);

    auto *combosGrid = new QGridLayout;
    combosGrid->setHorizontalSpacing(10);
    combosGrid->setVerticalSpacing(6);
    m_ui->comboTMM->setFixedHeight(28);
    m_ui->contentLayoutComboBox->setFixedHeight(28);
    m_ui->stopConditionComboBox->setFixedHeight(28);
    combosGrid->addWidget(m_ui->labelTorrentManagementMode, 0, 0);
    combosGrid->addWidget(m_ui->comboTMM, 0, 1);
    combosGrid->addWidget(m_ui->contentLayoutLabel, 1, 0);
    combosGrid->addWidget(m_ui->contentLayoutComboBox, 1, 1);
    combosGrid->addWidget(m_ui->stopConditionLabel, 2, 0);
    combosGrid->addWidget(m_ui->stopConditionComboBox, 2, 1);
    combosGrid->setColumnStretch(1, 1);
    advLayout->addLayout(combosGrid);

    m_ui->groupBoxDownloadPath->setObjectName(u"modernInlineCheckGroup"_s);
    m_ui->groupBoxDownloadPath->setFlat(true);
    m_ui->downloadPath->setMinimumHeight(28);
    advLayout->addWidget(m_ui->groupBoxDownloadPath);

    auto *checksGrid = new QGridLayout;
    checksGrid->setHorizontalSpacing(12);
    checksGrid->setVerticalSpacing(6);
    checksGrid->addWidget(m_ui->checkBoxRememberLastSavePath, 0, 0);
    checksGrid->addWidget(m_ui->defaultCategoryCheckbox, 0, 1);
    checksGrid->addWidget(m_ui->addToQueueTopCheckBox, 1, 0);
    checksGrid->addWidget(m_ui->seedModeCheckBox, 1, 1);
    checksGrid->addWidget(m_ui->sequentialCheckBox, 2, 0);
    checksGrid->addWidget(m_ui->firstLastCheckBox, 2, 1);
    checksGrid->addWidget(m_ui->doNotDeleteTorrentCheckBox, 3, 0, 1, 2);
    advLayout->addLayout(checksGrid);

    m_modernAdvancedPanel->setVisible(false);
    connect(m_modernAdvancedToggle, &QToolButton::toggled, this, [this](const bool open)
    {
        m_modernAdvancedPanel->setVisible(open);
        updateModernThemeAssets();
        updateModernDialogSize();
    });

    settingsLayout->addWidget(m_modernAdvancedToggle);
    settingsLayout->addWidget(m_modernAdvancedPanel);

    // Collapsible 2: Torrent information (collapsed by default)
    m_modernDetailsToggle = makeCollapsibleHeader(m_ui->infoGroup->title());
    m_modernDetailsPanel = new QWidget(settingsPage);
    auto *detailsGrid = new QGridLayout(m_modernDetailsPanel);
    detailsGrid->setContentsMargins(0, 6, 0, 4);
    detailsGrid->setHorizontalSpacing(10);
    detailsGrid->setVerticalSpacing(6);
    detailsGrid->addWidget(m_ui->labelDate, 0, 0);
    detailsGrid->addWidget(m_ui->labelDateData, 0, 1);
    detailsGrid->addWidget(m_ui->labelInfohash1, 1, 0);
    detailsGrid->addWidget(m_ui->labelInfohash1Data, 1, 1);
    detailsGrid->addWidget(m_ui->labelInfohash2, 2, 0);
    detailsGrid->addWidget(m_ui->labelInfohash2Data, 2, 1);
    detailsGrid->addWidget(m_ui->labelComment, 3, 0, Qt::AlignTop);
    detailsGrid->addWidget(m_ui->scrollArea, 3, 1);
    detailsGrid->setColumnStretch(1, 1);

    m_modernDetailsPanel->setVisible(false);
    connect(m_modernDetailsToggle, &QToolButton::toggled, this, [this](const bool open)
    {
        m_modernDetailsPanel->setVisible(open);
        updateModernThemeAssets();
        updateModernDialogSize();
    });

    settingsLayout->addWidget(m_modernDetailsToggle);
    settingsLayout->addWidget(m_modernDetailsPanel);
    settingsLayout->addStretch(1);

    settingsScroll->setWidget(settingsPage);
    m_modernStack->addWidget(settingsScroll);

    // Page 1: Files tree
    m_ui->verticalLayout_5->setContentsMargins(12, 10, 12, 8);
    m_ui->verticalLayout_5->setSpacing(8);
    m_modernStack->addWidget(m_ui->layoutWidget);

    // Hide the legacy two-column splitter container
    m_ui->scrollArea_2->setVisible(false);

    // Consolidate footer into a single clean row
    m_ui->buttonSave->setObjectName(u"modernGhostBtn"_s);
    m_ui->buttonSave->setAutoDefault(false);
    m_ui->buttonSave->setFixedHeight(28);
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

    auto *footerFrame = new QFrame(this);
    footerFrame->setObjectName(u"modernPropTabFrame"_s);
    auto *footerLayout = new QHBoxLayout(footerFrame);
    footerLayout->setContentsMargins(12, 8, 12, 8);
    footerLayout->setSpacing(8);
    footerLayout->addWidget(m_ui->checkBoxNeverShow);
    footerLayout->addWidget(m_ui->progMetaLoading);
    footerLayout->addWidget(m_ui->lblMetaLoading);
    footerLayout->addWidget(m_ui->buttonSave);
    footerLayout->addStretch(1);
    footerLayout->addWidget(m_ui->buttonBox);

    m_ui->AddNewTorrentDialogLayout->setContentsMargins(0, 0, 0, 0);
    m_ui->AddNewTorrentDialogLayout->setSpacing(0);
    m_ui->AddNewTorrentDialogLayout->insertWidget(0, tabFrame);
    m_ui->AddNewTorrentDialogLayout->insertWidget(1, m_modernStack, 1);
    m_ui->AddNewTorrentDialogLayout->addWidget(footerFrame);

    setMinimumSize(460, 300);
    ModernTheme::installRtlGroupBoxFix(this);
    setModernTabIndex(0);
    updateModernThemeAssets();
    connect(UIThemeManager::instance(), &UIThemeManager::themeChanged, this, &AddNewTorrentDialog::updateModernThemeAssets);
}

void AddNewTorrentDialog::setModernTabIndex(const int index)
{
    if (!m_modernStack)
        return;

    const int prevIndex = m_modernStack->currentIndex();
    if ((prevIndex == 1) && (index == 0) && isVisible())
        m_storeModernDialogSize = size();

    m_modernStack->setCurrentIndex(index);

    // Let QStackedWidget shrink cleanly to the compact Settings page when Files tab is inactive
    if (QWidget *filesPage = m_modernStack->widget(1))
    {
        filesPage->setSizePolicy(
            (index == 1) ? QSizePolicy::Preferred : QSizePolicy::Ignored,
            (index == 1) ? QSizePolicy::Preferred : QSizePolicy::Ignored);
    }

    const auto applyActive = [](QPushButton *btn, const bool active)
    {
        if (!btn)
            return;
        btn->setProperty("modernPropTabActive", active);
        btn->style()->unpolish(btn);
        btn->style()->polish(btn);
    };
    applyActive(m_modernSettingsTabBtn, index == 0);
    applyActive(m_modernFilesTabBtn, index == 1);

    updateModernDialogSize();
}

void AddNewTorrentDialog::updateModernDialogSize()
{
    if (!m_modernLayoutActive || !m_modernStack)
        return;

    if (m_modernStack->currentIndex() == 1)
    {
        const QSize stored = m_storeModernDialogSize;
        const int targetW = (stored.isValid() && (stored.width() >= 600)) ? stored.width() : 680;
        const int targetH = (stored.isValid() && (stored.height() >= 460)) ? stored.height() : 520;
        resize(targetW, targetH);
    }
    else
    {
        // Compact height tightly fitted to the active Settings content (zero wasted empty space)
        if (m_modernSettingsPage && m_modernSettingsPage->layout())
            m_modernSettingsPage->layout()->activate();

        const int contentH = m_modernSettingsPage ? m_modernSettingsPage->sizeHint().height() : 280;
        const int chromeH = 84; // top tab bar + footer bar
        const int targetH = std::clamp(contentH + chromeH, 330, 560);
        resize(500, targetH);
    }

    if (const QScreen *scr = screen())
    {
        const QRect avail = scr->availableGeometry().adjusted(12, 12, -12, -12);
        const int clampedW = qMin(width(), avail.width());
        const int clampedH = qMin(height(), avail.height());
        if ((clampedW != width()) || (clampedH != height()))
            resize(clampedW, clampedH);

        QRect geo = geometry();
        if ((geo.x() + geo.width()) > (avail.x() + avail.width()))
            geo.moveRight(avail.x() + avail.width() - 1);
        if (geo.x() < avail.x())
            geo.moveLeft(avail.x());
        if ((geo.y() + geo.height()) > (avail.y() + avail.height()))
            geo.moveBottom(avail.y() + avail.height() - 1);
        if (geo.y() < avail.y())
            geo.moveTop(avail.y());
        move(geo.topLeft());
    }

    if (isVisible())
        Utils::Gui::constrainToScreen(this);
}

void AddNewTorrentDialog::updateModernThemeAssets()
{
    const auto *themeMgr = UIThemeManager::instance();
    if (!themeMgr || !themeMgr->isModernThemeActive())
        return;

    const bool dark = themeMgr->isModernDarkMode();
    const ModernTheme::SurfaceTokens surfaces = ModernTheme::surfaceTokens(dark);
    ModernTheme::applyWindowTitleBarTheme(this, dark);

    if (m_modernAdvancedToggle)
    {
        const QString iconName = m_modernAdvancedToggle->isChecked() ? u"chevron-up"_s : u"chevron-down"_s;
        m_modernAdvancedToggle->setIcon(ModernTheme::tintedIcon(iconName, surfaces.textMeta, 13));
    }
    if (m_modernDetailsToggle)
    {
        const QString iconName = m_modernDetailsToggle->isChecked() ? u"chevron-up"_s : u"chevron-down"_s;
        m_modernDetailsToggle->setIcon(ModernTheme::tintedIcon(iconName, surfaces.textMeta, 13));
    }
}

AddNewTorrentDialog::TorrentContentAdaptor::TorrentContentAdaptor(const BitTorrent::TorrentInfo &torrentInfo
        , PathList &filePaths, QList<BitTorrent::DownloadPriority> &filePriorities, std::function<void ()> onFilePrioritiesChanged)
    : m_torrentInfo {torrentInfo}
    , m_filePaths {filePaths}
    , m_filePriorities {filePriorities}
    , m_onFilePrioritiesChanged {std::move(onFilePrioritiesChanged)}
{
    Q_ASSERT(filePaths.isEmpty() || (filePaths.size() == m_torrentInfo.filesCount()));

    m_originalRootFolder = Path::findRootFolder(m_torrentInfo.filePaths());
    m_currentContentLayout = (m_originalRootFolder.isEmpty()
            ? BitTorrent::TorrentContentLayout::NoSubfolder
            : BitTorrent::TorrentContentLayout::Subfolder);

    if (const int fileCount = filesCount(); !m_filePriorities.isEmpty() && (fileCount >= 0))
        m_filePriorities.resize(fileCount, BitTorrent::DownloadPriority::Normal);
}

bool AddNewTorrentDialog::TorrentContentAdaptor::hasMetadata() const
{
    return m_torrentInfo.isValid();
}

int AddNewTorrentDialog::TorrentContentAdaptor::filesCount() const
{
    return m_torrentInfo.filesCount();
}

qlonglong AddNewTorrentDialog::TorrentContentAdaptor::fileSize(const int index) const
{
    Q_ASSERT((index >= 0) && (index < filesCount()));
    return m_torrentInfo.fileSize(index);
}

Path AddNewTorrentDialog::TorrentContentAdaptor::filePath(const int index) const
{
    Q_ASSERT((index >= 0) && (index < filesCount()));
    return (m_filePaths.isEmpty() ? m_torrentInfo.filePath(index) : m_filePaths.at(index));
}

PathList AddNewTorrentDialog::TorrentContentAdaptor::filePaths() const
{
    return (m_filePaths.isEmpty() ? m_torrentInfo.filePaths() : m_filePaths);
}

QList<BitTorrent::DownloadPriority> AddNewTorrentDialog::TorrentContentAdaptor::filePriorities() const
{
    return m_filePriorities.isEmpty()
            ? QList<BitTorrent::DownloadPriority>(filesCount(), BitTorrent::DownloadPriority::Normal)
            : m_filePriorities;
}

QList<qreal> AddNewTorrentDialog::TorrentContentAdaptor::filesProgress() const
{
    return QList<qreal>(filesCount(), 0);
}

QFuture<QList<qreal>> AddNewTorrentDialog::TorrentContentAdaptor::fetchAvailableFileFractions() const
{
    return QtFuture::makeReadyValueFuture(QList<qreal>(filesCount(), 0));
}

Path AddNewTorrentDialog::TorrentContentAdaptor::actualStorageLocation() const
{
    return {};
}

Path AddNewTorrentDialog::TorrentContentAdaptor::actualFilePath([[maybe_unused]] const int fileIndex) const
{
    return {};
}

void AddNewTorrentDialog::TorrentContentAdaptor::flushCache() const
{
}

void AddNewTorrentDialog::TorrentContentAdaptor::renameFile(const int index, const Path &newFilePath)
{
    Q_ASSERT((index >= 0) && (index < filesCount()));
    if (!((index >= 0) && (index < filesCount()))) [[unlikely]]
        return;

    const Path oldFilePath = filePath(index);
    // We should compare path in a case sensitive manner even on case insensitive
    // platforms since it can be renamed by only changing case of some character(s)
    if (oldFilePath.data() == newFilePath.data())
        return;

    doRenameFile(index, newFilePath);

    emit fileRenamed(index, oldFilePath);
}

void AddNewTorrentDialog::TorrentContentAdaptor::applyContentLayout(const BitTorrent::TorrentContentLayout contentLayout)
{
    Q_ASSERT(hasMetadata());
    Q_ASSERT(!m_filePaths.isEmpty());

    const auto originalContentLayout = (m_originalRootFolder.isEmpty()
            ? BitTorrent::TorrentContentLayout::NoSubfolder
            : BitTorrent::TorrentContentLayout::Subfolder);
    const auto newContentLayout = ((contentLayout == BitTorrent::TorrentContentLayout::Original)
            ? originalContentLayout : contentLayout);
    if (newContentLayout != m_currentContentLayout)
    {
        const PathList oldFilePaths = m_filePaths;

        if (newContentLayout == BitTorrent::TorrentContentLayout::NoSubfolder)
        {
            Path::stripRootFolder(m_filePaths);
        }
        else
        {
            const auto rootFolder = ((originalContentLayout == BitTorrent::TorrentContentLayout::Subfolder)
                    ? m_originalRootFolder : m_filePaths.at(0).removedExtension());
            Path::addRootFolder(m_filePaths, rootFolder);
        }

        m_currentContentLayout = newContentLayout;

        const qsizetype filesCount = m_filePaths.size();
        for (int i = 0; i < filesCount; ++i)
            emit fileRenamed(i, oldFilePaths.at(i));
    }
}

void AddNewTorrentDialog::TorrentContentAdaptor::prioritizeFiles(const QList<BitTorrent::DownloadPriority> &priorities)
{
    Q_ASSERT(priorities.size() == filesCount());
    m_filePriorities = priorities;
    if (m_onFilePrioritiesChanged)
        m_onFilePrioritiesChanged();
}

void AddNewTorrentDialog::TorrentContentAdaptor::doRenameFile(const int index, const Path &newFilePath)
{
    if (m_filePaths.isEmpty())
        m_filePaths = m_torrentInfo.filePaths();

    m_filePaths[index] = newFilePath;
}

void AddNewTorrentDialog::TorrentContentAdaptor::doRenameFolder(const Path &oldFolderPath, const Path &newFolderPath)
{
    QHash<int, Path> renamedFiles;
    renamedFiles.reserve(filesCount());
    for (int i = 0; i < filesCount(); ++i)
    {
        const Path path = filePath(i);
        if (path.hasAncestor(oldFolderPath))
        {
            const Path newFilePath = newFolderPath / oldFolderPath.relativePathOf(path);
            doRenameFile(i, newFilePath);
            renamedFiles.insert(i, path);
        }
    }

    emit folderRenamed(newFolderPath, oldFolderPath, renamedFiles);
}
