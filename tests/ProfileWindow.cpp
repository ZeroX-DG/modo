#include <LibCore/EventLoop.h>
#include <LibMain/Main.h>
#include <LibURL/Parser.h>
#include <UI/ProfileWindow.h>
#include <UI/TabBar.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/ChromeStyle.h>
#include <UI/Qt/HubConnection.h>
#include <UI/Qt/Tab.h>
#include <UI/Qt/Theme.h>
#include <UI/Qt/WebContentView.h>

#include <QAction>
#include <QApplication>
#include <QEventLoop>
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
        auto* tab_bar = work.findChild<TabBar*>();
        auto* session_header = work.findChild<QWidget*>("ModoSessionTabsHeader");
        auto* new_tab_button = work.findChild<QToolButton*>("LadybirdNewTabButton");
        VERIFY(tab_bar && session_header && new_tab_button);
        VERIFY(session_header->parentWidget() == tab_bar);
        VERIFY(new_tab_button->parentWidget() == tab_bar);
        auto unpinned_header_top = session_header->y();
        work.pin_tab(*original_tab);
        auto pinned_header_top = session_header->y();
        VERIFY(pinned_header_top > unpinned_header_top);
        VERIFY(new_tab_button->y() == pinned_header_top + session_header->height());

        auto index = work.tab_index(original_tab);
        VERIFY(!tab_bar->tabButton(index, QTabBar::LeftSide));
        VERIFY(!tab_bar->tabButton(index, QTabBar::RightSide));
        auto saved_icon = tab_bar->tabIcon(index);
        QPixmap favicon(16, 16);
        favicon.fill(Qt::magenta);
        tab_bar->setTabIcon(index, QIcon(favicon));
        tab_bar->set_tab_audio_button(index, new TabBarButton(QIcon(), TabBarButton::Role::Audio));
        auto check_pinned_tile = [&] {
            QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
            auto card_width = tab_bar->width() / 4 - 10;
            // The first card ends one pixel before its layout rectangle, followed by the 15 px separator.
            auto card_height = session_header->y() - unpinned_header_top - 1 - 15;
            VERIFY(card_width == card_height);

            auto pinned_area = tab_bar->grab(QRect(0, 0, tab_bar->width(), session_header->y())).toImage();
            QRect favicon_bounds;
            for (int y = 0; y < pinned_area.height(); ++y) {
                for (int x = 0; x < pinned_area.width(); ++x) {
                    if (pinned_area.pixelColor(x, y) == QColor(Qt::magenta))
                        favicon_bounds |= QRect(x, y, 1, 1);
                }
            }
            VERIFY(favicon_bounds.size() == QSize(14, 14) * pinned_area.devicePixelRatio());
            return card_width;
        };
        auto original_tile_width = check_pinned_tile();
        resize_sidebar(work, 280);
        VERIFY(check_pinned_tile() > original_tile_width);

        tab_bar->set_tab_audio_button(index, nullptr);
        tab_bar->setTabIcon(index, saved_icon);
        work.unpin_tab(*original_tab);
        VERIFY(session_header->y() == unpinned_header_top);
        VERIFY(tab_bar->tab_close_button(work.tab_index(original_tab)));

        auto* background_tab = work.tab_at(1 - work.tab_index(original_tab));
        work.pin_tab(*background_tab);
        auto move_over_tab_bar = [&](QPoint point) {
            QMouseEvent move(QEvent::MouseMove, point, tab_bar->mapToGlobal(point), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(tab_bar, &move);
        };
        QPoint tile_sample(tab_bar->width() / 8, 12);
        QPoint outside_tile(tab_bar->width() - 1, 0);
        auto tile_color = [&] {
            return tab_bar->grab(QRect(tile_sample, QSize(1, 1))).toImage().pixelColor(0, 0);
        };
        move_over_tab_bar(outside_tile);
        auto resting_color = tile_color();
        move_over_tab_bar(tile_sample);
        QEventLoop hover_animation;
        QTimer::singleShot(200, &hover_animation, &QEventLoop::quit);
        hover_animation.exec();
        VERIFY(tile_color() != resting_color);
        move_over_tab_bar(outside_tile);
        VERIFY(tile_color() == resting_color);
        work.unpin_tab(*background_tab);

        VERIFY(!Theme::is_dark());
        auto work_accent = Theme::accent();
        VERIFY(work_accent.blue() > work_accent.red());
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

            click_profile(*personal, "work");
            auto& second_work_space = application->new_space(work);
            VERIFY(frame.active_workspace() == &second_work_space);
            VERIFY(frame.workspace_count() == 3);
            VERIFY(second_work_space.space_id() != work.space_id());
            VERIFY(second_work_space.space_id().profile_identity == work.profile_context().identity());
            VERIFY(&second_work_space.profile_context() == &work.profile_context());
            VERIFY(second_work_space.session_window_id().has_value());
            VERIFY(second_work_space.session_window_id() != work.session_window_id());
            VERIFY(second_work_space.tab_count() == 1);
            auto* second_work_tab = second_work_space.current_tab();
            VERIFY(second_work_tab && second_work_tab != original_tab);

            click_profile(second_work_space, "work");
            VERIFY(frame.active_workspace() == &work);
            VERIFY(work.tab_count() == 2);
            VERIFY(work.current_tab() == original_tab);
            VERIFY(&work.current_tab()->view() == original_view);
            VERIFY(frame.switch_space(second_work_space.space_id()));
            VERIFY(frame.active_workspace() == &second_work_space);
            VERIFY(second_work_space.current_tab() == second_work_tab);
            VERIFY(!frame.switch_space(SpaceId::create(work.profile_context().identity())));
            VERIFY(frame.active_workspace() == &second_work_space);

            click_profile(second_work_space, "personal");
            VERIFY(frame.active_workspace() == personal);
            VERIFY(personal->current_tab() == personal_tab);
            check_frame();
            outln("PASS: two Work spaces share a profile and preserve their tabs while switching with Personal in one native window");
            if (qEnvironmentVariableIsSet("MODO_PROFILE_WINDOW_SIGNAL_SHUTDOWN"))
                raise(SIGTERM);
            else
                application->quit();
        });
    });
    QTimer::singleShot(30000, &frame, [] { VERIFY_NOT_REACHED(); });
    return MUST(application->execute());
}
