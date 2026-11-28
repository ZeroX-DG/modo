#include "SpaceSwitcher.h"

#include <AK/HashFunctions.h>
#include <LibCore/StandardPaths.h>
#include <LibWebView/Profile.h>
#include <UI/BrowserWindow.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/StringUtils.h>

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>

namespace Ladybird {

static constexpr int SPACE_BUTTON_SIZE = 30;
static constexpr int SPACE_BUTTON_SPACING = 3;

static constexpr auto SPACE_EMOJIS = to_array<char const*>({
    "🌿", "🪐", "🌊", "🧩", "🎧", "🍊", "🐚", "🛶", "🔭", "🛰️", "🌵", "🗻",
    "🐙", "🎒", "🛠️", "🌙", "📚", "🧭", "💡", "🎨", "🚲", "☕", "🦋", "🍉",
    "🔮", "🌻", "🦊", "🌋", "🎮", "🧪", "⛺", "📷", "🚀", "🌴", "🔑", "🦜",
});

static QString automatic_emoji(SpaceId const& id)
{
    auto hash = pair_int_hash(id.profile_identity.hash(), static_cast<u32>(qHash(id.uuid)));
    return QString::fromUtf8(SPACE_EMOJIS[hash % SPACE_EMOJIS.size()]);
}

static QStringList emoji_choices()
{
    QStringList choices { "Automatic" };
    for (auto* emoji : SPACE_EMOJIS)
        choices.append(QString::fromUtf8(emoji));
    return choices;
}

static String emoji_value(QString const& text)
{
    auto value = text.trimmed();
    return value == "Automatic" ? String {} : ak_string_from_qstring(value);
}

static QString display_name(String const& name, ByteString const& profile_name)
{
    return name.is_empty() ? qstring_from_ak_string(profile_name) : qstring_from_ak_string(name.bytes_as_string_view());
}

class SpaceButton final : public QToolButton {
public:
    using QToolButton::QToolButton;

private:
    virtual void nextCheckState() override { }
};

class SpaceStrip final : public QScrollArea {
public:
    using QScrollArea::QScrollArea;
    virtual QSize minimumSizeHint() const override { return { 0, SPACE_BUTTON_SIZE }; }

private:
    virtual void wheelEvent(QWheelEvent* event) override
    {
        auto delta = event->pixelDelta();
        auto horizontal_delta = delta.isNull() ? event->angleDelta().x() / 3 : delta.x();
        auto vertical_delta = delta.isNull() ? event->angleDelta().y() / 3 : delta.y();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - (horizontal_delta != 0 ? horizontal_delta : vertical_delta));
        event->accept();
    }
};

SpaceSwitcher::SpaceSwitcher(BrowserWindow& workspace, QWidget* parent)
    : QWidget(parent)
    , m_workspace(workspace)
{
    setFixedHeight(36);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(SPACE_BUTTON_SPACING);
    layout->setAlignment(Qt::AlignCenter);

    m_strip = new SpaceStrip(this);
    m_strip->setObjectName("ModoSpaceStrip");
    m_strip->setAccessibleName("Spaces");
    m_strip->setFrameShape(QFrame::NoFrame);
    m_strip->setFocusPolicy(Qt::NoFocus);
    m_strip->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_strip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_strip->setFixedHeight(SPACE_BUTTON_SIZE);
    m_strip->setMinimumWidth(0);
    m_strip->setWidgetResizable(true);
    m_strip->viewport()->setAutoFillBackground(false);
    m_strip->viewport()->setObjectName("ModoSpaceStripViewport");
    auto* spaces = new QWidget(m_strip);
    spaces->setObjectName("ModoSpaceStripContents");
    m_spaces_layout = new QHBoxLayout(spaces);
    m_spaces_layout->setContentsMargins(0, 0, 0, 0);
    m_spaces_layout->setSpacing(SPACE_BUTTON_SPACING);
    m_spaces_layout->setSizeConstraint(QLayout::SetMinimumSize);
    m_strip->setWidget(spaces);
    spaces->setAutoFillBackground(false);
    layout->addWidget(m_strip);

    m_add_button = new QToolButton(this);
    m_add_button->setObjectName("ModoNewSpace");
    m_add_button->setFixedSize(SPACE_BUTTON_SIZE, SPACE_BUTTON_SIZE);
    m_add_button->setText("+");
    auto add_font = m_add_button->font();
    add_font.setPixelSize(20);
    m_add_button->setFont(add_font);
    m_add_button->setToolTip("New Space");
    m_add_button->setAccessibleName("New Space");
    m_add_button->setFocusPolicy(Qt::StrongFocus);
    layout->addWidget(m_add_button);
    connect(m_add_button, &QToolButton::clicked, this, &SpaceSwitcher::create_space);

    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (isVisible())
            refresh();
    });
    timer->start(3000);
}

