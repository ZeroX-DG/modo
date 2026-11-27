#include <LibCore/EventLoop.h>
#include <LibMain/Main.h>
#include <LibURL/Parser.h>
#include <UI/ProfileWindow.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/ChromeStyle.h>
#include <UI/Qt/HubConnection.h>
#include <UI/Qt/Tab.h>
#include <UI/Qt/Theme.h>
#include <UI/Qt/WebContentView.h>

#include <QAction>
#include <QApplication>
#include <QMouseEvent>
#include <QTimer>
#include <QToolButton>

#include <signal.h>

using namespace Ladybird;

// Run with isolated XDG directories; the two profiles are created by the Python runner.
int main(int argc, char** argv)
{
    QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
    Vector<StringView> strings;
    for (int i = 0; i < argc; ++i)
        strings.append(StringView(argv[i], strlen(argv[i])));
    auto application = MUST(Application::create({ argc, argv, strings.span() }));
    VERIFY(!application->exit_status_if_done().has_value());
    ChromeStyle::install_application_style();
    auto blank = URL::Parser::basic_parse("about:blank"sv).release_value();
    auto& work = application->new_window({ blank });
    work.new_tab_from_url(blank, Web::HTML::ActivateTab::Yes, BrowserWindow::TabLocation::end());
    auto* original_tab = work.current_tab();
    auto* original_view = &original_tab->view();
    auto& frame = work.profile_window();
    auto native_id = frame.winId();
    VERIFY(!work.isWindow());
    VERIFY(work.window() == &frame);

    auto check_frame = [&] {
        size_t count = 0;
        for (auto* widget : QApplication::topLevelWidgets()) {
            VERIFY(!qobject_cast<BrowserWindow*>(widget));
            if (dynamic_cast<ProfileWindow*>(widget))
                ++count;
        }
        VERIFY(count == 1);
        VERIFY(frame.winId() == native_id);
    };
    auto click_profile = [](BrowserWindow& workspace, QString const& name) {
        for (auto* button : workspace.findChildren<QToolButton*>()) {
            if (button->isVisible() && button->toolTip() == name) {
                button->click();
                return;
            }
        }
        VERIFY_NOT_REACHED();
    };
    auto check_profile_order = [](BrowserWindow& workspace, bool personal_is_current) {
        QToolButton* personal = nullptr;
        QToolButton* work = nullptr;
        for (auto* button : workspace.findChildren<QToolButton*>()) {
            if (!button->isVisible())
                continue;
            if (button->toolTip() == "personal")
                personal = button;
            else if (button->toolTip() == "work")
                work = button;
        }
        VERIFY(personal && work);
        VERIFY(personal->mapTo(&workspace, QPoint()).x() < work->mapTo(&workspace, QPoint()).x());
        VERIFY(personal->isChecked() == personal_is_current);
        VERIFY(work->isChecked() != personal_is_current);
    };
    auto sidebar_width = [](BrowserWindow& workspace) {
        auto* sidebar = workspace.findChild<QWidget*>("LadybirdVerticalTabBar");
        VERIFY(sidebar);
        VERIFY(sidebar->mapTo(&workspace, QPoint()).x() < workspace.width() / 2);
        return sidebar->width();
    };
    auto resize_sidebar = [&](BrowserWindow& workspace, int width) {
        auto* handle = workspace.findChild<QWidget*>("LadybirdVerticalTabsResizeHandle");
        VERIFY(handle && handle->isVisible());
        auto position = handle->rect().center();
        auto start = handle->mapToGlobal(position);
        auto end = start + QPoint(width - sidebar_width(workspace), 0);
        QMouseEvent press(QEvent::MouseButtonPress, position, start, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(handle, &press);
        QMouseEvent move(QEvent::MouseMove, position, end, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(handle, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, position, end, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(handle, &release);
        VERIFY(sidebar_width(workspace) == width);
    };

    QTimer::singleShot(1500, &frame, [&] {
        check_profile_order(work, false);
        VERIFY(sidebar_width(work) == 260);
        VERIFY(!Theme::is_dark());
        auto work_accent = Theme::accent();
        VERIFY(work_accent.blue() > work_accent.red());
        resize_sidebar(work, 280);
        click_profile(work, "personal");
        auto* personal = frame.active_workspace();
        VERIFY(personal && personal != &work);
        VERIFY(!personal->isWindow());
        VERIFY(personal->window() == &frame);
        VERIFY(sidebar_width(*personal) == 280);
        VERIFY(Theme::is_dark());
        auto personal_accent = Theme::accent();
        VERIFY(personal_accent.red() > personal_accent.blue());
        VERIFY(personal->profile_context().identifier() == "personal");
        VERIFY(&personal->profile_window() == &frame);
        VERIFY(frame.workspace_count() == 2);
        VERIFY(work.tab_count() == 2);
        VERIFY(work.current_tab() == original_tab);
        VERIFY(&work.current_tab()->view() == original_view);
        VERIFY(personal->profile_context().hub_connection() != work.profile_context().hub_connection());
        VERIFY(personal->profile_context().hub_connection()->is_open());
        VERIFY(work.profile_context().hub_connection()->is_open());
        check_frame();
        application->open_settings_action()->trigger();
        VERIFY(personal->tab_count() == 2);
        VERIFY(work.tab_count() == 2);
        auto* personal_tab = personal->current_tab();
        QTimer::singleShot(1500, &frame, [&, personal, personal_tab, work_accent, personal_accent] {
            check_profile_order(*personal, true);
            resize_sidebar(*personal, 330);
            click_profile(*personal, "work");
            VERIFY(frame.active_workspace() == &work);
            check_profile_order(work, false);
            VERIFY(sidebar_width(work) == 330);
            VERIFY(!Theme::is_dark());
            VERIFY(Theme::accent() == work_accent);
            VERIFY(work.current_tab() == original_tab);
            VERIFY(work.tab_count() == 2);
            check_frame();
            click_profile(work, "personal");
            VERIFY(frame.active_workspace() == personal);
            check_profile_order(*personal, true);
            VERIFY(sidebar_width(*personal) == 330);
            VERIFY(Theme::is_dark());
            VERIFY(Theme::accent() == personal_accent);
            VERIFY(personal->current_tab() == personal_tab);
            check_frame();
            if (auto snapshot = qEnvironmentVariable("MODO_PROFILE_WINDOW_SNAPSHOT"); !snapshot.isEmpty())
                VERIFY(frame.grab().save(snapshot));
            outln("PASS: profile circles switch two live profiles in one native window and preserve both workspaces");
            if (qEnvironmentVariableIsSet("MODO_PROFILE_WINDOW_SIGNAL_SHUTDOWN"))
                raise(SIGTERM);
            else
                application->quit();
        });
    });
    QTimer::singleShot(30000, &frame, [] { VERIFY_NOT_REACHED(); });
    return MUST(application->execute());
}
