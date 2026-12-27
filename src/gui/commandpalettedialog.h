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

#pragma once

#include <functional>

#include <QDialog>
#include <QList>
#include <QString>

class QLineEdit;
class QListWidget;
class QListWidgetItem;

class CommandPaletteDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(CommandPaletteDialog)

public:
    struct CommandEntry
    {
        QString label;
        QString shortcutText;
        std::function<void()> callback;
    };

    explicit CommandPaletteDialog(QWidget *parent = nullptr);

    void setEntries(const QList<CommandEntry> &entries);
    void openAndFocus();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void populateList(const QString &query);
    void activateItem(const QListWidgetItem *item);

    QLineEdit *m_input = nullptr;
    QListWidget *m_list = nullptr;
    QList<CommandEntry> m_entries;
    bool m_activated = false;
};
