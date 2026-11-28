#pragma once

#include <AK/ByteString.h>
#include <UI/SpaceId.h>
#include <QList>
#include <QString>
#include <QWidget>

class QHBoxLayout;
class QScrollArea;
class QToolButton;

namespace Ladybird {

class BrowserWindow;
struct SessionSpace;

class SpaceSwitcher final : public QWidget {
public:
    explicit SpaceSwitcher(BrowserWindow&, QWidget* parent);
    void set_compact(bool);

protected:
    virtual bool eventFilter(QObject*, QEvent*) override;
    virtual void showEvent(QShowEvent*) override;

private:
    struct ProfileEntry {
        ByteString name;
        ByteString identity;
        QString label;
    };

    struct SpaceEntry {
        SpaceId id;
        ByteString profile_name;
        QString name;
        QString profile_label;
        QString emoji;
        bool operator==(SpaceEntry const&) const = default;
    };

    QList<ProfileEntry> available_profiles() const;
    QList<SpaceEntry> available_spaces() const;
    SessionSpace const* current_space() const;
    void refresh();
    void reveal_current_space();
    void create_space();
    void rename_space();
    void change_emoji();
    void delete_space();

    BrowserWindow& m_workspace;
    QScrollArea* m_strip { nullptr };
    QHBoxLayout* m_spaces_layout { nullptr };
    QToolButton* m_current_button { nullptr };
    QToolButton* m_add_button { nullptr };
    QList<SpaceEntry> m_spaces;
    bool m_compact { false };
};

}
