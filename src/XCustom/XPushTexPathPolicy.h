#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace PushTexPathPolicy
{
    inline std::string NormalizeSlashes(std::string value)
    {
        std::replace(value.begin(), value.end(), '\\', '/');
        return value;
    }

    inline std::string LowerAscii(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c)
        {
            return static_cast<char>(std::tolower(c));
        });
        return value;
    }

    inline std::string TextureStem(const std::string& value)
    {
        std::string normalized = NormalizeSlashes(value);
        const std::size_t slash = normalized.find_last_of('/');
        const std::size_t basename = slash == std::string::npos ? 0 : slash + 1;
        const std::size_t dot = normalized.find_last_of('.');
        if (dot != std::string::npos && dot >= basename)
            normalized.erase(dot);
        return normalized;
    }

    inline std::string NormalizeSourceKey(const std::string& value)
    {
        std::string stem = TextureStem(value);
        const std::size_t slash = stem.find_last_of('/');
        if (slash != std::string::npos)
            stem.erase(0, slash + 1);
        return LowerAscii(std::move(stem));
    }

    // sunshd.tga is a special per-vehicle shadow texture ID stored by the
    // vehicle-spec object, not an ordinary PolyObj material-table row.
    inline bool IsSharedCarShadowSource(const std::string& value)
    {
        return NormalizeSourceKey(value) == "sunshd";
    }

    inline const char* DefaultCarShadowReplacement()
    {
        return "sunshd.tga";
    }

    inline bool IsSupportedTextureExtension(const std::string& value)
    {
        const std::string normalized = NormalizeSlashes(value);
        const std::size_t slash = normalized.find_last_of('/');
        const std::size_t dot = normalized.find_last_of('.');
        if (dot == std::string::npos || (slash != std::string::npos && dot < slash))
            return true;
        const std::string extension = LowerAscii(normalized.substr(dot));
        return extension == ".dds" || extension == ".tga";
    }

    inline bool IsSafeRelativeTexturePath(const std::string& value)
    {
        if (value.empty())
            return false;
        const std::string normalized = NormalizeSlashes(value);
        if (normalized[0] == '/' || normalized.find(':') != std::string::npos)
            return false;

        std::size_t start = 0;
        while (start <= normalized.size())
        {
            const std::size_t end = normalized.find('/', start);
            const std::string component = normalized.substr(
                start, end == std::string::npos ? std::string::npos : end - start);
            if (component.empty() || component == ".." || component == ".")
                return false;
            if (end == std::string::npos)
                break;
            start = end + 1;
        }
        return true;
    }

    inline bool IsSafeCarFolderName(const std::string& value)
    {
        if (value.empty() || value.size() > 47 || value == "." || value == "..")
            return false;
        for (unsigned char ch : value)
        {
            if (!((ch >= 'a' && ch <= 'z') ||
                  (ch >= 'A' && ch <= 'Z') ||
                  (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'))
                return false;
        }
        return true;
    }

    inline std::string BuildCarTextureDirectory(const std::string& carFolder)
    {
        if (!IsSafeCarFolderName(carFolder))
            return {};
        return std::string("TRKDATA/CARS/") + carFolder;
    }

    inline std::vector<std::string> SplitDirectoryComponents(const std::string& value)
    {
        std::vector<std::string> components;
        const std::string normalized = NormalizeSlashes(value);
        std::size_t start = 0;
        while (start < normalized.size())
        {
            const std::size_t end = normalized.find('/', start);
            const std::string component = normalized.substr(
                start, end == std::string::npos ? std::string::npos : end - start);
            if (!component.empty())
                components.push_back(component);
            if (end == std::string::npos)
                break;
            start = end + 1;
        }
        return components;
    }

    inline bool EqualPathComponentNoCase(const std::string& left, const std::string& right)
    {
        return LowerAscii(left) == LowerAscii(right);
    }

    inline std::string JoinAbsoluteDirectory(
        const std::string& rootDirectory,
        const std::string& relativeDirectory)
    {
        std::string root = NormalizeSlashes(rootDirectory);
        while (root.size() > 1 && root.back() == '/')
            root.pop_back();
        std::string relative = NormalizeSlashes(relativeDirectory);
        while (!relative.empty() && relative.front() == '/')
            relative.erase(relative.begin());
        if (root.empty() || relative.empty() || relative.find(':') != std::string::npos)
            return {};
        return root + "/" + relative;
    }

    inline bool SplitAbsoluteWindowsDirectory(
        const std::string& value,
        std::string& volume,
        std::vector<std::string>& components)
    {
        volume.clear();
        components.clear();
        const std::string normalized = NormalizeSlashes(value);
        if (normalized.size() < 3 || normalized[1] != ':' || normalized[2] != '/')
            return false;
        volume = LowerAscii(normalized.substr(0, 2));
        components = SplitDirectoryComponents(normalized.substr(3));

        std::vector<std::string> collapsed;
        for (const std::string& component : components)
        {
            if (component.empty() || component == ".")
                continue;
            if (component == "..")
            {
                if (collapsed.empty())
                    return false;
                collapsed.pop_back();
                continue;
            }
            collapsed.push_back(component);
        }
        components.swap(collapsed);
        return true;
    }

    inline std::string BuildRelativeWindowsDirectoryPath(
        const std::string& currentAbsoluteDirectory,
        const std::string& targetAbsoluteDirectory)
    {
        std::string currentVolume;
        std::string targetVolume;
        std::vector<std::string> current;
        std::vector<std::string> target;
        if (!SplitAbsoluteWindowsDirectory(currentAbsoluteDirectory, currentVolume, current) ||
            !SplitAbsoluteWindowsDirectory(targetAbsoluteDirectory, targetVolume, target) ||
            currentVolume != targetVolume)
            return {};

        std::size_t common = 0;
        while (common < current.size() && common < target.size() &&
               EqualPathComponentNoCase(current[common], target[common]))
            ++common;

        std::string relative;
        for (std::size_t i = common; i < current.size(); ++i)
        {
            if (!relative.empty())
                relative += '/';
            relative += "..";
        }
        for (std::size_t i = common; i < target.size(); ++i)
        {
            if (!relative.empty())
                relative += '/';
            relative += target[i];
        }
        return relative.empty() ? std::string(".") : relative;
    }

    // The inputs are game-root-relative directory names; the generated result
    // may legitimately contain leading '..' components (TEXTURES -> TRKDATA).
    inline std::string BuildRelativeDirectoryPath(
        const std::string& baseDirectory,
        const std::string& targetDirectory)
    {
        if (!IsSafeRelativeTexturePath(baseDirectory) ||
            !IsSafeRelativeTexturePath(targetDirectory))
            return {};

        const std::vector<std::string> base = SplitDirectoryComponents(baseDirectory);
        const std::vector<std::string> target = SplitDirectoryComponents(targetDirectory);
        if (base.empty() || target.empty())
            return {};

        std::size_t common = 0;
        while (common < base.size() && common < target.size() &&
               EqualPathComponentNoCase(base[common], target[common]))
            ++common;

        std::string relative;
        for (std::size_t i = common; i < base.size(); ++i)
        {
            if (!relative.empty())
                relative += '/';
            relative += "..";
        }
        for (std::size_t i = common; i < target.size(); ++i)
        {
            if (!relative.empty())
                relative += '/';
            relative += target[i];
        }
        return relative.empty() ? std::string(".") : relative;
    }

    inline std::string DirectoryName(const std::string& path)
    {
        const std::string normalized = NormalizeSlashes(path);
        const std::size_t slash = normalized.find_last_of('/');
        return slash == std::string::npos ? std::string() : normalized.substr(0, slash);
    }

    inline bool IsSourceDirectoryForCar(
        const std::string& sourceDirectory,
        const std::string& carFolder)
    {
        if (sourceDirectory.empty() || !IsSafeCarFolderName(carFolder))
            return false;

        std::string normalized = LowerAscii(NormalizeSlashes(sourceDirectory));
        while (normalized.size() > 1 && normalized.back() == '/')
            normalized.pop_back();

        const std::string suffix = std::string("trkdata/cars/") + LowerAscii(carFolder);
        if (normalized == suffix || normalized == std::string("../") + suffix ||
            normalized == std::string("./") + suffix)
            return true;

        const std::string slashSuffix = std::string("/") + suffix;
        return normalized.size() >= slashSuffix.size() &&
            normalized.compare(normalized.size() - slashSuffix.size(),
                slashSuffix.size(), slashSuffix) == 0;
    }

    inline std::string JoinRelativePath(
        const std::string& directory,
        const std::string& fileStem)
    {
        if (directory.empty() || directory == ".")
            return fileStem;
        if (fileStem.empty())
            return directory;
        return NormalizeSlashes(directory) + "/" + NormalizeSlashes(fileStem);
    }

    inline std::string BuildImageCandidate(
        const std::string& directory,
        const std::string& nativeName,
        const char* extension)
    {
        return JoinRelativePath(directory, nativeName) + extension;
    }

    // sub_5E0CE0 strips the last four characters and sub_5E5DF0 replaces
    // the final three characters with "tex". Therefore these native APIs
    // must receive a three-character image extension, even when DDS exists.
    inline std::string BuildNativeLoaderInputName(const std::string& extensionlessPath)
    {
        return extensionlessPath + ".tga";
    }

    inline void BuildNativeImageCandidates(
        const std::string& replacement,
        std::string& nativeName,
        std::string& ddsPath,
        std::string& tgaPath,
        std::string& texPath)
    {
        nativeName = TextureStem(replacement);
        ddsPath = nativeName + ".dds";
        tgaPath = nativeName + ".tga";
        texPath = nativeName + ".tex";
    }
}
