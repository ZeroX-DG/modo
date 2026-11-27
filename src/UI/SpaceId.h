#pragma once

#include <AK/ByteString.h>
#include <QUuid>

namespace Ladybird {

struct SpaceId {
    static SpaceId default_for(ByteString const& profile_identity) { return { profile_identity, {} }; }
    static SpaceId create(ByteString const& profile_identity) { return { profile_identity, QUuid::createUuid() }; }

    bool operator==(SpaceId const&) const = default;

    ByteString profile_identity;
    // The null UUID identifies the profile's default space.
    QUuid uuid;
};

}
