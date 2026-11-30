/*
 * SPDX-FileCopyrightText: 2026 Neil Ruffell
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * KCM discovery adapted from plasma-gnome2-menubar (GPL-2.0-or-later).
 */

#include <KAuthorized>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KPluginMetaData>
#include <KRuntimePlatform>

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMenu>
#include <QSettings>
#include <QStyle>
#include <QAction>
#include <QMultiHash>
#include <QProcess>
#include <QScrollArea>
#include <QScrollBar>
#include <QPalette>
#include <QFont>
#include <QSizePolicy>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>
#include <QWidget>
#include <QEvent>

#include <algorithm>
#include <functional>
#include <utility>

namespace
{
struct PreferenceCategory {
    QString id;
    QString name;
    QString icon;
    QString parent;
    int weight = 100;
};

struct PreferenceModule {
    QString id;
    QString name;
    QString icon;
    QString parent;
    QString description;
    QStringList keywords;
    int weight = 100;
};


QVariantMap moduleMap(const PreferenceModule &module)
{
    return {
        {QStringLiteral("type"), QStringLiteral("item")},
        {QStringLiteral("kind"), QStringLiteral("kcm")},
        {QStringLiteral("id"), module.id},
        {QStringLiteral("name"), module.name},
        {QStringLiteral("icon"), module.icon},
        {QStringLiteral("weight"), module.weight},
        {QStringLiteral("description"), module.description},
        {QStringLiteral("keywords"), module.keywords},
    };
}

bool preferenceLess(const QVariant &left, const QVariant &right)
{
    const QVariantMap a = left.toMap();
    const QVariantMap b = right.toMap();
    const int aw = a.value(QStringLiteral("weight"), 100).toInt();
    const int bw = b.value(QStringLiteral("weight"), 100).toInt();
    if (aw != bw) {
        return aw < bw;
    }
    return a.value(QStringLiteral("name")).toString().localeAwareCompare(b.value(QStringLiteral("name")).toString()) < 0;
}

QVariantList preferenceTree()
{
    QHash<QString, PreferenceCategory> categories;

    const QStringList categoryDirs = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation,
                                                                QStringLiteral("systemsettings/categories"),
                                                                QStandardPaths::LocateDirectory);
    for (const QString &directoryPath : categoryDirs) {
        const QDir directory(directoryPath);
        const QFileInfoList files = directory.entryInfoList({QStringLiteral("*.desktop")}, QDir::Files, QDir::Name);
        for (const QFileInfo &fileInfo : files) {
            KDesktopFile desktopFile(fileInfo.absoluteFilePath());
            const KConfigGroup group = desktopFile.desktopGroup();

            const QString id = group.readEntry(QStringLiteral("X-KDE-System-Settings-Category"));
            if (id.isEmpty() || categories.contains(id)) {
                continue;
            }

            QString parent = group.readEntry(QStringLiteral("X-KDE-System-Settings-Parent-Category-V2"));
            if (parent.isEmpty()) {
                parent = group.readEntry(QStringLiteral("X-KDE-System-Settings-Parent-Category"));
            }

            PreferenceCategory category;
            category.id = id;
            category.name = desktopFile.readName();
            if (category.name.isEmpty()) {
                category.name = id;
            }
            category.icon = desktopFile.readIcon();
            category.parent = parent;
            category.weight = group.readEntry(QStringLiteral("X-KDE-Weight"), 100);
            categories.insert(id, category);
        }
    }

    QHash<QString, PreferenceModule> modules;

