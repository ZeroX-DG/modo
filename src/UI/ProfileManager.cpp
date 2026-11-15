#include "ProfileManager.h"

namespace Ladybird {

ErrorOr<ProfileContext*> ProfileManager::add_profile(ByteString identifier, ByteString canonical_identity, ByteString config_directory, ByteString data_directory)
{
    if (canonical_identity.is_empty())
        return Error::from_string_literal("A profile context requires a canonical identity");
    if (m_profiles.contains(canonical_identity))
        return Error::from_string_literal("A context for this profile is already registered");

    auto context = adopt_own(*new ProfileContext(move(identifier), canonical_identity, move(config_directory), move(data_directory)));
    auto* pointer = context.ptr();
    m_profiles.set(move(canonical_identity), move(context));
    if (!m_initial_profile)
        m_initial_profile = pointer;
    return pointer;
}

ProfileContext* ProfileManager::find(ByteString const& canonical_identity)
{
    return m_profiles.get(canonical_identity).value_or(nullptr);
}

ProfileContext const* ProfileManager::find(ByteString const& canonical_identity) const
{
    return m_profiles.get(canonical_identity).value_or(nullptr);
}

ProfileContext& ProfileManager::initial_profile() const
{
    VERIFY(m_initial_profile);
    return *m_initial_profile;
}

void ProfileManager::for_each(Function<void(ProfileContext&)> const& callback) const
{
    for (auto const& [identity, context] : m_profiles)
        callback(*context);
}

}
