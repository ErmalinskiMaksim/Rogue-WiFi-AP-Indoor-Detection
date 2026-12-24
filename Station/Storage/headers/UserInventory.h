#ifndef USER_REPOSITORY_H
#define USER_REPOSITORY_H

#include "RsnParser.h"
#include "Common.h"

// struct KnownAp {
//     Mac bssid;
//     std::string ssid;
//     RsnFingerprint security;
// };
//
// struct KnownApSnapshot {
//     KnownAp knownAp;
// };

class IKnownApRepository {
public:
    virtual ~IKnownApRepository() = default;

    // virtual std::optional<KnownAp> findByBssid(const Mac& bssid) const = 0;
    //
    // virtual std::vector<KnownAp> findBySsid(std::string_view ssid) const = 0;
};

#endif