    // Match System Settings' findKCMsMetaData(SystemSettings) discovery rules:
    // use KPluginMetaData namespaces, respect Qt platform/form-factor metadata,
    // and honor KAuthorized control-module policy. KPluginMetaData resolves Qt
    // library paths itself, so this is distro-independent.
    const auto systemSettingsFilter = [](const KPluginMetaData &metaData) {
        const QStringList supportedPlatforms = metaData.value(
            QStringLiteral("X-KDE-OnlyShowOnQtPlatforms"), QStringList());
        if (!supportedPlatforms.isEmpty()) {
            const QString platformName = qGuiApp->platformName();
            const bool platformMatches = std::any_of(
                supportedPlatforms.cbegin(),
                supportedPlatforms.cend(),
                [&platformName](const QString &platform) {
                    return platformName.startsWith(platform);
                });
            if (!platformMatches) {
                return false;
            }
        }

        QStringList runtimePlatforms = KRuntimePlatform::runtimePlatform();
        if (runtimePlatforms.isEmpty()) {
            runtimePlatforms.append(QStringLiteral("desktop"));
        }

        const QStringList formFactors = metaData.formFactors();
        if (formFactors.isEmpty() || formFactors.contains(QStringLiteral("all"))) {
            return true;
        }

        return std::any_of(
            formFactors.cbegin(),
            formFactors.cend(),
            [&runtimePlatforms](const QString &formFactor) {
                return runtimePlatforms.contains(formFactor);
            });
    };

    QList<KPluginMetaData> pluginList = KPluginMetaData::findPlugins(
        QStringLiteral("plasma/kcms"), systemSettingsFilter);
    pluginList += KPluginMetaData::findPlugins(
        QStringLiteral("plasma/kcms/systemsettings"), systemSettingsFilter);
    pluginList += KPluginMetaData::findPlugins(
        QStringLiteral("plasma/kcms/systemsettings_qwidgets"), systemSettingsFilter);

    for (const KPluginMetaData &metaData : std::as_const(pluginList)) {
        if (!metaData.isValid()
            || metaData.isHidden()
            || !KAuthorized::authorizeControlModule(metaData.pluginId())) {
            continue;
        }

        QString parent = metaData.value(
            QStringLiteral("X-KDE-System-Settings-Parent-Category-V2"), QString());
        if (parent.isEmpty()) {
            parent = metaData.value(
                QStringLiteral("X-KDE-System-Settings-Parent-Category"), QString());
        }
        if (parent.isEmpty() || parent == QLatin1String("rootcategory") || parent == QLatin1String("lost-and-found")) {
            continue;
        }

        const QString id = metaData.pluginId();
        const QString displayName = metaData.name();
        // System Settings uses KPluginMetaData::name() as the visible module
        // label. A raw plugin ID is an implementation detail, not a user-facing
        // fallback; if a metadata candidate has no display name, ignore it so a
        // named candidate from another System Settings namespace can win.
        if (id.isEmpty() || displayName.isEmpty() || modules.contains(id)) {
            continue;
        }

        PreferenceModule module;
        module.id = id;
        module.name = displayName;
        module.icon = metaData.iconName().isEmpty() ? QStringLiteral("preferences-system") : metaData.iconName();
        module.parent = parent;
        module.description = metaData.description();
        module.keywords = metaData.value(QStringLiteral("X-KDE-Keywords"), QStringList());
        module.weight = metaData.value(QStringLiteral("X-KDE-Weight"), 100);
        modules.insert(id, module);
    }

    QMultiHash<QString, QString> childCategories;
    for (auto it = categories.cbegin(); it != categories.cend(); ++it) {
        const PreferenceCategory &category = it.value();
        if (!category.parent.isEmpty() && categories.contains(category.parent)) {
            childCategories.insert(category.parent, category.id);
        }
    }

    QMultiHash<QString, QString> childModules;
    QStringList looseModules;
    for (auto it = modules.cbegin(); it != modules.cend(); ++it) {
        if (categories.contains(it.value().parent)) {
            childModules.insert(it.value().parent, it.key());
        } else {
            looseModules.append(it.key());
        }
    }

    std::function<QVariantMap(const QString &)> serializeCategory;
    serializeCategory = [&](const QString &categoryId) -> QVariantMap {
        const PreferenceCategory category = categories.value(categoryId);
        QVariantList children;

        const QList<QString> categoryChildren = childCategories.values(categoryId);
        for (const QString &childId : categoryChildren) {
            const QVariantMap child = serializeCategory(childId);
            if (!child.value(QStringLiteral("children")).toList().isEmpty()) {
                children.append(child);
            }
        }

        const QList<QString> moduleChildren = childModules.values(categoryId);
        for (const QString &moduleId : moduleChildren) {
            children.append(moduleMap(modules.value(moduleId)));
        }

        std::sort(children.begin(), children.end(), preferenceLess);

        return {
            {QStringLiteral("type"), QStringLiteral("category")},
            {QStringLiteral("id"), category.id},
            {QStringLiteral("name"), category.name},
            {QStringLiteral("icon"), category.icon},
            {QStringLiteral("weight"), category.weight},
            {QStringLiteral("children"), children},
        };
    };

