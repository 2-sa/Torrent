/*
 * Bittorrent Client using Qt and libtorrent.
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

#include "proptabbar.h"

#include <QButtonGroup>
#include <QFocusEvent>
#include <QKeySequence>
#include <QPushButton>
#include <QSpacerItem>
#include <QStyle>

#include "base/global.h"
#include "gui/uithememanager.h"

namespace
{
    class PropTabButton final : public QPushButton
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(PropTabButton)

    public:
        using QPushButton::QPushButton;

        void setPersistentDown(const bool down)
        {
            m_persistentDown = down;
            setDown(down);
            setProperty("modernPropTabActive", down);
            if (QStyle *st = style())
            {
                st->unpolish(this);
                st->polish(this);
            }
        }

    private:
        void focusOutEvent(QFocusEvent *event) override
        {
            QPushButton::focusOutEvent(event);
            if (m_persistentDown)
                setDown(true);
        }

        bool m_persistentDown = false;
    };
}

PropTabBar::PropTabBar(QWidget *parent)
    : QHBoxLayout(parent)
{
    const bool modernTheme = UIThemeManager::instance()->isModernThemeActive();
    setAlignment(modernTheme ? Qt::AlignVCenter : (Qt::AlignLeft | Qt::AlignCenter));
    setSpacing(modernTheme ? 2 : 3);
    m_btnGroup = new QButtonGroup(this);

    const auto makeTabButton = [&](const QIcon &icon, const QString &text, const QKeySequence &shortcut, const int id)
    {
        auto *btn = new PropTabButton(text, parent);
#ifndef Q_OS_MACOS
        if (!modernTheme)
            btn->setIcon(icon);
#else
        Q_UNUSED(icon);
#endif
        if (modernTheme)
        {
            btn->setProperty("modernPropTab", true);
            btn->setProperty("modernPropTabActive", false);
            btn->setFlat(true);
            btn->setCursor(Qt::PointingHandCursor);
        }
        btn->setShortcut(shortcut);
        addWidget(btn);
        m_btnGroup->addButton(btn, id);
    };

    // General tab
    makeTabButton(UIThemeManager::instance()->getIcon(u"help-about"_s, u"document-properties"_s),
        tr("General"), Qt::ALT | Qt::Key_G, MainTab);
    // Trackers tab
    makeTabButton(UIThemeManager::instance()->getIcon(u"trackers"_s, u"network-server"_s),
        tr("Trackers"), Qt::ALT | Qt::Key_C, TrackersTab);
    // Peers tab
    makeTabButton(UIThemeManager::instance()->getIcon(u"peers"_s),
        tr("Peers"), Qt::ALT | Qt::Key_R, PeersTab);
    // URL seeds tab
    makeTabButton(UIThemeManager::instance()->getIcon(u"network-server"_s),
        tr("HTTP Sources"), Qt::ALT | Qt::Key_B, URLSeedsTab);
    // Files tab
    makeTabButton(UIThemeManager::instance()->getIcon(u"directory"_s),
        tr("Content"), Qt::ALT | Qt::Key_Z, FilesTab);
    // Spacer
    if (!modernTheme)
        addItem(new QSpacerItem(0, 0, QSizePolicy::Expanding, QSizePolicy::Fixed));
    // Speed tab
    makeTabButton(UIThemeManager::instance()->getIcon(u"chart-line"_s),
        tr("Speed"), Qt::ALT | Qt::Key_D, SpeedTab);
    if (modernTheme)
        addItem(new QSpacerItem(0, 0, QSizePolicy::Expanding, QSizePolicy::Fixed));
    // SIGNAL/SLOT
    connect(m_btnGroup, &QButtonGroup::idClicked
            , this, &PropTabBar::setCurrentIndex);
}

int PropTabBar::currentIndex() const
{
    return m_currentIndex;
}

void PropTabBar::setCurrentIndex(int index)
{
    if (index >= m_btnGroup->buttons().size())
        index = 0;
    // If asked to hide or if the currently selected tab is clicked
    if ((index < 0) || (m_currentIndex == index))
    {
        if (m_currentIndex >= 0)
        {
          static_cast<PropTabButton *>(m_btnGroup->button(m_currentIndex))->setPersistentDown(false);
          m_currentIndex = -1;
          emit visibilityToggled(false);
        }
        return;
    }
    // Unselect previous tab
    if (m_currentIndex >= 0)
    {
        static_cast<PropTabButton *>(m_btnGroup->button(m_currentIndex))->setPersistentDown(false);
    }
    else
    {
        // Nothing was selected, show!
        emit visibilityToggled(true);
    }
    // Select the new button
    static_cast<PropTabButton *>(m_btnGroup->button(index))->setPersistentDown(true);
    m_currentIndex = index;
    // Emit the signal
    emit tabChanged(index);
}

#include "proptabbar.moc"
