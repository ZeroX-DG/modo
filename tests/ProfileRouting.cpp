#include <LibCore/EventLoop.h>
#include <LibIPC/TransportHandle.h>
#include <LibTest/TestCase.h>
#include <LibURL/Parser.h>
#include <LibWebView/SearchEngine.h>
#include <UI/ProfileManager.h>
#include <UI/Qt/HubConnection.h>
#include <UI/Qt/RemoteDownloads.h>

using namespace Ladybird;

struct TestHubConnection {
    IPC::TransportHandle peer;
    NonnullRefPtr<HubConnection> connection;

    ~TestHubConnection() { connection->shutdown(); }
};

static TestHubConnection make_connection(ProfileContext& profile)
{
    auto transports = MUST(IPC::TransportHandle::create_pair());
    auto connection = adopt_ref(*new HubConnection(MUST(transports.second.create_transport())));
    profile.attach_hub_connection(connection);
    return { move(transports.first), move(connection) };
}

static void answer_request(HubConnection& connection, u64 id, ByteString body)
{
    auto message = make<Messages::HubClient::RequestFinished>(id, false, Optional<u32> { 200 }, Vector<HTTP::Header> {}, move(body));
    auto reply = MUST(static_cast<HubClientStub&>(connection).handle(move(message)));
    EXPECT(!reply);
}

TEST_CASE(profile_connections_route_overlapping_request_ids_to_their_own_callbacks)
{
    Core::EventLoop loop;
    ProfileManager profiles;
    auto* first = MUST(profiles.add_profile("work", "/data/work", "/config/work", "/data/work"));
    auto* second = MUST(profiles.add_profile("personal", "/data/personal", "/config/personal", "/data/personal"));
    auto first_hub = make_connection(*first);
    auto second_hub = make_connection(*second);
    EXPECT_EQ(&first_hub.connection->profile_context(), first);
    EXPECT_EQ(&second_hub.connection->profile_context(), second);
    EXPECT(!HubConnection::the_if_connected());

    size_t first_answers = 0;
    size_t second_answers = 0;
    auto first_id = first_hub.connection->fetch_search_suggestions("test"_string, "one"_string, WebView::IsPrivate::No, [&](auto response) {
        EXPECT_EQ(response.body, "first");
        ++first_answers;
    });
    auto second_id = second_hub.connection->fetch_search_suggestions("test"_string, "two"_string, WebView::IsPrivate::No, [&](auto response) {
        EXPECT_EQ(response.body, "second");
        ++second_answers;
    });
    EXPECT_EQ(first_id, second_id);
    answer_request(*second_hub.connection, second_id, "second");
    EXPECT_EQ(first_answers, 0u);
    EXPECT_EQ(second_answers, 1u);
    answer_request(*first_hub.connection, first_id, "first");
    EXPECT_EQ(first_answers, 1u);
    answer_request(*first_hub.connection, first_id, "ignored duplicate");
    EXPECT_EQ(first_answers, 1u);
}

TEST_CASE(profile_autocomplete_cancellation_does_not_cancel_another_connection)
{
    Core::EventLoop loop;
    ProfileManager profiles;
    auto* first = MUST(profiles.add_profile("work", "/data/work", "/config/work", "/data/work"));
    auto* second = MUST(profiles.add_profile("personal", "/data/personal", "/config/personal", "/data/personal"));
    auto first_hub = make_connection(*first);
    auto second_hub = make_connection(*second);
    WebView::SearchEngine engine { .name = "test"_string, .query_url = "https://search.example/?q={}"_string };
    bool first_answered = false;
    bool second_answered = false;
    auto cancel_first = first->fetch_remote_suggestions(engine, "one"_string, WebView::IsPrivate::No, [&](auto) { first_answered = true; });
    auto cancel_second = second->fetch_remote_suggestions(engine, "two"_string, WebView::IsPrivate::No, [&](auto) { second_answered = true; });
    cancel_first();
    answer_request(*first_hub.connection, 1, "ignored canceled reply");
    answer_request(*second_hub.connection, 1, "second");
    EXPECT(!first_answered);
    EXPECT(second_answered);
    cancel_second();
}

TEST_CASE(profile_downloads_with_the_same_id_remain_independent)
{
    ProfileManager profiles;
    auto* first = MUST(profiles.add_profile("work", "/data/work", "/config/work", "/data/work"));
    auto* second = MUST(profiles.add_profile("personal", "/data/personal", "/config/personal", "/data/personal"));
    Hub::DownloadState first_download {};
    first_download.id = 7;
    first_download.url = URL::Parser::basic_parse("https://work.example/file"sv).release_value();
    first_download.destination = "/tmp/work-file";
    first_download.downloaded_size = 10;
    auto second_download = first_download;
    second_download.url = URL::Parser::basic_parse("https://personal.example/file"sv).release_value();
    second_download.destination = "/tmp/personal-file";
    second_download.downloaded_size = 20;
    first->downloads().did_add(first_download);
    second->downloads().did_add(second_download);
    EXPECT_EQ(first->downloads().download(7)->downloaded_size, 10u);
    EXPECT_EQ(second->downloads().download(7)->downloaded_size, 20u);
    first->downloads().did_remove(7, WebView::IsPrivate::No);
    EXPECT(!first->downloads().download(7).has_value());
    EXPECT(second->downloads().download(7).has_value());
}
