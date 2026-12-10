// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QEvent>
#include <QListWidget>
#include <QPalette>
#include <QScopedValueRollback>

// Keep the flat sidebar appearance without freezing the startup palette.
class SidebarList final : public QListWidget
{
public:
    explicit SidebarList(QWidget *parent) : QListWidget(parent)
    {
        updateSidebarPalette();
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QListWidget::changeEvent(event);
        if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
            updateSidebarPalette();
    }

private:
    void updateSidebarPalette()
    {
        if (m_updatingPalette)
            return;
        QScopedValueRollback<bool> guard(m_updatingPalette, true);
        const QPalette inherited = parentWidget()->palette();
        QPalette roles;
        roles.setResolveMask(0);
        // Override only Base. All other roles remain inherited, and each
        // colour group uses its own current Window brush.
        for (auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled})
            roles.setBrush(group, QPalette::Base, inherited.brush(group, QPalette::Window));
        setPalette(roles);
    }

    bool m_updatingPalette = false;
};
