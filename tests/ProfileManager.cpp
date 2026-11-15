#include <LibTest/TestCase.h>
#include <LibURL/Parser.h>
#include <UI/ProfileManager.h>
#include <UI/Qt/SessionStore.h>

using namespace Ladybird;

TEST_CASE(profile_registry_starts_without_a_context)
{
    ProfileManager profiles;
    EXPECT_EQ(profiles.size(), 0u);
    EXPECT(!profiles.initial_profile_if_any());
    EXPECT(!profiles.find("/profiles/missing"));
    EXPECT(profiles.add_profile("work", {}, "/config/work", "/data/work").is_error());
    EXPECT_EQ(profiles.size(), 0u);
    EXPECT(!profiles.initial_profile_if_any());
}

TEST_CASE(profile_registry_preserves_identity_and_directory_metadata)
{
    ProfileManager profiles;
    auto* context = MUST(profiles.add_profile("work", "/data/work", "/config/work", "/data/work"));
    EXPECT_EQ(context->identifier(), "work");
    EXPECT_EQ(context->identity(), "/data/work");
    EXPECT_EQ(context->config_directory(), "/config/work");
    EXPECT_EQ(context->data_directory(), "/data/work");
    EXPECT_EQ(profiles.find("/data/work"), context);
    EXPECT_EQ(&profiles.initial_profile(), context);
    EXPECT(!context->hub_connection());

    EXPECT(profiles.add_profile("another-name", "/data/work", "/other/config", "/other/data").is_error());
    EXPECT_EQ(profiles.size(), 1u);
    EXPECT_EQ(profiles.find("/data/work"), context);
    EXPECT_EQ(context->identifier(), "work");
}

TEST_CASE(profile_registry_keys_custom_profiles_by_identity_instead_of_name)
{
    ProfileManager profiles;
    auto* first = MUST(profiles.add_profile("custom", "/profiles/first", "/profiles/first/config", "/profiles/first/data"));
    auto* second = MUST(profiles.add_profile("custom", "/profiles/second", "/profiles/second/config", "/profiles/second/data"));
    EXPECT_NE(first, second);
    EXPECT_EQ(profiles.size(), 2u);
    EXPECT_EQ(profiles.find("/profiles/first"), first);
    EXPECT_EQ(profiles.find("/profiles/second"), second);
    EXPECT_EQ(&profiles.initial_profile(), first);
}

TEST_CASE(profile_context_addresses_remain_stable_as_registry_grows)
{
    ProfileManager profiles;
    auto* initial = MUST(profiles.add_profile("work", "/data/work", "/config/work", "/data/work"));
    for (auto index = 0; index < 64; ++index) {
        auto identity = ByteString::formatted("/profiles/{}", index);
        MUST(profiles.add_profile("custom", identity, ByteString::formatted("{}/config", identity), ByteString::formatted("{}/data", identity)));
    }
    EXPECT_EQ(profiles.size(), 65u);
    EXPECT_EQ(profiles.find("/data/work"), initial);
    EXPECT_EQ(&profiles.initial_profile(), initial);
}

static void close_private_tab(ProfileContext& context, StringView url)
{
    auto& store = context.session_store(WebView::IsPrivate::Yes);
    auto tab_id = MUST(store.tab_opened({ .window_id = {}, .initial_url = URL::Parser::basic_parse(url).release_value(), .insertion_index = {} }));
    MUST(store.tab_closed({ .tab_id = tab_id, .closed_at = UnixDateTime::now() }));
}

TEST_CASE(private_sessions_are_owned_and_reset_independently_per_profile)
{
    ProfileManager profiles;
    auto* first = MUST(profiles.add_profile("work", "/data/work", "/config/work", "/data/work"));
    auto* second = MUST(profiles.add_profile("personal", "/data/personal", "/config/personal", "/data/personal"));
    auto& first_store = first->session_store(WebView::IsPrivate::Yes);
    auto& second_store = second->session_store(WebView::IsPrivate::Yes);
    EXPECT_NE(&first_store, &second_store);
    EXPECT(!first_store.is_persistent());
    EXPECT(!second_store.is_persistent());
    EXPECT_NE(&first->favicon_store(WebView::IsPrivate::Yes), &second->favicon_store(WebView::IsPrivate::Yes));

    close_private_tab(*first, "https://work.example/"sv);
    EXPECT(first_store.has_closed_units());
    EXPECT(!second_store.has_closed_units());
    close_private_tab(*second, "https://personal.example/"sv);
    first->reset_private_session();
    EXPECT(!first->session_store(WebView::IsPrivate::Yes).has_closed_units());
    EXPECT_EQ(&second->session_store(WebView::IsPrivate::Yes), &second_store);
    EXPECT(second_store.has_closed_units());
}
