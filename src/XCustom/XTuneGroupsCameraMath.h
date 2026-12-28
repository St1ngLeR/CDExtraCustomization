#pragma once

#include <cmath>
#include <cctype>
#include <cstdlib>
#include <string>

// sub_5DFD70 accepts FOV values strictly inside (0, 128). The native setter
// substitutes 64.0 when the supplied value is <= 0 or >= flt_6EA4CC (128.0).
static inline bool TuneGroups_IsValidNativeCameraFov(float fovDegrees)
{
    return std::isfinite(fovDegrees) && fovDegrees > 0.0f && fovDegrees < 128.0f;
}

// Parse exactly one numeric FOV scalar. Values outside the native accepted
// range are normalized to the setter's 64-degree fallback instead of causing
// the enclosing .grp definition to be discarded.
static inline bool TuneGroups_ParseCameraFovLine(
    const std::string& source, float& fovDegrees)
{
    const std::size_t first = source.find_first_not_of(" \t\r\n\f\v");
    if (first == std::string::npos)
        return false;

    const std::size_t last = source.find_last_not_of(" \t\r\n\f\v");
    const std::string line = source.substr(first, last - first + 1);
    const char* cursor = line.c_str();
    char* end = nullptr;
    const float parsed = std::strtof(cursor, &end);
    if (end == cursor)
        return false;

    cursor = end;
    while (*cursor && std::isspace(static_cast<unsigned char>(*cursor)))
        ++cursor;
    if (*cursor != '\0')
        return false;

    // Keep the .grp definition alive when its numeric FOV is outside the
    // native projection setter's accepted range. sub_5DFD70 substitutes
    // 64.0 degrees for values <= 0 or >= 128; use that same safe fallback
    // here so a bad FOV cannot make the whole group disappear during loading.
    fovDegrees = TuneGroups_IsValidNativeCameraFov(parsed) ? parsed : 64.0f;
    return true;
}

// Crashday's camera angle representation uses 256 units for a complete turn.
// .grp cameraRotation is a single roll scalar in degrees.
static inline float TuneGroups_DegreesToNativeCameraAngle(float degrees)
{
    const float wrappedDegrees = std::fmod(degrees, 360.0f);
    return wrappedDegrees * (256.0f / 360.0f);
}

static inline float TuneGroups_NormalizeNativeCameraAngle(float angle)
{
    angle = std::fmod(angle, 256.0f);
    if (angle < 0.0f)
        angle += 256.0f;
    return angle;
}

static inline float TuneGroups_AbsoluteNativeCameraAngle(float degrees)
{
    return TuneGroups_NormalizeNativeCameraAngle(
        TuneGroups_DegreesToNativeCameraAngle(degrees));
}

// Native tuning-group cameras do not provide three independent Euler angles.
// sub_5DF7B0 derives pitch/yaw from camera position and look-at; sub_5DF790
// supplies only roll. sub_5DFE50 consumes that roll at cameraObject +0x94.
// Keep the direction derived from the two configured points untouched.
static inline void TuneGroups_ApplyNativeCameraRoll(
    float* cameraObject, float rollDegrees)
{
    if (!cameraObject)
        return;

    cameraObject[0x94 / sizeof(float)] =
        TuneGroups_AbsoluteNativeCameraAngle(rollDegrees);
}