    QVariantList result;
    for (auto it = categories.cbegin(); it != categories.cend(); ++it) {
        const PreferenceCategory &category = it.value();
        const bool isRoot = category.parent.isEmpty() || category.parent == QLatin1String("rootcategory") || !categories.contains(category.parent);
        if (!isRoot || category.id == QLatin1String("rootcategory") || category.id == QLatin1String("lost-and-found")) {
            continue;
        }

        const QVariantMap serialized = serializeCategory(category.id);
        if (!serialized.value(QStringLiteral("children")).toList().isEmpty()) {
            result.append(serialized);
        }
    }

    if (!looseModules.isEmpty()) {
        QVariantList otherChildren;
        for (const QString &moduleId : std::as_const(looseModules)) {
            otherChildren.append(moduleMap(modules.value(moduleId)));
        }
        std::sort(otherChildren.begin(), otherChildren.end(), preferenceLess);
        result.append(QVariantMap{
            {QStringLiteral("type"), QStringLiteral("category")},
            {QStringLiteral("id"), QStringLiteral("other")},
            {QStringLiteral("name"), QObject::tr("Other")},
            {QStringLiteral("icon"), QStringLiteral("preferences-other")},
            {QStringLiteral("weight"), 10000},
            {QStringLiteral("children"), otherChildren},
        });
    }

    std::sort(result.begin(), result.end(), preferenceLess);
    return result;
}

struct Section {
    QString name;
    QString icon;
    QWidget *widget = nullptr;
    QGridLayout *grid = nullptr;
    QList<QToolButton *> buttons;
    QListWidgetItem *navigation = nullptr;
};

void collectModules(const QVariantList &nodes, QVariantList &modules)
{
    for (const QVariant &value : nodes) {
        const QVariantMap node = value.toMap();
        if (node.value(QStringLiteral("type")).toString() == QLatin1String("category")) {
            collectModules(node.value(QStringLiteral("children")).toList(), modules);
        } else {
            modules.append(value);
        }
    }
}

