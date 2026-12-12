#ifndef MEASUREMENT_REPOSITORY_H
#define MEASUREMENT_REPOSITORY_H

#include "MeasurementDispatcher.h"
#include <sqlite3.h>

class IMeasurementRepository {
public:
    virtual ~IMeasurementRepository() = default;

    virtual MeasurementId save(
        const MeasurementEnvelope& envelope
    ) = 0;

    virtual std::optional<StoredMeasurement> find(
        MeasurementId id
    ) const = 0;
};

class SqliteMeasurementRepository final
    : public IMeasurementRepository
{
public:
    explicit SqliteMeasurementRepository(
        const std::string& database_path
    );

    ~SqliteMeasurementRepository() override;

    SqliteMeasurementRepository(
        const SqliteMeasurementRepository&
    ) = delete;

    SqliteMeasurementRepository& operator=(
        const SqliteMeasurementRepository&
    ) = delete;

    MeasurementId save(
        const MeasurementEnvelope& envelope
    ) override;

    std::optional<StoredMeasurement> find(
        MeasurementId id
    ) const override;

private:
    // sqlite3* m_db{nullptr};
};

#endif // !MEASUREMENT_REPOSITORY_H
