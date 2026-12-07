#pragma once
#include "raymath.h"
#include <algorithm>
namespace engine {
// Shared by editing and prefab merging: q and -q encode the same rotation.
// Quaternion distance preserves 0.01-degree edits while tolerating float noise.
inline bool sameRotation(Quaternion a, Quaternion b) {
    a = QuaternionNormalize(a);
    b = QuaternionNormalize(b);
    return std::min(QuaternionLength(QuaternionSubtract(a, b)),
                    QuaternionLength(QuaternionAdd(a, b))) < .00001f;
}
} // namespace engine