class ControlCenter final : public QWidget
{
public:
    ControlCenter()
    {
        setWindowTitle(tr("Control Center"));
        setWindowIcon(QIcon::fromTheme(QStringLiteral("preferences-system")));
        resize(900, 620);
        setMinimumSize(520, 360);

        auto *layout = new QHBoxLayout(this);
        auto *sidebar = new QWidget(this);
        auto *sidebarLayout = new QVBoxLayout(sidebar);
        sidebarLayout->setContentsMargins(0, 0, 0, 0);
        auto *filterLabel = new QLabel(tr("&Filter"), sidebar);
        QFont sidebarHeadingFont = filterLabel->font();
        sidebarHeadingFont.setBold(true);
        filterLabel->setFont(sidebarHeadingFont);
        filterLabel->setForegroundRole(QPalette::Link);
        m_filter = new QLineEdit(sidebar);
        m_filter->setClearButtonEnabled(true);
        m_filter->addAction(QIcon::fromTheme(QStringLiteral("edit-find")), QLineEdit::LeadingPosition);
        filterLabel->setBuddy(m_filter);
        sidebarLayout->addWidget(filterLabel);
        sidebarLayout->addWidget(m_filter);

        auto *groupsLabel = new QLabel(tr("Groups"), sidebar);
        groupsLabel->setFont(sidebarHeadingFont);
        groupsLabel->setForegroundRole(QPalette::Link);
        QFont headingFont = sidebarHeadingFont;
        if (headingFont.pointSizeF() > 0) {
            headingFont.setPointSizeF(headingFont.pointSizeF() * 1.15);
        } else if (headingFont.pixelSize() > 0) {
            headingFont.setPixelSize(qRound(headingFont.pixelSize() * 1.15));
        }
        sidebarLayout->addWidget(groupsLabel);
        m_navigation = new QListWidget(sidebar);
        m_navigation->setFrameShape(QFrame::NoFrame);
        m_navigation->setSelectionMode(QAbstractItemView::NoSelection);
        QPalette navigationPalette = m_navigation->palette();
        navigationPalette.setColor(QPalette::Base, navigationPalette.color(QPalette::Window));
        m_navigation->setPalette(navigationPalette);
        m_navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        sidebarLayout->addWidget(m_navigation);
        m_navigation->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        auto *tasksLabel = new QLabel(tr("Common Tasks"), sidebar);
        tasksLabel->setFont(sidebarHeadingFont);
        tasksLabel->setForegroundRole(QPalette::Link);
        sidebarLayout->addWidget(tasksLabel);
        m_tasks = new QListWidget(sidebar);
        m_tasks->setFrameShape(QFrame::NoFrame);
        m_tasks->setSelectionMode(QAbstractItemView::NoSelection);
        m_tasks->setPalette(navigationPalette);
        m_tasks->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_tasks->setWordWrap(true);
        m_tasks->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        sidebarLayout->addWidget(m_tasks);
        m_tasksHint = new QLabel(tr("Right-click a setting to add it here."), sidebar);
        m_tasksHint->setWordWrap(true);
        sidebarLayout->addWidget(m_tasksHint);
        sidebarLayout->addStretch();
        sidebar->setMinimumWidth(170);
        auto *sidebarScroll = new QScrollArea(this);
        sidebarScroll->setFrameShape(QFrame::NoFrame);
        sidebarScroll->setWidgetResizable(true);
        sidebarScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        sidebarScroll->setWidget(sidebar);
        sidebarScroll->viewport()->setAutoFillBackground(false);
        layout->addWidget(sidebarScroll);

        m_scroll = new QScrollArea(this);
        m_scroll->setWidgetResizable(true);
        m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        m_content = new QWidget;
        m_content->setBackgroundRole(QPalette::Base);
        m_content->setAutoFillBackground(true);
        m_sectionsLayout = new QVBoxLayout(m_content);
        m_sectionsLayout->setSpacing(12);
        m_scroll->setWidget(m_content);
        layout->addWidget(m_scroll, 1);

        for (const QVariant &value : preferenceTree()) {
            const QVariantMap category = value.toMap();
            QVariantList modules;
            collectModules(category.value(QStringLiteral("children")).toList(), modules);
            if (modules.isEmpty()) {
                continue;
            }
            std::sort(modules.begin(), modules.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value(QStringLiteral("name")).toString().localeAwareCompare(
                    b.toMap().value(QStringLiteral("name")).toString()) < 0;
            });
            addSection(category, modules, headingFont);
        }

