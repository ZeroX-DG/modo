#pragma once

#include <AK/ByteString.h>
#include <AK/OwnPtr.h>
#include <AK/RefPtr.h>
#include <AK/kmalloc.h>
#include <LibWebView/BrowsingSession.h>
#include <LibWebView/Forward.h>

namespace Ladybird {

class Application;
class Bookmarks;
class BookmarkStore;
class HubConnection;
class ProfileManager;
class SessionStore;
class WebUIPages;

// The UI resources of one profile. A context's identity and its stores never change when another profile is shown.
class ProfileContext final {
    AK_MAKE_NONCOPYABLE(ProfileContext);
    AK_MAKE_NONMOVABLE(ProfileContext);

public:
    AK_ALLOC_WITH_KMALLOC;

    ~ProfileContext();

    ByteString const& identifier() const { return m_identifier; }
    ByteString const& identity() const { return m_identity; }
    ByteString const& config_directory() const { return m_config_directory; }
    ByteString const& data_directory() const { return m_data_directory; }

    HubConnection* hub_connection() const { return m_hub_connection.ptr(); }
    WebView::Settings& settings() const { return *m_settings; }
    Bookmarks& bookmarks() const { return *m_bookmarks; }
    BookmarkStore& bookmark_store() const { return *m_bookmark_store; }
    WebView::HistoryStore& history_store() const { return *m_history_store; }
    WebView::AutocompleteService& autocomplete_service() const { return *m_autocomplete_service; }
    WebUIPages& web_ui_pages() const { return *m_web_ui_pages; }
    SessionStore& session_store(WebView::IsPrivate);
    WebView::FaviconStore& favicon_store(WebView::IsPrivate);
    void reset_private_session();

private:
    friend class Application;
    friend class ProfileManager;

    ProfileContext(ByteString identifier, ByteString identity, ByteString config_directory, ByteString data_directory);

    ByteString const m_identifier;
    ByteString const m_identity;
    ByteString const m_config_directory;
    ByteString const m_data_directory;

    // Application still initializes these during startup. Routing tabs and asynchronous callbacks through their
    // explicit context is a separate step; legacy Application accessors remain pinned to the initial context.
    OwnPtr<WebView::Settings> m_settings;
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
    OwnPtr<WebUIPages> m_web_ui_pages;
    RefPtr<HubConnection> m_hub_connection;
};

}
