#include "ProfileContext.h"

#include <LibHTTP/HeaderList.h>
#include <LibWebView/AutocompleteService.h>
#include <LibWebView/FaviconStore.h>
#include <LibWebView/HistoryStore.h>
#include <LibWebView/PictureInPictureWindow.h>
#include <LibWebView/Settings.h>
#include <UI/Qt/Application.h>
#include <UI/Qt/BookmarkStore.h>
#include <UI/Qt/Bookmarks.h>
#include <UI/Qt/HubConnection.h>
#include <UI/Qt/RemoteDownloads.h>
#include <UI/Qt/RemoteView.h>
#include <UI/Qt/SessionStore.h>
#include <UI/Qt/WebUIPage.h>

namespace Ladybird {

ProfileContext::ProfileContext(ByteString identifier, ByteString identity, ByteString config_directory, ByteString data_directory)
    : m_identifier(move(identifier))
    , m_identity(move(identity))
    , m_config_directory(move(config_directory))
    , m_data_directory(move(data_directory))
{
}

ProfileContext::~ProfileContext() = default;

RemoteDownloads& ProfileContext::downloads()
{
    if (!m_downloads)
        m_downloads = make<RemoteDownloads>(*this);
    return *m_downloads;
}

void ProfileContext::attach_hub_connection(NonnullRefPtr<HubConnection> connection)
{
    VERIFY(!m_hub_connection);
    connection->bind_profile(*this);
    m_hub_connection = move(connection);
}

RemoteView* ProfileContext::find_view(u64 id) const
{
    return m_views.get(id).value_or(nullptr);
}

void ProfileContext::for_each_view(Function<void(RemoteView&)> const& callback) const
{
    for (auto const& [id, view] : m_views)
        callback(*view);
}

Function<void()> ProfileContext::fetch_remote_suggestions(WebView::SearchEngine const& engine, String const& query, WebView::IsPrivate is_private, Function<void(RemoteResponse)> on_response)
{
    auto* connection = hub_connection();
    VERIFY(connection);
    auto request_id = connection->fetch_search_suggestions(engine.name, query, is_private, [on_response = move(on_response)](auto response) {
        auto content_type = HTTP::HeaderList::create(move(response.headers))->get("Content-Type"sv);
        on_response({ .had_network_error = response.had_network_error, .response_code = response.response_code, .content_type = move(content_type), .body = MUST(ByteBuffer::copy(response.body.bytes())) });
    });
    return [connection = connection->make_weak_ptr<HubConnection>(), request_id] {
        if (connection)
            connection->stop_request(request_id);
    };
}

void ProfileContext::resolve_external_url_handler(URL::URL const& url, WebView::ExternalURLHandlerCallback callback) const
{
    Application::the().resolve_external_url_handler(url, move(callback));
}

SessionStore& ProfileContext::session_store(WebView::IsPrivate is_private)
{
    if (is_private == WebView::IsPrivate::No)
        return *m_session_store;
    if (!m_private_session_store)
        m_private_session_store = SessionStore::create();
    return *m_private_session_store;
}

WebView::FaviconStore& ProfileContext::favicon_store(WebView::IsPrivate is_private)
{
    if (is_private == WebView::IsPrivate::No)
        return *m_favicon_store;
    if (!m_private_favicon_store)
        m_private_favicon_store = WebView::FaviconStore::create();
    return *m_private_favicon_store;
}

void ProfileContext::reset_private_session()
{
    m_private_session_store = nullptr;
    m_private_favicon_store = nullptr;
}

}