void SpaceSwitcher::set_compact(bool compact)
{
    if (m_compact == compact)
        return;
    m_compact = compact;
    m_add_button->setVisible(!compact);
    reveal_current_space();
}

void SpaceSwitcher::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refresh();
    reveal_current_space();
}

bool SpaceSwitcher::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() == QEvent::FocusIn) {
        if (auto* button = qobject_cast<QToolButton*>(object))
            m_strip->ensureWidgetVisible(button, 0, 0);
    }
    return QWidget::eventFilter(object, event);
}

SessionSpace const* SpaceSwitcher::current_space() const
{
    if (auto window_id = m_workspace.session_window_id(); window_id.has_value())
        return m_workspace.session().space_for_window(*window_id);
    return nullptr;
}

QList<SpaceSwitcher::ProfileEntry> SpaceSwitcher::available_profiles() const
{
    auto data_root = qstring_from_ak_string(Core::StandardPaths::user_data_directory());
#if defined(AK_OS_WINDOWS)
    data_root = QFileInfo(data_root).dir().absolutePath();
#endif
    QDir profiles(QDir(data_root).filePath("Ladybird/Profiles"));
    QList<ProfileEntry> entries;
    auto append_profile = [&](ByteString name, ByteString identity) {
        if (identity.is_empty() || std::any_of(entries.begin(), entries.end(), [&](auto const& entry) { return entry.identity == identity; }))
            return;
        entries.append(ProfileEntry { AK::move(name), AK::move(identity), {} });
    };
    Application::the().profiles().for_each([&](auto& profile) {
        append_profile(profile.identifier(), profile.identity());
    });
    for (auto const& entry : profiles.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        auto name = ak_byte_string_from_qstring(entry.fileName());
        if (WebView::Profile::is_valid_name(name))
            append_profile(AK::move(name), ak_byte_string_from_qstring(entry.canonicalFilePath()));
    }
    std::sort(entries.begin(), entries.end(), [](auto const& left, auto const& right) {
        if (left.name == right.name)
            return left.identity < right.identity;
        return left.name < right.name;
    });
    for (qsizetype i = 0; i < entries.size(); ++i) {
        auto& entry = entries[i];
        entry.label = qstring_from_ak_string(entry.name);
        if ((i > 0 && entries[i - 1].name == entry.name) || (i + 1 < entries.size() && entries[i + 1].name == entry.name))
            entry.label += QString(" (%1)").arg(qstring_from_ak_string(entry.identity));
    }
    return entries;
}

