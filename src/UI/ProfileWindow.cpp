#include "ProfileWindow.h"

#include <LibCore/StandardPaths.h>
#include <UI/BrowserWindow.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/ChromeLayout.h>
#include <UI/Qt/StringUtils.h>
#include <UI/Qt/Tab.h>
#include <UI/Qt/Theme.h>
#include <UI/Qt/WebContentView.h>

#include <QApplication>
#include <QCloseEvent>
#include <QSettings>
#include <QStackedWidget>
#include <QTimer>

namespace Ladybird {

static constexpr auto VERTICAL_TABS_EXPANDED_WIDTH_KEY = "sidebar/expandedWidth";

static QSettings window_settings()
{
    return QSettings(qstring_from_ak_string(Core::StandardPaths::config_directory()) + "/Modo/Window.ini", QSettings::IniFormat);
}

ProfileWindow::ProfileWindow(bool is_private)
    : m_vertical_tabs_expanded_width(window_settings().value(VERTICAL_TABS_EXPANDED_WIDTH_KEY, browser_chrome_layout_policy().expanded_sidebar_width).toInt())
{
    setObjectName("ModoProfileWindow");
    setAttribute(Qt::WA_DeleteOnClose);
#if defined(AK_OS_MACOS)
    setWindowFlag(Qt::ExpandedClientAreaHint);
    setWindowFlag(Qt::NoTitleBarBackgroundHint);
    setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
#endif
    if (is_private)
        Theme::mark_private_window(*this);
    m_stack = new QStackedWidget(this);
    m_stack->setContentsMargins(0, 0, 0, 0);
    setCentralWidget(m_stack);
}

ProfileWindow::~ProfileWindow()
{
    m_destroying = true;
    auto workspaces = m_workspaces;
    for (auto& workspace : workspaces)
        delete workspace.data();
}

QWidget* ProfileWindow::workspace_parent() const { return m_stack; }

void ProfileWindow::add_workspace(BrowserWindow& workspace)
{
    VERIFY(!workspace_for(workspace.space_id()));
    m_workspaces.append(&workspace);
    m_stack->addWidget(&workspace);
    QObject::connect(&workspace, &QObject::destroyed, this, [this] {
        if (m_destroying || m_closing)
            return;
        m_workspaces.removeIf([](auto const& item) { return item.isNull(); });
        if (auto* current = active_workspace())
            activate_workspace(*current);
        else if (!m_workspaces.isEmpty())
            activate_workspace(*m_workspaces.first());
        else
            close();
    });
    activate_workspace(workspace);
}

BrowserWindow* ProfileWindow::active_workspace() const
{
    return qobject_cast<BrowserWindow*>(m_stack->currentWidget());
}

BrowserWindow* ProfileWindow::workspace_for(SpaceId const& space_id) const
{
    for (auto const& workspace : m_workspaces) {
        if (workspace && workspace->space_id() == space_id)
            return workspace;
    }
    return nullptr;
}

bool ProfileWindow::switch_space(SpaceId const& space_id)
{
    auto* workspace = workspace_for(space_id);
    if (!workspace)
        return false;
    activate_workspace(*workspace);
    return true;
}

int ProfileWindow::workspace_count() const
{
    int count = 0;
    for (auto const& workspace : m_workspaces)
        count += !workspace.isNull();
    return count;
}

void ProfileWindow::activate_workspace(BrowserWindow& workspace)
{
    VERIFY(&workspace.profile_window() == this);
    workspace.tab_widget().apply_vertical_tabs_expanded_width(m_vertical_tabs_expanded_width);
    m_stack->setCurrentWidget(&workspace);
    workspace.QWidget::show();
    setWindowTitle(workspace.windowTitle());
    setWindowIcon(workspace.windowIcon());
    if (auto* application = Application::the_if_created()) {
        application->set_active_window(workspace);
        application->report_active_view();
    }
    QEvent activated(QEvent::WindowActivate);
    QCoreApplication::sendEvent(&workspace, &activated);
    if (auto* tab = workspace.current_tab()) {
        if (tab->is_loaded())
            tab->view().setFocus(Qt::OtherFocusReason);
    }
}

void ProfileWindow::set_vertical_tabs_expanded_width(int width)
{
    if (m_vertical_tabs_expanded_width == width)
        return;

    m_vertical_tabs_expanded_width = width;
    window_settings().setValue(VERTICAL_TABS_EXPANDED_WIDTH_KEY, width);
}

bool ProfileWindow::event(QEvent* event)
{
    if (!m_destroying && m_stack && (event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate || event->type() == QEvent::WindowStateChange)) {
        if (auto* workspace = active_workspace()) {
            std::unique_ptr<QEvent> forwarded(event->clone());
            QCoreApplication::sendEvent(workspace, forwarded.get());
        }
    }
    return QMainWindow::event(event);
}

void ProfileWindow::closeEvent(QCloseEvent* event)
{
    if (m_closing || Application::the().is_finishing_quit()) {
        m_closing = true;
        for (auto& workspace : m_workspaces) {
            if (workspace)
                workspace->close_workspace();
        }
        QMainWindow::closeEvent(event);
        return;
    }
    event->ignore();
    if (m_checking_close)
        return;
    m_checking_close = true;
    m_before_close = active_workspace();
    check_next_workspace();
}

void ProfileWindow::check_next_workspace()
{
    for (auto const& workspace : m_workspaces) {
        if (!workspace || workspace->is_window_close_approved())
            continue;
        activate_workspace(*workspace);
        workspace->request_close_preflight([self = QPointer<ProfileWindow>(this)](bool approved) {
            if (!self)
                return;
            if (!approved) {
                self->cancel_close();
                return;
            }
            QTimer::singleShot(0, self, [self] { if (self) self->check_next_workspace(); });
        });
        return;
    }
    if (!Application::the().confirm_stop_active_downloads(this)) {
        cancel_close();
        return;
    }
    m_closing = true;
    close();
}

void ProfileWindow::cancel_close()
{
    for (auto const& workspace : m_workspaces) {
        if (workspace)
            workspace->cancel_window_close_preflight();
    }
    m_checking_close = false;
    if (m_before_close)
        activate_workspace(*m_before_close);
}

BrowserWindow* browser_window_for_widget(QWidget const* widget)
{
    for (auto* candidate = widget; candidate; candidate = candidate->parentWidget()) {
        if (auto* workspace = qobject_cast<BrowserWindow*>(const_cast<QWidget*>(candidate)))
            return workspace;
        if (auto* frame = dynamic_cast<ProfileWindow*>(const_cast<QWidget*>(candidate)))
            return frame->active_workspace();
    }
    return nullptr;
}

}
