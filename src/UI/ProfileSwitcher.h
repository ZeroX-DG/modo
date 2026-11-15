#pragma once

#include <QStringList>
#include <QWidget>

class QHBoxLayout;
class QScrollArea;
class QToolButton;

namespace Ladybird {

class ProfileContext;

class ProfileSwitcher final : public QWidget {
public:
    explicit ProfileSwitcher(ProfileContext&, QWidget* parent);
    virtual QSize sizeHint() const override;
    void set_compact(bool);

private:
    void refresh();

    ProfileContext& m_profile;
    QToolButton* m_current_profile { nullptr };
    QScrollArea* m_other_profiles { nullptr };
    QHBoxLayout* m_profiles_layout { nullptr };
    QStringList m_profile_names;
    bool m_compact { false };
};

}
