#ifndef TRILATERATOR_H
#define TRILATERATOR_H

#include <cmath>
#include <optional>
#include <array>

struct TrilaterationResult {
    double x{};
    double y{};

    double rms_error{};
    double confidence{};

    bool valid{};
};

struct TrilaterationAnchor {
    double x{};
    double y{};
    double distance{};
    double weight{1.0};
};


class Trilaterator {
public:
    static std::optional<TrilaterationResult> calculate(
            const std::array<TrilaterationAnchor, 3>& anchors) {

        constexpr double EPSILON = 1e-9;
        constexpr int MAX_ITERATIONS = 30;

        for (const auto& a : anchors) {
            if (!std::isfinite(a.x) ||
                !std::isfinite(a.y) ||
                !std::isfinite(a.distance) ||
                !std::isfinite(a.weight) ||
                a.distance <= 0.0 ||
                a.weight <= 0.0)
            {
                return std::nullopt;
            }
        }

        // Step 1: Linearized initial estimate.

        const auto& a1 = anchors[0];
        const auto& a2 = anchors[1];
        const auto& a3 = anchors[2];

        const double A =
            2.0 * (a2.x - a1.x);

        const double B =
            2.0 * (a2.y - a1.y);

        const double C =
            2.0 * (a3.x - a1.x);

        const double D =
            2.0 * (a3.y - a1.y);

        const double E =
            a1.distance * a1.distance -
            a2.distance * a2.distance +
            a2.x * a2.x - a1.x * a1.x +
            a2.y * a2.y - a1.y * a1.y;

        const double F =
            a1.distance * a1.distance -
            a3.distance * a3.distance +
            a3.x * a3.x - a1.x * a1.x +
            a3.y * a3.y - a1.y * a1.y;

        const double determinant = A * D - B * C;

        if (std::abs(determinant) < EPSILON)
            return std::nullopt;

        double x = (E * D - B * F) / determinant;
        double y = (A * F - E * C) / determinant;

        // Step 2: Nonlinear least-squares refinement.

        for (int iteration = 0;
             iteration < MAX_ITERATIONS;
             ++iteration)
        {
            double hxx = 0.0;
            double hxy = 0.0;
            double hyy = 0.0;

            double gx = 0.0;
            double gy = 0.0;

            for (const auto& a : anchors) {
                const double dx = x - a.x;
                const double dy = y - a.y;

                const double predicted =
                    std::hypot(dx, dy);

                if (predicted < EPSILON)
                    continue;

                const double residual =
                    predicted - a.distance;

                const double jx = dx / predicted;
                const double jy = dy / predicted;

                const double w = a.weight;

                hxx += w * jx * jx;
                hxy += w * jx * jy;
                hyy += w * jy * jy;

                gx += w * jx * residual;
                gy += w * jy * residual;
            }

            const double det =
                hxx * hyy - hxy * hxy;

            if (std::abs(det) < EPSILON)
                return std::nullopt;

            const double delta_x =
                (hyy * gx - hxy * gy) / det;

            const double delta_y =
                (hxx * gy - hxy * gx) / det;

            x -= delta_x;
            y -= delta_y;

            if (std::hypot(delta_x, delta_y) < 1e-5)
                break;
        }

        // Step 3: Calculate residual error.

        double weighted_error = 0.0;
        double total_weight = 0.0;

        for (const auto& a : anchors) {
            const double predicted =
                std::hypot(x - a.x, y - a.y);

            const double residual =
                predicted - a.distance;

            weighted_error +=
                a.weight * residual * residual;

            total_weight += a.weight;
        }

        if (total_weight <= EPSILON)
            return std::nullopt;

        const double rms_error =
            std::sqrt(weighted_error / total_weight);

        // Step 4: Approximate quality indicator.
        // Requires calibration for the actual environment.

        const double confidence =
            std::exp(-rms_error / 5.0);

        return TrilaterationResult{
            .x = x,
            .y = y,
            .rms_error = rms_error,
            .confidence = confidence,
            .valid = true
        };

    }
};

#endif // !TRILATERATOR_H
