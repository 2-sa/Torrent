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

#include "commandpalettedialog.h"

#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QVariant>
#include <QVBoxLayout>

using namespace Qt::Literals::StringLiterals;

CommandPaletteDialog::CommandPaletteDialog(QWidget *parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setObjectName(u"commandPaletteDialog"_s);
    setFixedWidth(520);
    setMaximumHeight(420);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_input = new QLineEdit(this);
    m_input->setObjectName(u"commandPaletteInput"_s);
    m_input->setPlaceholderText(tr("Type a command or search torrents..."));
    m_input->setClearButtonEnabled(true);
    m_input->installEventFilter(this);

    m_list = new QListWidget(this);
    m_list->setObjectName(u"commandPaletteList"_s);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setUniformItemSizes(true);
    m_list->installEventFilter(this);

    layout->addWidget(m_input);
    layout->addWidget(m_list, 1);

    connect(m_input, &QLineEdit::textChanged, this, &CommandPaletteDialog::populateList);
    connect(m_list, &QListWidget::itemClicked, this, &CommandPaletteDialog::activateItem);
}

void CommandPaletteDialog::setEntries(const QList<CommandEntry> &entries)
{
    m_entries = entries;
    populateList(m_input->text());
}

void CommandPaletteDialog::openAndFocus()
{
    m_activated = false;
    m_input->clear();
    populateList({});

    if (parentWidget())
    {
        const QPoint topLeft = parentWidget()->mapToGlobal(QPoint(0, 0));
        const int x = topLeft.x() + (parentWidget()->width() - width()) / 2;
        const int y = topLeft.y() + qMax(64, parentWidget()->height() / 6);
        move(x, y);
    }

    show();
    raise();
    activateWindow();
    m_input->setFocus(Qt::PopupFocusReason);
}

bool CommandPaletteDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (((watched == m_input) || (watched == m_list)) && (event->type() == QEvent::KeyPress))
    {
        const auto *keyEvent = static_cast<QKeyEvent *>(event);
        switch (keyEvent->key())
        {
        case Qt::Key_Down:
            if (m_list->count() > 0)
            {
                const int nextRow = (m_list->currentRow() + 1) % m_list->count();
                m_list->setCurrentRow(nextRow);
            }
            return true;
        case Qt::Key_Up:
            if (m_list->count() > 0)
            {
                const int prevRow = (m_list->currentRow() <= 0) ? (m_list->count() - 1) : (m_list->currentRow() - 1);
                m_list->setCurrentRow(prevRow);
            }
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            activateItem(m_list->currentItem());
            return true;
        case Qt::Key_Escape:
            reject();
            return true;
        default:
            break;
        }
    }

    return QDialog::eventFilter(watched, event);
}

void CommandPaletteDialog::populateList(const QString &query)
{
    m_list->clear();
    const QString needle = query.trimmed();

    for (qsizetype i = 0; i < m_entries.size(); ++i)
    {
        const CommandEntry &entry = m_entries[i];
        if (!needle.isEmpty() && !entry.label.contains(needle, Qt::CaseInsensitive))
            continue;

        const QString text = entry.shortcutText.isEmpty()
            ? entry.label
            : u"%1   [%2]"_s.arg(entry.label, entry.shortcutText);

        auto *item = new QListWidgetItem(text, m_list);
        item->setData(Qt::UserRole, QVariant::fromValue(i));
    }

    if (m_list->count() > 0)
        m_list->setCurrentRow(0);
}

void CommandPaletteDialog::activateItem(const QListWidgetItem *item)
{
    if (m_activated || !item)
        return;

    const qsizetype index = item->data(Qt::UserRole).value<qsizetype>();
    if ((index < 0) || (index >= m_entries.size()))
        return;

    m_activated = true;
    const auto callback = m_entries[index].callback;
    accept();
    if (callback)
        callback();
}
