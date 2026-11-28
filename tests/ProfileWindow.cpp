#include <LibCore/EventLoop.h>
#include <LibMain/Main.h>
#include <LibURL/Parser.h>
#include <UI/ProfileWindow.h>
#include <UI/TabBar.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/ChromeStyle.h>
#include <UI/Qt/HubConnection.h>
#include <UI/Qt/StringUtils.h>
#include <UI/Qt/Tab.h>
#include <UI/Qt/Theme.h>
#include <UI/Qt/WebContentView.h>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QEventLoop>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>

#include <signal.h>

using namespace Ladybird;

static QToolButton& space_button(BrowserWindow& workspace, QString const& name, QString const& profile)
{
    for (auto* button : workspace.findChildren<QToolButton*>("ModoSpaceEmoji")) {
        if (button->property("spaceName").toString() == name && button->property("spaceProfile").toString() == profile)
            return *button;
    }
    VERIFY_NOT_REACHED();
}

static QToolButton& add_space_button(BrowserWindow& workspace)
{
    auto* button = workspace.findChild<QToolButton*>("ModoNewSpace");
    VERIFY(button);
    return *button;
}

static QAction& current_space_action(BrowserWindow& workspace, QString const& name)
{
    for (auto* button : workspace.findChildren<QToolButton*>("ModoSpaceEmoji")) {
        if (!button->isChecked())
            continue;
        for (auto* action : button->findChildren<QAction*>()) {
            if (action->objectName() == name)
                return *action;
        }
    }
    VERIFY_NOT_REACHED();
}

static void choose_space_action(BrowserWindow& workspace, QString const& name, QString const& profile)
{
    auto& button = space_button(workspace, name, profile);
    VERIFY(button.isVisible());
    VERIFY(!button.text().isEmpty() && button.text() != name);
    VERIFY(!button.menu());
    button.click();
}

static void create_space(BrowserWindow& workspace, QString const& title, QString const& target_profile = {}, QString const& emoji = {})
{
    auto& button = add_space_button(workspace);
    VERIFY(button.isVisible());
    QTimer::singleShot(0, &workspace, [&, target_profile] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        VERIFY(dialog);
        auto* name = dialog->findChild<QLineEdit*>("ModoNewSpaceName");
        auto* profile = dialog->findChild<QComboBox*>("ModoNewSpaceProfile");
        auto* emoji_field = dialog->findChild<QComboBox*>("ModoNewSpaceEmoji");
        VERIFY(name && profile && emoji_field);
        VERIFY(profile->currentText() == qstring_from_ak_string(workspace.profile_context().identifier()));
        if (!target_profile.isEmpty()) {
            auto index = profile->findText(target_profile);
            VERIFY(index >= 0);
            profile->setCurrentIndex(index);
        }
        name->setText(title);
        if (!emoji.isEmpty())
            emoji_field->setEditText(emoji);
        dialog->accept();
    });
    button.click();
}

static void confirm_delete_space(BrowserWindow& workspace, bool confirm)
{
    auto& action = current_space_action(workspace, "ModoDeleteSpace");
    QTimer::singleShot(0, &workspace, [confirm] {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        VERIFY(dialog);
        if (!confirm) {
            dialog->button(QMessageBox::Cancel)->click();
            return;
        }
        for (auto* button : dialog->buttons()) {
            if (dialog->buttonRole(button) == QMessageBox::DestructiveRole) {
                button->click();
                return;
            }
        }
        VERIFY_NOT_REACHED();
    });
    action.trigger();
}

