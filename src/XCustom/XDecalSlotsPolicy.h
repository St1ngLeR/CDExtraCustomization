#pragma once

#include <cstddef>
#include <cstdio>
#include <string>

namespace DecalSlotsPolicy
{
    constexpr unsigned kFirstNativeTextureIndex = 1;
    constexpr unsigned kLastNativeTextureIndex = 4;
    constexpr unsigned kFirstExtendedTextureIndex = 5;
    constexpr unsigned kLastExtendedTextureIndex = 8;
    constexpr unsigned kFirstNativeDecalIndex = 1;
    constexpr unsigned kLastNativeDecalIndex = 4;
    constexpr unsigned kFirstExtendedDecalIndex = 5;
    constexpr unsigned kLastDecalIndex = 8;
    constexpr unsigned kLastTextureIndex = 8;
    constexpr unsigned kDecalIndexCount = kLastDecalIndex;

    inline bool IsExtendedTextureKeyCombination(unsigned textureIndex, unsigned decalIndex)
    {
        return textureIndex >= kFirstNativeTextureIndex &&
            textureIndex <= kLastTextureIndex &&
            decalIndex >= kFirstNativeDecalIndex &&
            decalIndex <= kLastDecalIndex &&
            (textureIndex >= kFirstExtendedTextureIndex ||
                decalIndex >= kFirstExtendedDecalIndex);
    }

    inline bool BuildExtendedTextureKey(
        unsigned textureIndex,
        unsigned decalIndex,
        char* destination,
        std::size_t destinationSize)
    {
        if (!destination || destinationSize == 0 ||
            !IsExtendedTextureKeyCombination(textureIndex, decalIndex))
            return false;

        const int written = std::snprintf(
            destination, destinationSize, "tex%utoapplydecal%u", textureIndex, decalIndex);
        return written > 0 && static_cast<std::size_t>(written) < destinationSize;
    }

    // Native sub_44CDD0 applies decals only when decaltype exists and its
    // value compares equal to the literal "decal". sub_6964B9 returns zero
    // for an equal string, so the original `if (!sub_6964B9(...))` branch
    // enables decal processing on equality.
    inline bool ShouldProcessDecalType(bool keyPresent, const std::string& value)
    {
        return keyPresent && value == "decal";
    }

    inline std::string BuildCarTexturePrefix(const std::string& carFolder)
    {
        return "../trkdata/cars/" + carFolder + "/";
    }

    inline std::string BuildMaterialCandidate(
        const std::string& modelPrefix,
        const std::string& normalizedTexturePath)
    {
        return modelPrefix + "." + normalizedTexturePath;
    }

    inline bool MatchesMaterial(
        const std::string& currentMaterial,
        const std::string& modelPrefix,
        const std::string& normalizedTexturePath)
    {
        return !normalizedTexturePath.empty() &&
            BuildMaterialCandidate(modelPrefix, normalizedTexturePath) == currentMaterial;
    }
}
