#include "ProfileSwitcher.h"

#include <LibCore/StandardPaths.h>
#include <LibWebView/Profile.h>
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
        setFixedSize(24, 24);
    }

    virtual QSize sizeHint() const override { return { 24, 24 }; }

protected:
    // The selected circle belongs to this persistent profile workspace.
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
        return widget() ? widget()->sizeHint() : QSize(0, 24);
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

ProfileSwitcher::ProfileSwitcher(ProfileContext& profile, QWidget* parent)
    : QWidget(parent)
    , m_profile(profile)
{
    setFixedHeight(36);
    setAccessibleName("Profiles");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addStretch(1);

    m_current_profile = new ProfileCircleButton(qstring_from_ak_string(m_profile.identifier()), qstring_from_ak_string(m_profile.identity()), true, this);
    layout->addWidget(m_current_profile, 0, Qt::AlignVCenter);

    m_other_profiles = new ProfileCircles(this);
    auto* profiles = new QWidget(m_other_profiles);
    m_profiles_layout = new QHBoxLayout(profiles);
    m_profiles_layout->setContentsMargins(0, 0, 0, 0);
    m_profiles_layout->setSpacing(4);
    m_profiles_layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_profiles_layout->setSizeConstraint(QLayout::SetMinimumSize);
    m_other_profiles->setWidget(profiles);
    layout->addWidget(m_other_profiles);
    layout->addStretch(1);

    refresh();
    set_compact(false);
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
    return { 24 + static_cast<int>(qMin(m_profile_names.size(), qsizetype(5))) * 28 + margins.left() + margins.right(), 36 };
}

void ProfileSwitcher::set_compact(bool compact)
{
    m_compact = compact;
    m_other_profiles->setVisible(!compact && !m_profile_names.isEmpty());
}

void ProfileSwitcher::refresh()
{
    auto data_root = qstring_from_ak_string(Core::StandardPaths::user_data_directory());
#if defined(AK_OS_WINDOWS)
    data_root = QFileInfo(data_root).dir().absolutePath();
#endif
    QDir profiles(QDir(data_root).filePath("Ladybird/Profiles"));
    auto current_identity = qstring_from_ak_string(m_profile.identity());
    QStringList names;
    for (auto const& entry : profiles.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        auto name = entry.fileName();
        if (WebView::Profile::is_valid_name(ak_byte_string_from_qstring(name)) && entry.canonicalFilePath() != current_identity)
            names.append(name);
    }
    if (names == m_profile_names)
        return;
    m_profile_names = names;
    m_other_profiles->setMaximumWidth(qMax(0, static_cast<int>(names.size()) * 28 - 4));
    while (auto* item = m_profiles_layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (auto const& name : names) {
        auto* button = new ProfileCircleButton(name, QFileInfo(profiles.filePath(name)).canonicalFilePath(), false, m_other_profiles->widget());
        auto identity = ak_byte_string_from_qstring(QFileInfo(profiles.filePath(name)).canonicalFilePath());
        connect(button, &QToolButton::clicked, this, [this, name, identity] {
            auto* workspace = browser_window_for_widget(this);
            if (!workspace)
                return;
            auto result = Application::the().switch_profile(*workspace, ak_byte_string_from_qstring(name), identity);
            if (result.is_error())
                QMessageBox::warning(this, "Unable to switch profile", qformatted("{}", result.error()));
        });
        m_profiles_layout->addWidget(button);
    }
    set_compact(m_compact);
    updateGeometry();
}

}
