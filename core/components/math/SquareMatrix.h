#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace analog::math {

template <std::size_t N> using SquareMatrix = std::array<std::array<double, N>, N>;

// Gauss-Jordan with partial pivoting. Returns false and leaves `inverse` untouched if
// the matrix is singular. No allocation: safe on the audio thread.
template <std::size_t N>
[[nodiscard]] bool invert(SquareMatrix<N> matrix, SquareMatrix<N> &inverse) noexcept {
    SquareMatrix<N> result{};
    for (std::size_t i = 0; i < N; ++i)
        result[i][i] = 1.0;

    for (std::size_t column = 0; column < N; ++column) {
        std::size_t pivotRow = column;
        for (std::size_t row = column + 1; row < N; ++row)
            if (std::abs(matrix[row][column]) > std::abs(matrix[pivotRow][column]))
                pivotRow = row;
        const double pivot = matrix[pivotRow][column];
        if (!(std::abs(pivot) > 0.0))
            return false;
        std::swap(matrix[column], matrix[pivotRow]);
        std::swap(result[column], result[pivotRow]);

        const double scale = 1.0 / pivot;
        for (std::size_t k = 0; k < N; ++k) {
            matrix[column][k] *= scale;
            result[column][k] *= scale;
        }
        for (std::size_t row = 0; row < N; ++row) {
            if (row == column)
                continue;
            const double factor = matrix[row][column];
            for (std::size_t k = 0; k < N; ++k) {
                matrix[row][k] -= factor * matrix[column][k];
                result[row][k] -= factor * result[column][k];
            }
        }
    }
    inverse = result;
    return true;
}

} // namespace analog::math
