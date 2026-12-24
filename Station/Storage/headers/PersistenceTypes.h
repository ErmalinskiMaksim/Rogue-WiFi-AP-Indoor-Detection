#ifndef PERSISTENCE_TYPES_H
#define PERSISTENCE_TYPES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

using ObservationId = uint64_t;
using AnalysisId = uint64_t;
using MeasurementId = uint64_t;

using Blob = std::vector<std::byte>;

enum class MeasurementType : uint8_t {
    Csi = 1,
    Snapshot = 2,
    Management = 3
};

struct SerializedArtifact {
    uint32_t schema_version{};
    Blob data;
};

#endif
