#pragma once

#include <AK/ByteString.h>
#include <AK/HashMap.h>
#include <AK/OwnPtr.h>
#include <AK/Optional.h>
#include <AK/RefPtr.h>
#include <AK/kmalloc.h>
#include <LibWebView/BrowsingSession.h>
#include <LibWebView/Autocomplete.h>
#include <LibWebView/Forward.h>

namespace Ladybird {

class Application;
class ApplicationActions;
class Bookmarks;
class BookmarkStore;
class HubConnection;
class ProfileManager;
class RemoteView;
class RemoteDownloads;
class SessionStore;
class WebUIPages;

// The UI resources of one profile. A context's identity and its stores never change when another profile is shown.
class ProfileContext final : public WebView::AutocompleteHost {
    AK_MAKE_NONCOPYABLE(ProfileContext);
    AK_MAKE_NONMOVABLE(ProfileContext);

public:
    AK_ALLOC_WITH_KMALLOC;

    ~ProfileContext() override;

    ByteString const& identifier() const { return m_identifier; }
    ByteString const& identity() const { return m_identity; }
    ByteString const& config_directory() const { return m_config_directory; }
    ByteString const& data_directory() const { return m_data_directory; }

    HubConnection* hub_connection() const { return m_hub_connection.ptr(); }
    void attach_hub_connection(NonnullRefPtr<HubConnection>);
    WebView::Settings& settings() const { return *m_settings; }
    Optional<u16> devtools_port() const { return m_devtools_port; }
    Bookmarks& bookmarks() const { return *m_bookmarks; }
    BookmarkStore& bookmark_store() const { return *m_bookmark_store; }
    WebView::HistoryStore& history_store() const { return *m_history_store; }
    virtual WebView::AutocompleteService& autocomplete_service() override { return *m_autocomplete_service; }
    virtual WebView::Settings& autocomplete_settings() override { return *m_settings; }
    virtual void resolve_external_url_handler(URL::URL const&, WebView::ExternalURLHandlerCallback) const override;
    virtual Function<void()> fetch_remote_suggestions(WebView::SearchEngine const&, String const&, WebView::IsPrivate, Function<void(RemoteResponse)>) override;
    WebUIPages& web_ui_pages() const { return *m_web_ui_pages; }
    ApplicationActions& actions() const { return *m_actions; }
    SessionStore& session_store(WebView::IsPrivate);
    WebView::FaviconStore& favicon_store(WebView::IsPrivate);
    void reset_private_session();
    RemoteDownloads& downloads();
    RemoteView* find_view(u64) const;
    void for_each_view(Function<void(RemoteView&)> const&) const;

private:
    friend class Application;
    friend class ProfileManager;
    friend class RemoteView;

    ProfileContext(ByteString identifier, ByteString identity, ByteString config_directory, ByteString data_directory);

    ByteString const m_identifier;
    ByteString const m_identity;
    ByteString const m_config_directory;
    ByteString const m_data_directory;

    // Application initializes these when loading the profile. Legacy accessors stay pinned to the startup context.
    OwnPtr<WebView::Settings> m_settings;
    Optional<u16> m_devtools_port;
    bool m_gpu_painting_enabled { true };
    bool m_cpu_painting_bar_dismissed { false };
    OwnPtr<SessionStore> m_session_store;
    OwnPtr<SessionStore> m_private_session_store;
    OwnPtr<WebView::FaviconStore> m_favicon_store;
    OwnPtr<WebView::FaviconStore> m_private_favicon_store;
    OwnPtr<BookmarkStore> m_bookmark_store;
    OwnPtr<WebView::HistoryStore> m_history_store;
    OwnPtr<WebView::AutocompleteService> m_autocomplete_service;
    bool m_should_remove_unreferenced_favicons { false };
    OwnPtr<Bookmarks> m_bookmarks;
    // Pages and bookmark observers must be destroyed before the stores they observe.
    OwnPtr<RemoteDownloads> m_downloads;
    OwnPtr<WebUIPages> m_web_ui_pages;
    OwnPtr<ApplicationActions> m_actions;
    RefPtr<HubConnection> m_hub_connection;
    HashMap<u64, RemoteView*> m_views;
    HashMap<u64, NonnullOwnPtr<WebView::PictureInPictureWindow>> m_picture_in_picture_windows;
    HashMap<u64, NonnullRefPtr<WebView::ExternalURLHandler>> m_external_url_handlers;
    u64 m_next_external_url_handler_id { 1 };
};

}
