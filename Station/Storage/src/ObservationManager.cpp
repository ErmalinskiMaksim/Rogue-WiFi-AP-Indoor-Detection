// #include "ObservationManager.h"
//
// ObservationManager::ObservationManager(ObservationManagerConfig config)
//     : m_config{std::move(config)}
// {
//     if (m_config.retention <= Sec::zero())
//         throw std::invalid_argument("Invalid observation retention");
//
//     if (m_config.max_observations_per_anchor == 0)
//         throw std::invalid_argument("Invalid observation history limit");
//
//     if (m_config.max_access_points == 0)
//         throw std::invalid_argument("Invalid AP limit");
// }
//
// bool ObservationManager::addObservation(
//         uint64_t probe_id, const WifiAccessPoint& ap, Timestamp timestamp) {
//
//     const auto key = toBssidString(ap.bssid);
//
//     auto it = m_accessPoints.find(key);
//
//     if (it == m_accessPoints.end()) {
//         if (m_accessPoints.size() >= m_config.max_access_points)
//             return false;
//
//         AccessPointRecord record;
//
//         record.bssid = ap.bssid;
//         record.first_seen = timestamp;
//         record.last_seen = timestamp;
//
//         it = m_accessPoints.emplace(
//             key,
//             std::move(record)
//         ).first;
//     }
//
//     auto& record = it->second;
//
//     auto [anchor_it, inserted] =
//         record.anchors.try_emplace(probe_id);
//
//     auto& history = anchor_it->second;
//
//     if (inserted)
//         history.probe_id = probe_id;
//
//     // Reject out-of-order observations for now.
//     if (!history.observations.empty() &&
//         timestamp < history.observations.back().timestamp)
//     {
//         return false;
//     }
//
//     // Add complete observation.
//     history.observations.push_back({
//         .probe_id = probe_id,
//         .timestamp = timestamp,
//         .ap = ap
//     });
//
//     ++record.total_observations;
//
//     record.last_seen = std::max(
//         record.last_seen,
//         timestamp
//     );
//
//     pruneHistory(history, timestamp);
//
//     return true;
// }
//
// void ObservationManager::pruneAccessPoint(AccessPointRecord& record, Timestamp now) {
//     for (auto it = record.anchors.begin();
//          it != record.anchors.end();)
//     {
//         pruneHistory(it->second, now);
//
//         if (it->second.observations.empty())
//             it = record.anchors.erase(it);
//         else
//             ++it;
//     }
// }
//
// const AccessPointRecord* 
// ObservationManager::getAccessPoint(const Mac& bssid) const noexcept {
//     const auto it = m_accessPoints.find(
//         toBssidString(bssid)
//     );
//
//     if (it == m_accessPoints.end())
//         return nullptr;
//
//     return &it->second;
// }
//
// std::vector<const AccessPointRecord*>
// ObservationManager::getAllAccessPoints() const {
//     std::vector<const AccessPointRecord*> result;
//
//     result.reserve(m_accessPoints.size());
//
//     for (const auto& [key, record] : m_accessPoints)
//         result.push_back(&record);
//
//     return result;
// }
//
// bool ObservationManager::contains(const Mac& bssid) const noexcept {
//     return m_accessPoints.contains(toBssidString(bssid));
// }
//
// size_t ObservationManager::size() const noexcept {
//     return m_accessPoints.size();
// }
//
// void ObservationManager::clear() noexcept {
//     m_accessPoints.clear();
// }
