#pragma once

#include <QList>
#include <QString>
#include <QWidget>

class QHBoxLayout;
class QScrollArea;
class QToolButton;

namespace Ladybird {

class BrowserWindow;

class ProfileSwitcher final : public QWidget {
public:
    explicit ProfileSwitcher(BrowserWindow&, QWidget* parent);
    virtual QSize sizeHint() const override;
    void set_compact(bool);

private:
    struct ProfileEntry {
        QString name;
        QString identity;

        bool operator==(ProfileEntry const&) const = default;
    };

    void refresh();

    BrowserWindow& m_workspace;
    QToolButton* m_compact_profile { nullptr };
    QScrollArea* m_profiles { nullptr };
    QHBoxLayout* m_profiles_layout { nullptr };
    QList<ProfileEntry> m_profile_entries;
    bool m_compact { false };
};

}