        int navigationWidth = 170;
        for (const auto &section : std::as_const(m_sections)) {
            navigationWidth = qMax(navigationWidth, m_navigation->fontMetrics().horizontalAdvance(section.name) + 24);
        }
        sidebar->setMinimumWidth(navigationWidth);
        sidebarScroll->setFixedWidth(navigationWidth + style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, sidebarScroll));
        m_pinned = QSettings().value(QStringLiteral("commonTasks")).toStringList();
        connect(m_tasks, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) { launchModule(item->data(Qt::UserRole).toString()); });
        connect(m_tasks, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) { launchModule(item->data(Qt::UserRole).toString()); });
        m_tasks->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(m_tasks, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
            auto *item = m_tasks->itemAt(pos);
            if (!item) return;
            const QString id = item->data(Qt::UserRole).toString();
            QMenu menu(this);
            QAction *remove = menu.addAction(tr("Remove from Common Tasks"));
            if (menu.exec(m_tasks->viewport()->mapToGlobal(pos)) == remove) togglePinned(id);
        });
        refreshTasks();

        m_empty = new QLabel(m_sections.isEmpty() ? tr("No settings modules were found.") : tr("No matching settings."), m_content);
        m_empty->setAlignment(Qt::AlignCenter);
        m_sectionsLayout->addWidget(m_empty);
        m_sectionsLayout->addStretch();
        connect(m_filter, &QLineEdit::textChanged, this, [this] {
            updateSections();
            m_scroll->verticalScrollBar()->setValue(0);
        });
        const auto navigate = [this](QListWidgetItem *item) {
            for (const auto &section : std::as_const(m_sections)) {
                if (section.navigation == item && !section.widget->isHidden()) {
                    m_scroll->ensureWidgetVisible(section.widget, 0, 0);
                    m_scroll->verticalScrollBar()->setValue(section.widget->y());
                    break;
                }
            }
        };
        connect(m_navigation, &QListWidget::itemClicked, this, navigate);
        connect(m_navigation, &QListWidget::itemActivated, this, navigate);
        m_scroll->viewport()->installEventFilter(this);
        updateSections();
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == m_scroll->viewport() && event->type() == QEvent::Resize && !m_relayoutQueued) {
            m_relayoutQueued = true;
            QTimer::singleShot(0, this, [this] {
                m_relayoutQueued = false;
                updateSections();
            });
        }
        return QWidget::eventFilter(object, event);
    }

