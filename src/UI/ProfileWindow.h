#pragma once

#include <QMainWindow>
#include <QPointer>
#include <QVector>

class QCloseEvent;
class QStackedWidget;

namespace Ladybird {

class BrowserWindow;
struct SpaceId;

// One native window, with a live browser workspace for each space opened in it.
class ProfileWindow final : public QMainWindow {
public:
    explicit ProfileWindow(bool is_private = false);
    ~ProfileWindow() override;

    QWidget* workspace_parent() const;
    void add_workspace(BrowserWindow&);
    void activate_workspace(BrowserWindow&);
    BrowserWindow* active_workspace() const;
    bool switch_space(SpaceId const&);
    int workspace_count() const;
    bool is_closing() const { return m_closing; }
    int vertical_tabs_expanded_width() const { return m_vertical_tabs_expanded_width; }
    void set_vertical_tabs_expanded_width(int);

protected:
    bool event(QEvent*) override;
    void closeEvent(QCloseEvent*) override;

private:
    BrowserWindow* workspace_for(SpaceId const&) const;
    void check_next_workspace();
    void cancel_close();

    QStackedWidget* m_stack { nullptr };
    QVector<QPointer<BrowserWindow>> m_workspaces;
    QPointer<BrowserWindow> m_before_close;
    int m_vertical_tabs_expanded_width;
    bool m_checking_close { false };
    bool m_closing { false };
    bool m_destroying { false };
};

// A widget's workspace is its closest BrowserWindow ancestor; the native frame returns its active workspace.
BrowserWindow* browser_window_for_widget(QWidget const*);

}
