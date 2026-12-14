#ifndef POSITION_TRILATERATOR_H
#define POSITION_TRILATERATOR_H

#include "Common.h"

#include <cmath>
#include <optional>
#include <array>

struct TrilaterationAnchor {
    Position pos;
    double distance{};
    double weight{1.0}; // TODO: calibrate
};

struct TrilaterationResult {
    Position pos;

    double rms_error{};
    double confidence{};

    bool valid{};
};

using OptTrilaterationResult = std::optional<TrilaterationResult>;
using OptPosition = std::optional<Position>;

/* Position trilateration calculator */
class Trilaterator {
    static constexpr double EPSILON = 1e-9;
    static constexpr int MAX_ITERATIONS = 30;
public:
    using AnchorTriplet = std::array<TrilaterationAnchor, 3>;

    static OptTrilaterationResult calculate(const AnchorTriplet& anchors) {

        if (!validInput(anchors))
            return std::nullopt;

        // 1. Linearization of estimate
        auto linearized = linearizeInput(anchors);
        if (!linearized) 
            return std::nullopt;
        
        // 2. Nonlinear least-squares refinement.
        auto refined = refineLeastSquares(anchors, *linearized);
        if (!refined)
            return std::nullopt;
        

        // 3. Calculate residual error.
        auto rmsError = calculateError(anchors, *refined);
        if (rmsError)
            return std::nullopt;

        // 4. Approximate quality indicator.
        auto confidence = std::exp(-(*rmsError) / 5.0);

        return TrilaterationResult {
            .pos = *refined,
            .rms_error = *rmsError,
            .confidence = confidence,
            .valid = true
        };
    }

private:
    static bool validInput (const AnchorTriplet& anchors) {

        for (const auto& a : anchors) {
            if (!std::isfinite(a.pos.x) ||
                !std::isfinite(a.pos.y) ||
                !std::isfinite(a.distance) ||
                !std::isfinite(a.weight) ||
                a.distance <= 0.0 ||
                a.weight <= 0.0)
            {
                return false;
            }
        }

        return true;
    }

    static OptPosition linearizeInput (const AnchorTriplet& anchors) {
        const auto& a1 = anchors[0];
        const auto& a2 = anchors[1];
        const auto& a3 = anchors[2];

        const double A = 2.0 * (a2.pos.x - a1.pos.x);
        const double B = 2.0 * (a2.pos.y - a1.pos.y);
        const double C = 2.0 * (a3.pos.x - a1.pos.x);
        const double D = 2.0 * (a3.pos.y - a1.pos.y);

        const double E =
            a1.distance * a1.distance -
            a2.distance * a2.distance +
            a2.pos.x * a2.pos.x - a1.pos.x * a1.pos.x +
            a2.pos.y * a2.pos.y - a1.pos.y * a1.pos.y;

        const double F =
            a1.distance * a1.distance -
            a3.distance * a3.distance +
            a3.pos.x * a3.pos.x - a1.pos.x * a1.pos.x +
            a3.pos.y * a3.pos.y - a1.pos.y * a1.pos.y;

        const double determinant = A * D - B * C;

        if (std::abs(determinant) < EPSILON)
            return std::nullopt;

        return Position { 
            .x = (E * D - B * F) / determinant,
            .y = (A * F - E * C) / determinant,
        };
    }

    static OptPosition refineLeastSquares(const AnchorTriplet& anchors, Position pos) {
        for (auto it = 0; it< MAX_ITERATIONS; ++it) {
            double hxx = 0.0;
            double hxy = 0.0;
            double hyy = 0.0;

            double gx = 0.0;
            double gy = 0.0;

            for (const auto& a : anchors) {
                const double dx = pos.x - a.pos.x;
                const double dy = pos.y - a.pos.y;

                const double predicted = std::hypot(dx, dy);

                if (predicted < EPSILON)
                    continue;

                const double residual = predicted - a.distance;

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

            const double delta_x = (hyy * gx - hxy * gy) / det;

            const double delta_y = (hxx * gy - hxy * gx) / det;

            pos.x -= delta_x;
            pos.y -= delta_y;

            if (std::hypot(delta_x, delta_y) < 1e-5)
                break;
        }

        return pos;
    }

    static std::optional<double> calculateError(const AnchorTriplet& anchors, Position pos) {
        double weighted_error = 0.0;
        double total_weight = 0.0;

        for (const auto& a : anchors) {
            const double predicted = std::hypot(pos.x - a.pos.x, pos.y - a.pos.y);
            const double residual = predicted - a.distance;

            weighted_error += a.weight * residual * residual;
            total_weight += a.weight;
        }

        if (total_weight <= EPSILON)
            return std::nullopt;

        return std::sqrt(weighted_error / total_weight);
    }
};

#endif // !POSITION_TRILATERATOR_H
