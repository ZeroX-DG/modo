#include "ProfileSwitcher.h"

#include <LibCore/StandardPaths.h>
#include <LibWebView/Profile.h>
#include <UI/BrowserWindow.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/BrandColors.h>
#include <UI/Qt/StringUtils.h>
#include <UI/Qt/Theme.h>

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>

#include <iterator>

namespace Ladybird {

static constexpr int PROFILE_CIRCLE_SIZE = 24;
static constexpr int PROFILE_CIRCLE_SPACING = 4;

// Dots keep the same identity-derived color as the profile's application icon.
static QColor profile_color(QString const& identity)
{
    static constexpr QRgb colors[] {
        BrandColors::SlateBlue500,
        BrandColors::Indigo30,
        BrandColors::Violet100,
        BrandColors::Violet900,
        BrandColors::SlateBlue900,
        BrandColors::Indigo60,
    };
    return QColor::fromRgb(colors[ak_byte_string_from_qstring(identity).hash() % std::size(colors)]);
}

class ProfileCircleButton final : public QToolButton {
public:
    ProfileCircleButton(QString const& name, QString const& identity, bool current, QWidget* parent)
        : QToolButton(parent)
        , m_color(profile_color(identity))
    {
        setAutoRaise(true);
        setStyleSheet("QToolButton { min-width: 0; min-height: 0; }");
        setFocusPolicy(Qt::StrongFocus);
        setCheckable(true);
        setChecked(current);
        setToolTip(name);
        setAccessibleName(current ? QString("%1 (current profile)").arg(name) : name);
        setFixedSize(PROFILE_CIRCLE_SIZE, PROFILE_CIRCLE_SIZE);
    }

    virtual QSize sizeHint() const override { return { PROFILE_CIRCLE_SIZE, PROFILE_CIRCLE_SIZE }; }

protected:
    // The selected circle belongs to the active default space.
    virtual void nextCheckState() override { }

    virtual void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        auto const& colors = Theme::chrome(*this);
        QPointF center(width() / 2.0, height() / 2.0);
        if (underMouse() || isDown()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(colors.hover);
            painter.drawEllipse(center, 12, 12);
        }
        if (isChecked() || hasFocus()) {
            painter.setPen(QPen(colors.text, hasFocus() ? 2 : 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(center, 9.5, 9.5);
        }
        painter.setPen(QPen(colors.separator, 1));
        painter.setBrush(m_color);
        painter.drawEllipse(center, 6.5, 6.5);
    }

private:
    QColor m_color;
};

class ProfileCircles final : public QScrollArea {
public:
    explicit ProfileCircles(QWidget* parent)
        : QScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setMinimumWidth(0);
        setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; }");
    }

    virtual QSize sizeHint() const override
    {
        return widget() ? widget()->sizeHint() : QSize(0, PROFILE_CIRCLE_SIZE);
    }

protected:
    virtual void wheelEvent(QWheelEvent* event) override
    {
        auto delta = event->pixelDelta();
        auto distance = delta.isNull() ? (event->angleDelta().x() + event->angleDelta().y()) / 3 : delta.x() + delta.y();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - distance);
        event->accept();
    }
};

ProfileSwitcher::ProfileSwitcher(BrowserWindow& workspace, QWidget* parent)
    : QWidget(parent)
    , m_workspace(workspace)
{
    setFixedHeight(36);
    setAccessibleName("Profiles");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(PROFILE_CIRCLE_SPACING);
    layout->addStretch(1);

    auto const& profile = m_workspace.profile_context();
    m_compact_profile = new ProfileCircleButton(qstring_from_ak_string(profile.identifier()), qstring_from_ak_string(profile.identity()), true, this);
    layout->addWidget(m_compact_profile, 0, Qt::AlignVCenter);

    m_profiles = new ProfileCircles(this);
    auto* profiles = new QWidget(m_profiles);
    m_profiles_layout = new QHBoxLayout(profiles);
    m_profiles_layout->setContentsMargins(0, 0, 0, 0);
    m_profiles_layout->setSpacing(PROFILE_CIRCLE_SPACING);
    m_profiles_layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_profiles_layout->setSizeConstraint(QLayout::SetMinimumSize);
    m_profiles->setWidget(profiles);
    layout->addWidget(m_profiles);
    layout->addStretch(1);

    refresh();
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (isVisible())
            refresh();
    });
    timer->start(3000);
}

QSize ProfileSwitcher::sizeHint() const
{
    auto margins = layout()->contentsMargins();
    auto count = m_compact ? 1 : static_cast<int>(qMin(m_profile_entries.size(), qsizetype(6)));
    auto width = count * PROFILE_CIRCLE_SIZE + qMax(0, count - 1) * PROFILE_CIRCLE_SPACING;
    return { width + margins.left() + margins.right(), 36 };
}

void ProfileSwitcher::set_compact(bool compact)
{
    m_compact = compact;
    m_compact_profile->setVisible(compact);
    m_profiles->setVisible(!compact);
}

void ProfileSwitcher::refresh()
{
    auto data_root = qstring_from_ak_string(Core::StandardPaths::user_data_directory());
#if defined(AK_OS_WINDOWS)
    data_root = QFileInfo(data_root).dir().absolutePath();
#endif
    QDir profiles(QDir(data_root).filePath("Ladybird/Profiles"));
    auto const& context = m_workspace.profile_context();
    ProfileEntry current_profile { qstring_from_ak_string(context.identifier()), qstring_from_ak_string(context.identity()) };
    QList<ProfileEntry> entries;
    for (auto const& entry : profiles.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        auto name = entry.fileName();
        if (WebView::Profile::is_valid_name(ak_byte_string_from_qstring(name)))
            entries.append(ProfileEntry { name, entry.canonicalFilePath() });
    }
    if (!entries.contains(current_profile))
        entries.append(current_profile);
    if (entries == m_profile_entries)
        return;
    m_profile_entries = AK::move(entries);
    auto count = static_cast<int>(m_profile_entries.size());
    m_profiles->setMaximumWidth(count * PROFILE_CIRCLE_SIZE + (count - 1) * PROFILE_CIRCLE_SPACING);
    while (auto* item = m_profiles_layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (auto const& profile : m_profile_entries) {
        auto const& space = m_workspace.space_id();
        auto current = profile == current_profile && space.has_value() && space->uuid.isNull();
        auto* button = new ProfileCircleButton(profile.name, profile.identity, current, m_profiles->widget());
        m_profiles_layout->addWidget(button);
        if (!current) {
            connect(button, &QToolButton::clicked, this, [this, profile] {
                auto result = Application::the().switch_profile(m_workspace, ak_byte_string_from_qstring(profile.name), ak_byte_string_from_qstring(profile.identity));
                if (result.is_error())
                    QMessageBox::warning(this, "Unable to switch profile", qformatted("{}", result.error()));
            });
        }
    }
    set_compact(m_compact);
    updateGeometry();
}

}