private:
    void addSection(const QVariantMap &category, const QVariantList &modules, const QFont &headingFont)
    {
        Section section;
        section.name = category.value(QStringLiteral("name")).toString();
        section.icon = category.value(QStringLiteral("icon")).toString();
        section.navigation = new QListWidgetItem(section.name, m_navigation);
        section.navigation->setSizeHint(QSize(0, m_navigation->fontMetrics().height() + 8));
        section.widget = new QWidget(m_content);
        auto *sectionLayout = new QVBoxLayout(section.widget);
        sectionLayout->setContentsMargins(0, 0, 0, 0);
        auto *heading = new QLabel(section.name, section.widget);
        heading->setFont(headingFont);
        sectionLayout->addWidget(heading);
        sectionLayout->setSpacing(4);
        section.grid = new QGridLayout;
        section.grid->setContentsMargins(12, 0, 12, 0);
        section.grid->setHorizontalSpacing(8);
        section.grid->setVerticalSpacing(8);
        sectionLayout->addLayout(section.grid);
        m_sectionsLayout->addWidget(section.widget);

        for (const QVariant &value : modules) {
            const QVariantMap module = value.toMap();
            const QString id = module.value(QStringLiteral("id")).toString();
            const QString name = module.value(QStringLiteral("name")).toString();
            const QString description = module.value(QStringLiteral("description")).toString();
            const QStringList keywords = module.value(QStringLiteral("keywords")).toStringList();
            auto *button = new QToolButton(section.widget);
            QString displayName = name;
            displayName.replace(QLatin1Char('&'), QStringLiteral("&&"));
            button->setText(displayName);
            button->setIcon(QIcon::fromTheme(module.value(QStringLiteral("icon")).toString()));
            button->setIconSize(QSize(24, 24));
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            button->setAutoRaise(true);
            button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            button->setFocusPolicy(Qt::StrongFocus);
            button->setToolTip(description.isEmpty() ? name : name + QStringLiteral("\n") + description);
            button->setProperty("searchText", name + QLatin1Char(' ') + description + QLatin1Char(' ') + keywords.join(QLatin1Char(' ')) + QLatin1Char(' ') + section.name);
            m_moduleNames.insert(id, name);
            connect(button, &QToolButton::clicked, this, [this, id] { launchModule(id); });
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QWidget::customContextMenuRequested, this, [this, button, id](const QPoint &pos) {
                QMenu menu(this);
                QAction *pin = menu.addAction(m_pinned.contains(id) ? tr("Remove from Common Tasks") : tr("Add to Common Tasks"));
                if (menu.exec(button->mapToGlobal(pos)) == pin) togglePinned(id);
            });
            section.buttons.append(button);
        }
        m_sections.append(section);
    }

    void launchModule(const QString &id)
    {
        if (!m_moduleNames.contains(id)) return;
        if (!QProcess::startDetached(QStringLiteral("kcmshell6"), QStringList{id})) {
            QMessageBox::warning(this, tr("Control Center"), tr("Could not start the KDE settings module."));
        }
    }

    void togglePinned(const QString &id)
    {
        if (m_pinned.contains(id)) {
            m_pinned.removeAll(id);
        } else if (m_moduleNames.contains(id)) {
            m_pinned.append(id);
        }
        QSettings().setValue(QStringLiteral("commonTasks"), m_pinned);
        refreshTasks();
    }

    void refreshTasks()
    {
        m_tasks->clear();
        for (const QString &id : std::as_const(m_pinned)) {
            if (!m_moduleNames.contains(id)) continue;
            auto *item = new QListWidgetItem(m_moduleNames.value(id), m_tasks);
            item->setData(Qt::UserRole, id);
        }
        const int rowHeight = m_tasks->fontMetrics().height() + 12;
        m_tasks->setFixedHeight(qMin(5, m_tasks->count()) * rowHeight + (m_tasks->count() ? 4 : 0));
        m_tasks->setVisible(m_tasks->count() > 0);
        m_tasksHint->setVisible(m_tasks->count() == 0);
    }

    void updateSections()
    {
        const QStringList terms = m_filter->text().simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const int available = qMax(1, m_scroll->viewport()->width() - m_sectionsLayout->contentsMargins().left() - m_sectionsLayout->contentsMargins().right() - 24);
        int visibleSections = 0;
        int cellWidth = 190;
        for (const auto &section : std::as_const(m_sections)) {
            for (QToolButton *button : section.buttons) {
                cellWidth = qMax(cellWidth, button->sizeHint().width());
            }
        }
        const int columns = qMax(1, (available + 8) / (cellWidth + 8));
        for (auto &section : m_sections) {
            while (QLayoutItem *item = section.grid->takeAt(0)) {
                delete item;
            }
            for (int column = 0; column < section.grid->columnCount(); ++column) {
                section.grid->setColumnStretch(column, 0);
                section.grid->setColumnMinimumWidth(column, 0);
            }
            for (int column = 0; column < columns; ++column) {
                section.grid->setColumnStretch(column, 1);
                section.grid->setColumnMinimumWidth(column, columns > 1 ? cellWidth : 0);
            }
            int index = 0;
            for (QToolButton *button : std::as_const(section.buttons)) {
                const QString haystack = button->property("searchText").toString();
                const bool matches = std::all_of(terms.cbegin(), terms.cend(), [&haystack](const QString &term) {
                    return haystack.contains(term, Qt::CaseInsensitive);
                });
                button->setVisible(matches);
                if (matches) {
                    section.grid->addWidget(button, index / columns, index % columns, Qt::AlignLeft | Qt::AlignVCenter);
                    ++index;
                }
            }
            section.widget->setVisible(index > 0);
            section.navigation->setHidden(index == 0);
            visibleSections += index > 0;
        }
        m_navigation->setFixedHeight(qMin(visibleSections, 12) * (m_navigation->fontMetrics().height() + 8) + 2);
        m_empty->setVisible(visibleSections == 0);
    }

    QLineEdit *m_filter = nullptr;
    QListWidget *m_navigation = nullptr;
    QListWidget *m_tasks = nullptr;
    QLabel *m_tasksHint = nullptr;
    QStringList m_pinned;
    QHash<QString, QString> m_moduleNames;
    QScrollArea *m_scroll = nullptr;
    QWidget *m_content = nullptr;
    QVBoxLayout *m_sectionsLayout = nullptr;
    QLabel *m_empty = nullptr;
    QList<Section> m_sections;
    bool m_relayoutQueued = false;
};
} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("kde-control-center"));
    app.setApplicationName(QStringLiteral("kde-control-center"));
    app.setApplicationDisplayName(QObject::tr("Control Center"));
    app.setDesktopFileName(QStringLiteral("org.local.kdecontrolcenter"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    ControlCenter window;
    window.show();
    return app.exec();
}
