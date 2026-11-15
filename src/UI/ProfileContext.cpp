#include "ProfileContext.h"

#include <LibWebView/AutocompleteService.h>
#include <LibWebView/FaviconStore.h>
#include <LibWebView/HistoryStore.h>
#include <LibWebView/Settings.h>
#include <UI/Qt/Bookmarks.h>
#include <UI/Qt/BookmarkStore.h>
#include <UI/Qt/HubConnection.h>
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
