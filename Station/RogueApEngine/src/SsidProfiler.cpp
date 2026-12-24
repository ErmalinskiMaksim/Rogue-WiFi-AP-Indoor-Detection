#include "SsidProfiler.h"
#include "Protocol.h"
#include "WifiFlagParser.h"

void SsidProfiler::process(const MeasurementEnvelope& envelope) {
    std::visit([&](const auto& measurement) {
        using T = std::decay_t<decltype(measurement)>;

        if constexpr (std::is_same_v<T, MgmtMeasurement>
                || std::is_same_v<T, CsiMeasurement>) {
            processAp(envelope, measurement.ap);
        } else if constexpr (std::is_same_v<T, WifiSnapshot>) {
            for (const auto& ap : measurement.access_points) {
                processAp(envelope, ap);
            }
        }

    }, envelope.measurement);
}

void SsidProfiler::reset() {
    m_stats.clear();
}

SsidProfilesSnapshot SsidProfiler::makeSnapshot() const {
    SsidProfilesSnapshot snapshot;

    for (const auto& [ssid, profile] : m_stats) {
        SsidProfileSnapshot profileSnapshot{
            .ssid = profile.ssid,
            .times = profile.times,
            .bssid_frequency = profile.bssid_frequency,
            .bssid_observations = profile.bssid_observations,
            .rsn_frequency = profile.rsn_frequency,
            .channel_frequency = profile.channel_frequency,
            .phy_frequency = profile.phy_frequency,
            .probe_frequency = profile.probe_frequency,
            .window_stats = profile.window_stats
        };

        snapshot.profiles.emplace(
            ssid,
            std::move(profileSnapshot)
        );
    }

    return snapshot;
}

bool SsidProfiler::isActive(const ObservationTimes& times, WallTimestamp now, Sec timeout) const {
    if (!times.last_seen)
        return false;

    if (now < *times.last_seen)
        return true;

    return now - *times.last_seen <= timeout;
}


void SsidProfiler::processAp(const MeasurementEnvelope& envelope, const ApObservation& ap) {
    if (!ap.ssid)
        return;

    auto [it, inserted] = m_stats.try_emplace(*ap.ssid);

    auto& profile = it->second;

    if (inserted) {
        profile.ssid = *ap.ssid;
    }

    updateProfile(profile, envelope, ap);
}

void SsidProfiler::updateProfile(SsidProfile& profile, const MeasurementEnvelope& envelope, const ApObservation& ap) {
    const auto timestamp = envelope.received_at_utc;

    // SSID-level temporal statistics
    profile.times.observe(timestamp);

    // BSSID-level distribution
    ++profile.bssid_frequency[ap.bssid];

    // BSSID-level temporal statistics
    profile.bssid_observations[ap.bssid].observe(timestamp);

    // RSN distribution
    if (ap.rsn) {
        ++profile.rsn_frequency[*ap.rsn];
    }

    // Channel distribution
    ++profile.channel_frequency[ap.rx.channel];

    // PHY capability distribution
    updatePhyFrequency(profile.phy_frequency, ap.flags);

    // Probe distribution
    ++profile.probe_frequency[envelope.probe_id];

    profile.windowManager.observe(timestamp, [&](SsidWindowStats& stats) {
        ++stats.observation_count;
        ++stats.bssid_frequency[ap.bssid];
        if (ap.rsn) ++stats.rsn_frequency[*ap.rsn];
        ++stats.channel_frequency[ap.rx.channel];
        updatePhyFrequency(stats.phy_frequency, ap.flags);
        ++stats.probe_frequency[envelope.probe_id];
    });

    if (auto completed = profile.windowManager.takeCompleted()) {
        if (profile.window_stats.size() >= MAX_SAVED_WINDOWS)
            profile.window_stats.pop_front();
        profile.window_stats.push_back(std::move(*completed));
    }
}

void SsidProfiler::updatePhyFrequency(FrequencyMap<PhyMode>& mode, uint16_t flags) {
    if (WifiFlagParser::supportsPhy11b(flags))
        ++mode[PhyMode::IEEE80211b];

    if (WifiFlagParser::supportsPhy11g(flags))
        ++mode[PhyMode::IEEE80211g];

    if (WifiFlagParser::supportsPhy11a(flags))
        ++mode[PhyMode::IEEE80211a];

    if (WifiFlagParser::supportsPhy11n(flags))
        ++mode[PhyMode::IEEE80211n];

    if (WifiFlagParser::supportsPhy11ac(flags))
        ++mode[PhyMode::IEEE80211ac];

    if (WifiFlagParser::supportsPhy11ax(flags))
        ++mode[PhyMode::IEEE80211ax];

    if (WifiFlagParser::supportsPhy11Lr(flags))
        ++mode[PhyMode::IEEE80211lr];
}