static void wait_for_tab_url(BrowserWindow& workspace, URL::URL const& url)
{
    auto is_loaded = [&] { return workspace.current_tab()->url() == url && !workspace.current_tab()->view().is_loading(); };
    if (is_loaded())
        return;

    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (is_loaded())
            loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    poll.start(10);
    loop.exec();
    VERIFY(is_loaded());
}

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
    auto project_url = URL::Parser::basic_parse("data:text/html,Project"sv).release_value();
    auto project_notes_url = URL::Parser::basic_parse("data:text/html,Notes"sv).release_value();
    if (qEnvironmentVariableIsSet("MODO_PROFILE_WINDOW_RESTORE")) {
        auto* work = application->restore_previous_session({});
        VERIFY(work && work->space_id().has_value() && work->space_id()->uuid.isNull());
        VERIFY(work->tab_count() == 2);
        auto& frame = work->profile_window();
        VERIFY(frame.workspace_count() == 1);
        auto const& spaces = work->session().spaces();
        VERIFY(spaces.size() == 2);
        VERIFY(spaces[0].name == "work"sv && spaces[1].name == "Project"sv);
        VERIFY(space_button(*work, "Project", "work").text() == "👩🏽‍💻");
        choose_space_action(*work, "Project", "work");
        auto* project = frame.active_workspace();
        VERIFY(project && project != work);
        VERIFY(&project->profile_window() == &frame);
        VERIFY(frame.active_workspace() == project);
        VERIFY(project->tab_count() == 2 && project->pinned_tab_count() == 1);
        VERIFY(project->current_tab() == project->tab_at(1));
        QTimer::singleShot(1500, &frame, [&, project] {
            VERIFY(project->tab_at(0)->url() == project_url);
            VERIFY(project->current_tab()->url() == project_notes_url);
            VERIFY(application->profiles().size() == 1);
            VERIFY(space_button(*project, "Travel", "personal").text() == "🚀");
            choose_space_action(*project, "Travel", "personal");
            auto* travel = frame.active_workspace();
            VERIFY(travel && travel->profile_context().identifier() == "personal");
            VERIFY(travel->tab_count() == 1);
            VERIFY(application->profiles().size() == 2);
            choose_space_action(*travel, "personal", "personal");
            VERIFY(frame.active_workspace()->profile_context().identifier() == "personal");
            VERIFY(frame.active_workspace()->tab_count() == 2);
            VERIFY(frame.workspace_count() == 4);
            QTimer::singleShot(1500, &frame, [&] {
                outln("PASS: Work and Personal restore independently, and the Project space restores on selection");
                application->quit();
            });
        });
        QTimer::singleShot(30000, &frame, [] { VERIFY_NOT_REACHED(); });
        return MUST(application->execute());
    }

    auto& work = application->new_startup_window({ blank }, {});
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
        choose_space_action(workspace, name, name);
    };
    auto check_profile_order = [](BrowserWindow& workspace, bool personal_is_current) {
        auto& personal = space_button(workspace, "personal", "personal");
        auto& work = space_button(workspace, "work", "work");
        VERIFY(personal.mapTo(&workspace, QPoint()).x() < work.mapTo(&workspace, QPoint()).x());
        VERIFY(personal.isChecked() == personal_is_current);
        VERIFY(work.isChecked() != personal_is_current);
        for (auto* button : { &personal, &work }) {
            for (auto* action : button->findChildren<QAction*>())
                VERIFY(action->objectName() != "ModoDeleteSpace");
        }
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
            create_space(work, "Draft");
            auto& second_work_space = *frame.active_workspace();
            VERIFY(&second_work_space != &work);
            auto& rename = current_space_action(second_work_space, "ModoRenameSpace");
            QTimer::singleShot(0, &second_work_space, [] {
                auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
                VERIFY(dialog && dialog->textValue() == "Draft");
                dialog->setTextValue("Project");
                dialog->accept();
            });
            rename.trigger();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
            VERIFY(space_button(second_work_space, "Project", "work").isChecked());
            auto& change_emoji = current_space_action(second_work_space, "ModoChangeSpaceEmoji");
            QTimer::singleShot(0, &second_work_space, [] {
                auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
                VERIFY(dialog && dialog->textValue() == "Automatic");
                dialog->setTextValue("👩🏽‍💻");
                dialog->accept();
            });
            change_emoji.trigger();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
            VERIFY(space_button(second_work_space, "Project", "work").text() == "👩🏽‍💻");
            VERIFY(frame.workspace_count() == 3);
            VERIFY(second_work_space.space_id() != work.space_id());
            VERIFY(&second_work_space.profile_context() == &work.profile_context());
            VERIFY(second_work_space.session_window_id().has_value());
            VERIFY(second_work_space.session_window_id() != work.session_window_id());
            VERIFY(second_work_space.tab_count() == 1);
            auto* second_work_tab = second_work_space.current_tab();
            VERIFY(second_work_tab && second_work_tab != original_tab);
            auto& child = second_work_space.new_tab_from_url(blank, Web::HTML::ActivateTab::No, BrowserWindow::TabLocation::after_tab(*second_work_tab));
            VERIFY(second_work_space.tab_widget().tab_parent(&child) == second_work_tab);
            second_work_space.pin_tab(*second_work_tab);
            VERIFY(!second_work_space.tab_widget().tab_parent(&child));
            VERIFY(second_work_space.tab_widget().visible_unpinned_tab_count() == 1);
            second_work_space.close_tab_without_keeping_it(second_work_space.tab_index(&child));
            auto session_tab_id = second_work_tab->session_tab_id();
            VERIFY(session_tab_id.has_value());
            auto link_page = URL::Parser::basic_parse("data:text/html,<a style='position:fixed;inset:0' target=_blank href='about:blank%23opened'>Open</a>"sv).release_value();
            auto opened_url = URL::Parser::basic_parse("about:blank#opened"sv).release_value();
            second_work_tab->view().open_url_in_new_tab(link_page, Web::HTML::ActivateTab::Yes);
            wait_for_tab_url(second_work_space, link_page);
            VERIFY(second_work_space.current_tab() == second_work_tab);
            VERIFY(second_work_space.tab_count() == 1);

            auto& pinned_view = second_work_tab->view();
            auto position = pinned_view.rect().center();
            auto global_position = pinned_view.mapToGlobal(position);
            QMouseEvent press(QEvent::MouseButtonPress, position, global_position, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&pinned_view, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, position, global_position, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&pinned_view, &release);
            wait_for_tab_url(second_work_space, opened_url);
            VERIFY(second_work_space.tab_count() == 1 && second_work_space.pinned_tab_count() == 1);
            VERIFY(second_work_space.current_tab() == second_work_space.tab_at(0));
            VERIFY(second_work_space.current_tab()->session_tab_id() == session_tab_id);
            second_work_space.current_tab()->navigate(project_url);
            second_work_space.new_tab_from_url(project_notes_url, Web::HTML::ActivateTab::Yes, BrowserWindow::TabLocation::end());
            auto* notes_tab = second_work_space.current_tab();

            click_profile(second_work_space, "work");
            VERIFY(frame.active_workspace() == &work);
            VERIFY(work.tab_count() == 2);
            VERIFY(work.current_tab() == original_tab);
            VERIFY(&work.current_tab()->view() == original_view);
            work.tab_widget().set_vertical_tabs_expanded(false);
            QEventLoop collapse_animation;
            QTimer::singleShot(350, &collapse_animation, &QEventLoop::quit);
            collapse_animation.exec();
            VERIFY(!add_space_button(work).isVisible());
            auto* strip = work.findChild<QScrollArea*>("ModoSpaceStrip");
            VERIFY(strip && strip->horizontalScrollBar()->maximum() > 0);
            choose_space_action(work, "Project", "work");
            VERIFY(frame.active_workspace() == &second_work_space);
            work.tab_widget().set_vertical_tabs_expanded(true);
            VERIFY(second_work_space.current_tab() == notes_tab);
            VERIFY(application->switch_space(work, SpaceId::create(work.profile_context().identity())).is_error());
            VERIFY(frame.active_workspace() == &second_work_space);

            create_space(second_work_space, "Travel", "personal", "🚀");
            auto* travel = frame.active_workspace();
            VERIFY(travel && &travel->profile_context() == &personal->profile_context());
            VERIFY(space_button(*travel, "Travel", "personal").text() == "🚀");
            VERIFY(personal->current_tab() == personal_tab);
            create_space(*travel, "Discard");
            auto discard = QPointer<BrowserWindow>(frame.active_workspace());
            VERIFY(discard && discard != travel);
            auto discard_id = *discard->space_id();
            confirm_delete_space(*discard, false);
            VERIFY(frame.active_workspace() == discard);
            confirm_delete_space(*discard, true);
            check_frame();
            QTimer::singleShot(1500, &frame, [&, discard, discard_id] {
                VERIFY(!discard);
                VERIFY(frame.workspace_count() == 4);
                VERIFY(application->switch_space(*frame.active_workspace(), discard_id).is_error());
                outln("PASS: the emoji strip switches spaces and supports management across profiles in one native window");
                if (qEnvironmentVariableIsSet("MODO_PROFILE_WINDOW_SIGNAL_SHUTDOWN"))
                    raise(SIGTERM);
                else
                    application->quit();
            });
        });
    });
    QTimer::singleShot(30000, &frame, [] { VERIFY_NOT_REACHED(); });
    return MUST(application->execute());
}