QList<SpaceSwitcher::SpaceEntry> SpaceSwitcher::available_spaces() const
{
    QList<SpaceEntry> entries;
    auto& application = Application::the();
    auto is_private = m_workspace.is_private();
    for (auto const& profile : available_profiles()) {
        auto append_space = [&](QUuid uuid, QString const& name, QString const& emoji = {}) {
            entries.append(SpaceEntry { { profile.identity, uuid }, profile.name, name, profile.label, emoji });
        };
        Vector<SessionSpace> disk_spaces;
        auto const* spaces = &disk_spaces;
        if (auto* context = application.profiles().find(profile.identity)) {
            spaces = &context->session_store(is_private).spaces();
        } else if (is_private == WebView::IsPrivate::No) {
            if (auto catalog = SessionStore::read_space_catalog(profile.identity); !catalog.is_error())
                disk_spaces = catalog.release_value();
        }
        bool has_default_space = false;
        for (auto const& space : *spaces) {
            auto emoji = qstring_from_ak_string(space.emoji.bytes_as_string_view());
            if (space.id == SessionStore::default_space_id) {
                append_space({}, display_name(space.name, profile.name), emoji);
                has_default_space = true;
            } else if (auto uuid = QUuid::fromString(qstring_from_ak_string(space.id.bytes_as_string_view())); !uuid.isNull()) {
                append_space(uuid, display_name(space.name, profile.name), emoji);
            }
        }
        if (!has_default_space)
            append_space({}, qstring_from_ak_string(profile.name));
    }
    return entries;
}

void SpaceSwitcher::refresh()
{
    auto spaces = available_spaces();
    if (spaces == m_spaces)
        return;
    m_spaces = AK::move(spaces);
    m_current_button = nullptr;
    while (auto* item = m_spaces_layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    for (auto const& space : m_spaces) {
        auto* button = new SpaceButton(m_strip->widget());
        button->setObjectName("ModoSpaceEmoji");
        button->setFixedSize(SPACE_BUTTON_SIZE, SPACE_BUTTON_SIZE);
        button->setText(space.emoji.isEmpty() ? automatic_emoji(space.id) : space.emoji);
        auto font = button->font();
        font.setPixelSize(10);
        button->setFont(font);
        auto description = QString("%1 · %2").arg(space.name, space.profile_label);
        button->setToolTip(description);
        button->setAccessibleName(description);
        button->setFocusPolicy(Qt::StrongFocus);
        button->setCheckable(true);
        auto selected = m_workspace.space_id() == space.id;
        button->setChecked(selected);
        button->setProperty("spaceName", space.name);
        button->setProperty("spaceProfile", space.profile_label);
        button->installEventFilter(this);
        m_spaces_layout->addWidget(button);
        button->show();
        connect(button, &QToolButton::clicked, this, [this, space] {
            if (auto result = Application::the().switch_space(m_workspace, space.id, space.profile_name); result.is_error())
                QMessageBox::warning(this, "Unable to switch space", qformatted("{}", result.error()));
        });
        if (!selected)
            continue;

        m_current_button = button;
        auto* menu = new QMenu(button);
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QWidget::customContextMenuRequested, menu, [button, menu](QPoint const& position) {
            menu->popup(button->mapToGlobal(position));
        });
        auto* rename = menu->addAction("Rename Space…", this, &SpaceSwitcher::rename_space);
        rename->setObjectName("ModoRenameSpace");
        auto* change_emoji = menu->addAction("Change Emoji…", this, &SpaceSwitcher::change_emoji);
        change_emoji->setObjectName("ModoChangeSpaceEmoji");
        if (!space.id.uuid.isNull()) {
            auto* remove = menu->addAction("Delete Space…", this, &SpaceSwitcher::delete_space);
            remove->setObjectName("ModoDeleteSpace");
        }
    }
    m_strip->setMaximumWidth(m_spaces_layout->sizeHint().width());
    reveal_current_space();
}

void SpaceSwitcher::reveal_current_space()
{
    if (!m_current_button)
        return;
    QTimer::singleShot(0, this, [this] {
        if (m_current_button)
            m_strip->ensureWidgetVisible(m_current_button, 0, 0);
    });
}

