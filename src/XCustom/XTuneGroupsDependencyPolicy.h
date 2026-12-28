#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
#include <vector>
#include "XTuneGroupsRootSequence.h"

namespace TuneGroupsDependencyPolicy
{
    inline bool EqualsNoCase(const std::string& left, const std::string& right)
    {
        if (left.size() != right.size())
            return false;
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            const unsigned char a = static_cast<unsigned char>(left[i]);
            const unsigned char b = static_cast<unsigned char>(right[i]);
            if (std::tolower(a) != std::tolower(b))
                return false;
        }
        return true;
    }

    inline bool IsSafeGroupId(const std::string& id)
    {
        if (id.empty() || id.size() > 47 || id == "." || id == "..")
            return false;

        for (unsigned char ch : id)
        {
            if (!((ch >= 'a' && ch <= 'z') ||
                  (ch >= 'A' && ch <= 'Z') ||
                  (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'))
                return false;
        }
        return true;
    }

    // Parse one .grp dependency row. IDs are separated by any whitespace.
    // A single "-" or "none" explicitly represents an empty dependency list.
    // Duplicates are discarded case-insensitively while the first spelling and
    // input order are retained.
    inline bool ParseGroupIdListLine(
        const std::string& source,
        std::vector<std::string>& groupIds)
    {
        groupIds.clear();
        const char* cursor = source.c_str();

        while (*cursor)
        {
            while (*cursor && std::isspace(static_cast<unsigned char>(*cursor)))
                ++cursor;
            if (!*cursor)
                break;

            const char* start = cursor;
            while (*cursor && !std::isspace(static_cast<unsigned char>(*cursor)))
                ++cursor;
            std::string id(start, static_cast<std::size_t>(cursor - start));

            if (EqualsNoCase(id, "-") || EqualsNoCase(id, "none"))
            {
                if (!groupIds.empty())
                    return false;
                while (*cursor && std::isspace(static_cast<unsigned char>(*cursor)))
                    ++cursor;
                return *cursor == '\0';
            }

            if (!IsSafeGroupId(id))
                return false;

            bool duplicate = false;
            for (const std::string& existing : groupIds)
            {
                if (EqualsNoCase(existing, id))
                {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate)
            {
                if (groupIds.size() >= 23)
                    return false;
                groupIds.push_back(std::move(id));
            }
        }

        return true;
    }

    // Resolve both built-in categories and .grp-defined categories. Custom
    // article types are supplied as parallel arrays after the .grp loader has
    // assigned their unique 0x10..0xFE ArticleType values.
    inline int ResolveArticleType(
        const std::string& groupId,
        const std::vector<std::string>& customGroupIds,
        const std::vector<unsigned char>& customArticleTypes)
    {
        for (int i = 0; i < TuneGroupsRootSequence::kSinglePlayerNativeCount; ++i)
        {
            if (EqualsNoCase(groupId,
                    TuneGroupsRootSequence::kNativeCategoryNames[i]))
            {
                return TuneGroupsRootSequence::kNativeCategoryArticleTypes[i];
            }
        }

        if (EqualsNoCase(groupId, TuneGroupsRootSequence::kCareerShopWeaponsName))
            return TuneGroupsRootSequence::kWeaponsArticleType;

        const std::size_t count = (std::min)(customGroupIds.size(), customArticleTypes.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            if (EqualsNoCase(groupId, customGroupIds[i]))
                return customArticleTypes[i];
        }
        return 0;
    }

    inline bool ContainsArticleType(
        const std::vector<unsigned char>& articleTypes,
        unsigned char articleType)
    {
        for (unsigned char value : articleTypes)
        {
            if (value == articleType)
                return true;
        }
        return false;
    }

    inline bool ContainsGroupId(
        const std::vector<std::string>& groupIds,
        const std::string& groupId)
    {
        for (const std::string& value : groupIds)
        {
            if (EqualsNoCase(value, groupId))
                return true;
        }
        return false;
    }

    inline void AppendUniqueArticleType(
        std::vector<unsigned char>& articleTypes,
        int articleType)
    {
        if (articleType <= 0 || articleType > 0xFF)
            return;

        const unsigned char value = static_cast<unsigned char>(articleType);
        if (!ContainsArticleType(articleTypes, value))
            articleTypes.push_back(value);
    }

    // Resolve an ArticleType back to the stable group ID used by .grp files.
    // This makes reverse dependencies work for both native categories and
    // custom categories without coupling them to root-list indices.
    inline bool ResolveGroupId(
        unsigned char articleType,
        const std::vector<std::string>& customGroupIds,
        const std::vector<unsigned char>& customArticleTypes,
        std::string& groupId)
    {
        groupId.clear();
        for (int i = 0; i < TuneGroupsRootSequence::kSinglePlayerNativeCount; ++i)
        {
            if (articleType == TuneGroupsRootSequence::kNativeCategoryArticleTypes[i])
            {
                groupId = TuneGroupsRootSequence::kNativeCategoryNames[i];
                return true;
            }
        }

        if (articleType == TuneGroupsRootSequence::kWeaponsArticleType)
        {
            groupId = TuneGroupsRootSequence::kCareerShopWeaponsName;
            return true;
        }

        const std::size_t count = (std::min)(customGroupIds.size(), customArticleTypes.size());
        for (std::size_t i = 0; i < count; ++i)
        {
            if (articleType == customArticleTypes[i])
            {
                groupId = customGroupIds[i];
                return true;
            }
        }
        return false;
    }

    // A .grp dependency declaration is a symmetric incompatibility edge:
    //   installing A removes B (forward edge), and installing B removes A
    //   (reverse edge). Direct declarations are still resolved exactly as
    //   before; reverse edges are derived by scanning the loaded custom groups.
    // Parallel custom arrays are built once from the accepted .grp definitions.
    inline void ResolveInstallConflictArticleTypes(
        const std::string& selectedGroupId,
        const std::vector<std::string>* selectedGroupDependencies,
        const std::vector<std::string>& customGroupIds,
        const std::vector<unsigned char>& customArticleTypes,
        const std::vector<std::vector<std::string>>& customGroupDependencies,
        std::vector<unsigned char>& conflictArticleTypes)
    {
        conflictArticleTypes.clear();

        if (selectedGroupDependencies)
        {
            for (const std::string& dependencyId : *selectedGroupDependencies)
            {
                AppendUniqueArticleType(
                    conflictArticleTypes,
                    ResolveArticleType(dependencyId, customGroupIds, customArticleTypes));
            }
        }

        if (selectedGroupId.empty())
            return;

        const std::size_t groupCount = (std::min)(
            customGroupIds.size(),
            (std::min)(customArticleTypes.size(), customGroupDependencies.size()));
        for (std::size_t i = 0; i < groupCount; ++i)
        {
            if (ContainsGroupId(customGroupDependencies[i], selectedGroupId))
                AppendUniqueArticleType(conflictArticleTypes, customArticleTypes[i]);
        }
    }

    // CurrTunings is already scoped to one selected car. Once a token from
    // that list resolves to an ArticleManager record, ArticleType alone is
    // authoritative for dependency removal; re-checking Article+0x20 against
    // the car ID can incorrectly retain installed entries when the article's
    // compatibility key is a shared family/alias rather than the exact ID.
    inline bool ShouldRemoveInstalledArticle(
        bool articleResolved,
        unsigned char articleType,
        const std::vector<unsigned char>& dependencyTypes)
    {
        return articleResolved && ContainsArticleType(dependencyTypes, articleType);
    }
}
