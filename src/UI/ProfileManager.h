#pragma once

#include <AK/ByteString.h>
#include <AK/Error.h>
#include <AK/HashMap.h>
#include <AK/NonnullOwnPtr.h>
#include <UI/ProfileContext.h>

namespace Ladybird {

// Owns contexts by the canonical identity supplied by the Hub, including custom-path and temporary profiles.
// Registering a context does not launch a Hub, initialize its stores, or select it for a window.
class ProfileManager final {
    AK_MAKE_NONCOPYABLE(ProfileManager);
    AK_MAKE_NONMOVABLE(ProfileManager);

public:
    ProfileManager() = default;

    ErrorOr<ProfileContext*> add_profile(ByteString identifier, ByteString canonical_identity, ByteString config_directory, ByteString data_directory);
    ProfileContext* find(ByteString const& canonical_identity);
    ProfileContext const* find(ByteString const& canonical_identity) const;
    size_t size() const { return m_profiles.size(); }
    void for_each(Function<void(ProfileContext&)> const&) const;

    // Compatibility access for the single-profile UI. Further registrations never change this context.
    ProfileContext* initial_profile_if_any() const { return m_initial_profile; }
    ProfileContext& initial_profile() const;

private:
    HashMap<ByteString, NonnullOwnPtr<ProfileContext>> m_profiles;
    ProfileContext* m_initial_profile { nullptr };
};

}