void SpaceSwitcher::create_space()
{
    auto const profiles = available_profiles();
    QDialog dialog(window());
    dialog.setWindowTitle("New Space");
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    layout->addLayout(form);
    auto* name = new QLineEdit(&dialog);
    name->setObjectName("ModoNewSpaceName");
    auto* profile = new QComboBox(&dialog);
    profile->setObjectName("ModoNewSpaceProfile");
    for (auto const& entry : profiles) {
        profile->addItem(entry.label);
        if (entry.identity == m_workspace.profile_context().identity())
            profile->setCurrentIndex(profile->count() - 1);
    }
    form->addRow("Name", name);
    auto* emoji = new QComboBox(&dialog);
    emoji->setObjectName("ModoNewSpaceEmoji");
    emoji->setEditable(true);
    emoji->setInsertPolicy(QComboBox::NoInsert);
    emoji->addItems(emoji_choices());
    emoji->setToolTip("Choose or paste one emoji");
    form->addRow("Emoji", emoji);
    form->addRow("Profile", profile);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto* create = buttons->button(QDialogButtonBox::Ok);
    create->setText("Create");
    create->setEnabled(false);
    connect(name, &QLineEdit::textChanged, &dialog, [create](QString const& text) { create->setEnabled(!text.trimmed().isEmpty()); });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    name->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return;

    auto const& entry = profiles.at(profile->currentIndex());
    auto& app = Application::the();
    auto created = app.create_space(m_workspace, ak_string_from_qstring(name->text().trimmed()), entry.identity, entry.name, emoji_value(emoji->currentText()));
    if (created.is_error()) {
        QMessageBox::warning(this, "Unable to create space", qformatted("{}", created.error()));
        return;
    }
    if (auto result = app.switch_space(m_workspace, created.value()); result.is_error())
        QMessageBox::warning(this, "Unable to open space", qformatted("{}", result.error()));
    refresh();
}

void SpaceSwitcher::rename_space()
{
    auto const* space = current_space();
    if (!space)
        return;
    bool accepted = false;
    auto name = QInputDialog::getText(window(), "Rename Space", "Name", QLineEdit::Normal,
        display_name(space->name, m_workspace.profile_context().identifier()), &accepted);
    if (!accepted)
        return;
    auto result = Application::the().rename_space(m_workspace, ak_string_from_qstring(name.trimmed()));
    if (result.is_error()) {
        QMessageBox::warning(this, "Unable to rename space", qformatted("{}", result.error()));
        return;
    }
    QTimer::singleShot(0, this, &SpaceSwitcher::refresh);
}

void SpaceSwitcher::change_emoji()
{
    auto const* space = current_space();
    if (!space)
        return;
    QInputDialog dialog(window());
    dialog.setWindowTitle("Change Space Emoji");
    dialog.setLabelText("Choose or paste one emoji");
    dialog.setComboBoxItems(emoji_choices());
    dialog.setComboBoxEditable(true);
    dialog.setTextValue(space->emoji.is_empty() ? QString("Automatic") : qstring_from_ak_string(space->emoji.bytes_as_string_view()));
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (auto result = Application::the().set_space_emoji(m_workspace, emoji_value(dialog.textValue())); result.is_error()) {
        QMessageBox::warning(this, "Unable to change emoji", qformatted("{}", result.error()));
        return;
    }
    QTimer::singleShot(0, this, &SpaceSwitcher::refresh);
}

void SpaceSwitcher::delete_space()
{
    auto const* space = current_space();
    if (!space)
        return;
    if (m_workspace.tab_count() > 0) {
        auto const name = display_name(space->name, m_workspace.profile_context().identifier());
        QMessageBox dialog(QMessageBox::Warning, "Delete Space", {}, QMessageBox::Cancel, window());
        dialog.setTextFormat(Qt::PlainText);
        dialog.setText(QString("Delete “%1” and close its tabs?").arg(name));
        auto* remove = dialog.addButton("Delete", QMessageBox::DestructiveRole);
        dialog.setDefaultButton(QMessageBox::Cancel);
        dialog.exec();
        if (dialog.clickedButton() != remove)
            return;
    }
    Application::the().delete_space(m_workspace, [self = QPointer<SpaceSwitcher>(this)](auto result) {
        if (self && result.is_error())
            QMessageBox::warning(self, "Unable to delete space", qformatted("{}", result.error()));
    });
}

}
