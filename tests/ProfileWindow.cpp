#include <LibCore/EventLoop.h>
#include <LibMain/Main.h>
#include <LibURL/Parser.h>
#include <UI/ProfileWindow.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/ChromeStyle.h>
#include <UI/Qt/HubConnection.h>
#include <UI/Qt/Tab.h>
#include <UI/Qt/WebContentView.h>

#include <QAction>
#include <QApplication>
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
            if (button->toolTip() == name) {
                button->click();
                return;
            }
        }
        VERIFY_NOT_REACHED();
    };

    QTimer::singleShot(1500, &frame, [&] {
        click_profile(work, "personal");
        auto* personal = frame.active_workspace();
        VERIFY(personal && personal != &work);
        VERIFY(!personal->isWindow());
        VERIFY(personal->window() == &frame);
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
        QTimer::singleShot(1500, &frame, [&, personal, personal_tab] {
            click_profile(*personal, "work");
            VERIFY(frame.active_workspace() == &work);
            VERIFY(work.current_tab() == original_tab);
            VERIFY(work.tab_count() == 2);
            check_frame();
            click_profile(work, "personal");
            VERIFY(frame.active_workspace() == personal);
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
