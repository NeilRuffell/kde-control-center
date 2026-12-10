// SPDX-License-Identifier: GPL-2.0-or-later
#include "sidebarlist.h"

#include <QApplication>
#include <QDebug>
#include <QVBoxLayout>

static QPalette makePalette(bool dark)
{
    QPalette p;
    for (auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        const int shift = group == QPalette::Active ? 0 : group == QPalette::Inactive ? 5 : 10;
        const int window = (dark ? 55 : 225) + shift;
        const int text = (dark ? 220 : 30) + shift;
        p.setColor(group, QPalette::Window, QColor(window, window, window));
        p.setColor(group, QPalette::Base, QColor(dark ? 30 : 255, dark ? 30 : 255, dark ? 30 : 255));
        p.setColor(group, QPalette::Text, QColor(text, text, text));
        p.setColor(group, QPalette::WindowText, QColor(text, text, text));
        p.setColor(group, QPalette::Highlight, dark ? QColor("#f07746") : QColor("#397fba"));
        p.setColor(group, QPalette::HighlightedText, dark ? Qt::black : Qt::white);
    }
    return p;
}

static void verify(const SidebarList &list, const QPalette &source)
{
    for (const QWidget *widget : {static_cast<const QWidget *>(&list),
                                  static_cast<const QWidget *>(list.viewport())}) {
        for (auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            for (auto role : {QPalette::Base, QPalette::Window, QPalette::Text,
                              QPalette::WindowText, QPalette::Highlight, QPalette::HighlightedText}) {
                const auto expected = source.brush(group, role == QPalette::Base ? QPalette::Window : role);
                if (widget->palette().brush(group, role) != expected)
                    qFatal("Stale palette: group %d role %d", int(group), int(role));
            }
        }
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setPalette(makePalette(true));
    QWidget parent;
    auto *layout = new QVBoxLayout(&parent);
    SidebarList groups(&parent), tasks(&parent);
    groups.addItem("Groups");
    tasks.addItem("Common Tasks");
    layout->addWidget(&groups);
    layout->addWidget(&tasks);
    parent.show();
    for (bool dark : {true, false, true, false, true, false}) {
        app.setPalette(makePalette(dark));
        app.processEvents();
        verify(groups, parent.palette());
        verify(tasks, parent.palette());
        tasks.setEnabled(false);
        tasks.hide();
        app.processEvents();
        verify(tasks, parent.palette());
        tasks.setEnabled(true);
        tasks.show();
    }
    // Parent-local palette changes must follow the same path.
    parent.setPalette(makePalette(true));
    app.processEvents();
    verify(groups, parent.palette());
    verify(tasks, parent.palette());
    parent.setPalette(QPalette());
    app.processEvents();
    verify(groups, parent.palette());
    verify(tasks, parent.palette());
    qInfo("PASS: repeated live palette changes, both sidebar lists and viewports, all colour groups");
}
