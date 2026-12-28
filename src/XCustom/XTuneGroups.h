#pragma once

// Custom tuning-group data layer.
// Included after XNumPlate.h so the existing NumPlate game-filesystem
// wrappers can be reused. All file access goes through the game's VFS.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>
#include <limits>
#include <cstdio>
#include "XTuneGroupsRootSequence.h"
#include "XTuneGroupsStockPolicy.h"
#include "XTuneGroupsDependencyPolicy.h"

// Defined by XEntitiesList.h; shared with the stock-click diagnostic hooks.
// Keep the game translation unit self-contained. These helpers intentionally
// live here instead of relying on XTuneGroupsCameraMath.h being visible through
// a separate include, which caused MSVC C3861 errors in BuildFix28/31. The
// standalone camera-math header remains available to the focused tests.
static inline bool TuneGroups_IsValidNativeCameraFov(float fovDegrees)
{
    return std::isfinite(fovDegrees) && fovDegrees > 0.0f && fovDegrees < 128.0f;
}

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

// Crashday stores one native roll angle in 256 units per revolution. Pitch/yaw
// remain derived by the original game from camera position and look-at point.
static inline void TuneGroups_ApplyNativeCameraRoll(
    float* cameraObject, float rollDegrees)
{
    if (!cameraObject)
        return;

    float nativeRoll = std::fmod(rollDegrees, 360.0f) * (256.0f / 360.0f);
    nativeRoll = std::fmod(nativeRoll, 256.0f);
    if (nativeRoll < 0.0f)
        nativeRoll += 256.0f;

    cameraObject[0x94 / sizeof(float)] = nativeRoll;
}

// Root-category scrolling is owned by XEntitiesList.h. The group dispatcher
// needs the currently selected logical offset while sub_530880 is building
// the root page.
extern int entry_offset;

struct TuneGroupDefinition
{
    std::string id;              // .grp filename without extension
    std::string displayName;     // literal text or localization key
    int listIndex = -1;          // 0..10, from .grp
    BYTE articleType = 0;        // unique slot 0x10..0xFE, independent of listIndex
    // Retained from the .grp format. This must not be copied to 0x7961C0:
    // that byte is the live Garage.ShopPreview.Active state, not a policy bit.
    bool usePreview = false;
    bool useCustomCamera = false;
    float cameraPosition[3] = { 0.f, 0.f, 0.f };
    float cameraLookAt[3] = { 0.f, 0.f, 0.f };
    // One explicit native camera angle: roll around the viewing direction.
    // Pitch/yaw are derived by the game from cameraPosition/cameraLookAt.
    float cameraRollDegrees = 0.f;
    // Native projection FOV in degrees. Stock general tuning pages use 35.0.
    float cameraFovDegrees = 35.f;
    // Group IDs whose currently installed articles must be removed before
    // applying an article from this group. IDs may reference built-in
    // categories or any other accepted .grp definition.
    std::vector<std::string> removeGroupIdsBeforeInstall;
};

static std::vector<TuneGroupDefinition> g_tuneGroupDefinitions;
static bool g_tuneGroupsLoaded = false;
static bool g_tuneGroupsLoadInProgress = false;

// Scratch engine strings used while parsing each car's xshop.lst.
// The game builds the article list on its main thread, so this parser context
// is intentionally non-reentrant just like the game's own text tokenizer.
alignas(4) static BYTE g_tuneXShopGameString[0x40] = {};

// State shared by the real per-car parser call hook at 0x6903F5 and its
// follow-up xshop parser call. The game builds this manager on its main thread.
static DWORD g_tuneGroupsPerCarManager = 0;
static DWORD g_tuneGroupsPerCarCount = 0;
static DWORD g_tuneGroupsPerCarContext = 0;
static DWORD g_tuneGroupsPerCarA5 = 0;
static DWORD g_tuneGroupsNativeParser = 0x00691390;

// sub_695B53: return the engine string's char buffer.
static __declspec(naked) const char* __cdecl TuneGroups_GameStringCStr(void*)
{
    __asm
    {
        push ebx
        mov eax, [esp + 8]
        xor edx, edx
        push 0695B53h
        call dword ptr [esp]
        add esp, 4
        pop ebx
        ret
    }
}

// sub_696550: native Win32 file test (GetFileAttributesA). The original game
// treats a nonzero return as "file not found". Relative names are resolved
// against the active native game directory / process working directory.
static __declspec(naked) int __cdecl TuneGroups_GameFileMissing(const char*)
{
    __asm
    {
        push ebx
        mov eax, [esp + 8]
        xor edx, edx
        push 0696550h
        call dword ptr [esp]
        add esp, 4
        pop ebx
        ret
    }
}

// The tokenizer is global in the game (dword_7DF0F4); these wrappers mirror
// the exact functions used by shop.lst parsing.
static __declspec(naked) void __cdecl TuneGroups_GameTokenizerOpen(void*, void*)
{
    __asm
    {
        push ebx
        mov eax, [esp + 8]
        mov edx, [esp + 0Ch]
        push 06606D0h
        call dword ptr [esp]
        add esp, 4
        pop ebx
        ret
    }
}

static __declspec(naked) const char* __cdecl TuneGroups_GameTokenizerRead(const char*)
{
    __asm
    {
        push ebx
        mov edx, [esp + 8]
        push 0661200h
        call dword ptr [esp]
        add esp, 4
        pop ebx
        ret
    }
}

static __declspec(naked) int __cdecl TuneGroups_GameTokenizerEOF(const char*)
{
    __asm
    {
        push ebx
        mov edx, [esp + 8]
        push 0661180h
        call dword ptr [esp]
        add esp, 4
        pop ebx
        ret
    }
}

static __declspec(naked) void __cdecl TuneGroups_GameTokenizerClose()
{
    __asm
    {
        push ebx
        push 0660970h
        call dword ptr [esp]
        add esp, 4
        pop ebx
        ret
    }
}

// Keep the status-returning native call local to this feature. Some older
// XNumPlate.h variants declare NumPlate_GameSetSubdirectory as void even
// though the underlying sub_672700 returns its status in EAX. Calling through
// that declaration makes it impossible to test whether the directory switch
// succeeded, so this wrapper preserves the native return value independently
// of the shared NumPlate helper's C++ declaration.
static __declspec(naked) int __cdecl TuneGroups_GameSetSubdirectoryStatus(void*, void*)
{
    __asm
    {
        push ebx
        mov ecx, [esp + 8]
        mov eax, ecx
        mov edx, [esp + 0Ch]
        push 0672700h
        call dword ptr [esp]
        add esp, 4
        pop ebx
        ret
    }
}

static bool TuneGroups_SetGameDirectory(const char* path)
{
    void* gameDirectory = *reinterpret_cast<void**>(0x7E5FF0);
    if (!gameDirectory || !path || !path[0])
        return false;

    alignas(4) BYTE gamePath[0x40] = {};
    NumPlate_GameStringInit(gamePath, path);
    const int result = TuneGroups_GameSetSubdirectoryStatus(gameDirectory, gamePath);
    NumPlate_GameStringDestroy(gamePath);
    // sub_672700 returns zero only when the requested game subdirectory was
    // accepted. Do not cache an empty scan if ModLoader has not exposed the
    // mod-only directory yet.
    return result == 0;
}

static bool TuneGroups_ReadGameFileLines(
    const char* filename,
    std::vector<std::string>& lines)
{
    lines.clear();
    if (!filename || TuneGroups_GameFileMissing(filename))
        return false;

    alignas(4) BYTE gameFilename[0x40] = {};
    alignas(4) BYTE gameMode[0x20] = {};
    NumPlate_GameStringInit(gameFilename, filename);
    NumPlate_GameStringInit(gameMode, "r");
    TuneGroups_GameTokenizerOpen(gameFilename, gameMode);
    NumPlate_GameStringDestroy(gameMode);
    NumPlate_GameStringDestroy(gameFilename);

    // Match the game text-file reader: read a complete line, then test EOF.
    for (unsigned int guard = 0; guard < 4096; ++guard)
    {
        const char* line = TuneGroups_GameTokenizerRead("TuneGroups");
        if (line)
        {
            std::string value(line);
            // The game text reader returns one complete logical line, not
            // whitespace-delimited tokens. Ignore blank/comment-only lines.
            const std::size_t first = value.find_first_not_of(" \t\r\n\f\v");
            if (first != std::string::npos)
            {
                const std::size_t last = value.find_last_not_of(" \t\r\n\f\v");
                value = value.substr(first, last - first + 1);
                lines.emplace_back(std::move(value));
            }
        }

        if (TuneGroups_GameTokenizerEOF("TuneGroups"))
            break;
    }

    TuneGroups_GameTokenizerClose();
    return !lines.empty();
}

static bool TuneGroups_ParseInteger(const std::string& text, int& value)
{
    if (text.empty())
        return false;

    char* end = nullptr;
    const long parsed = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0' ||
        parsed < (std::numeric_limits<int>::min)() ||
        parsed > (std::numeric_limits<int>::max)())
        return false;

    value = static_cast<int>(parsed);
    return true;
}

static bool TuneGroups_ParseVectorLine(const std::string& source, float values[3])
{
    if (!values)
        return false;

    std::string line = source;
    const std::size_t first = line.find_first_not_of(" \t\r\n\f\v");
    if (first == std::string::npos)
        return false;
    const std::size_t last = line.find_last_not_of(" \t\r\n\f\v");
    line = line.substr(first, last - first + 1);

    // The file format stores a plain whitespace-separated triple: x y z.
    // Parentheses are deliberately not accepted; each vector is exactly one
    // logical line with three finite float values and no trailing tokens.
    // Parse exactly three whitespace-separated finite floats. Avoid iostream
    // headers here: this header is included after Windows headers, where the
    // Win32 min/max macros can break standard stream headers on some toolsets.
    const char* cursor = line.c_str();
    float parsed[3] = {};
    for (int i = 0; i < 3; ++i)
    {
        while (*cursor && std::isspace(static_cast<unsigned char>(*cursor)))
            ++cursor;
        if (!*cursor)
            return false;

        char* end = nullptr;
        parsed[i] = std::strtof(cursor, &end);
        if (end == cursor || !std::isfinite(parsed[i]))
            return false;
        cursor = end;

        if (i < 2 && !std::isspace(static_cast<unsigned char>(*cursor)))
            return false;
    }

    while (*cursor && std::isspace(static_cast<unsigned char>(*cursor)))
        ++cursor;
    if (*cursor != '\0')
        return false;

    values[0] = parsed[0];
    values[1] = parsed[1];
    values[2] = parsed[2];
    return true;
}

// The native camera has one explicit roll parameter. Accept the new scalar
// form and the previous three-value form for existing .grp files; for a
// legacy triple only its Z component is meaningful (X/Y were never consumed
// by the native camera pipeline).
static bool TuneGroups_ParseCameraRollLine(const std::string& source, float& rollDegrees)
{
    std::string line = source;
    const std::size_t first = line.find_first_not_of(" \t\r\n\f\v");
    if (first == std::string::npos)
        return false;
    const std::size_t last = line.find_last_not_of(" \t\r\n\f\v");
    line = line.substr(first, last - first + 1);

    const char* cursor = line.c_str();
    float parsed[3] = {};
    int count = 0;
    while (true)
    {
        while (*cursor && std::isspace(static_cast<unsigned char>(*cursor)))
            ++cursor;
        if (!*cursor)
            break;
        if (count >= 3)
            return false;

        char* end = nullptr;
        parsed[count] = std::strtof(cursor, &end);
        if (end == cursor || !std::isfinite(parsed[count]))
            return false;
        cursor = end;
        ++count;
        if (*cursor && !std::isspace(static_cast<unsigned char>(*cursor)))
            return false;
    }

    if (count == 1)
        rollDegrees = parsed[0];
    else if (count == 3)
        rollDegrees = parsed[2];
    else
        return false;
    return true;
}

static bool TuneGroups_EqualsNoCase(const char* left, const char* right);

static bool TuneGroups_IsSafeCarFolderName(const std::string& id)
{
    // Car directory names are not group IDs: vanilla names such as
    // "wheels" or "performance" must not be rejected here. This validator
    // only blocks path traversal and characters that cannot safely appear
    // in the single directory component used by the VFS.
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

static bool TuneGroups_IsSafeGroupId(const std::string& id)
{
    if (id.empty() || id.size() > 47 || id == "." || id == "..")
        return false;

    // IDs are also used as page IDs and as the ArticleType token in xshop.lst.
    // Keep them filename-safe and prevent path traversal or token injection.
    for (unsigned char ch : id)
    {
        if (!((ch >= 'a' && ch <= 'z') ||
              (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'))
            return false;
    }

    static const char* reserved[] =
    {
        "toplevel", "tungrp", "performance", "crashpower", "armor",
        "suspension", "fbumper", "rbumper", "sidekit", "hood",
        "rearwing", "paint", "wheels", "wheels_defaults", "wheels_sports",
        "wheels_supersports", "wheels_offroad", "weapons"
    };
    for (const char* value : reserved)
    {
        if (TuneGroups_EqualsNoCase(id.c_str(), value))
            return false;
    }
    return true;
}

static bool TuneGroups_EqualsNoCase(const char* left, const char* right)
{
    if (!left || !right)
        return false;
    while (*left && *right)
    {
        const unsigned char a = static_cast<unsigned char>(*left++);
        const unsigned char b = static_cast<unsigned char>(*right++);
        if (std::tolower(a) != std::tolower(b))
            return false;
    }
    return *left == '\0' && *right == '\0';
}

static bool TuneGroups_ParseDefinitionFile(
    const std::string& filename,
    TuneGroupDefinition& definition)
{
    const std::size_t extension = filename.find_last_of('.');
    if (extension == std::string::npos ||
        !TuneGroups_EqualsNoCase(filename.c_str() + extension, ".grp"))
        return false;

    definition = TuneGroupDefinition{};
    definition.id = filename.substr(0, extension);
    if (!TuneGroups_IsSafeGroupId(definition.id))
        return false;

    std::vector<std::string> lines;
    if (!TuneGroups_ReadGameFileLines(filename.c_str(), lines))
        return false;

    // The game's sub_678880 (used by ReadTextLine) returns an entire line.
    // The current .grp schema is eight logical lines: name, index, two
    // booleans, camera position, look-at point, native roll, and FOV. Invalid
    // numeric FOV values use the native 64-degree fallback without dropping the
    // group. The
    // optional ninth line is a whitespace-separated list of conflicting group
    // IDs. The relation is symmetric: each side removes the other on install.
    // Seven-line BuildFix22-30 files remain accepted with the default 35-degree
    // FOV; six-line legacy files remain accepted with zero roll and 35-degree FOV.
    if (lines.empty())
        return false;

    std::size_t field = 1;
    definition.displayName = lines[0];

    // Support quoted display names while retaining the literal spaces.
    if (definition.displayName.size() >= 2 &&
        definition.displayName.front() == '"' &&
        definition.displayName.back() == '"')
    {
        definition.displayName = definition.displayName.substr(
            1, definition.displayName.size() - 2);
    }

    // Also accept the two-line localization form ($ID on one line, key on
    // the next), as well as the normal single-line "$ID key" form.
    if (definition.displayName == "$ID")
    {
        if (lines.size() < 7 || lines[1].empty())
            return false;
        definition.displayName += " ";
        definition.displayName += lines[1];
        field = 2;
    }
    if (definition.displayName.empty())
        return false;

    const bool hasDependencies = lines.size() == field + 8;
    const bool hasExplicitFov = lines.size() == field + 7 || hasDependencies;
    const bool hasExplicitRotation = lines.size() == field + 6;
    const bool hasLegacyPositionAndLookAt = lines.size() == field + 5;
    if (!hasExplicitFov && !hasExplicitRotation && !hasLegacyPositionAndLookAt)
        return false;

    int parsedIndex = -1;
    int parsedPreview = 0;
    int parsedCustomCamera = 0;
    if (!TuneGroups_ParseInteger(lines[field], parsedIndex) ||
        !TuneGroups_ParseInteger(lines[field + 1], parsedPreview) ||
        !TuneGroups_ParseInteger(lines[field + 2], parsedCustomCamera))
        return false;

    // listIndex is only the insertion point; multiple groups may share it.
    // The unique ArticleType slot is allocated after all definitions are loaded.
    if (parsedIndex < 0 || parsedIndex >= 11 ||
        (parsedPreview != 0 && parsedPreview != 1) ||
        (parsedCustomCamera != 0 && parsedCustomCamera != 1))
        return false;

    definition.listIndex = parsedIndex;
    definition.articleType = 0;
    definition.usePreview = parsedPreview != 0;
    definition.useCustomCamera = parsedCustomCamera != 0;

    if (!TuneGroups_ParseVectorLine(lines[field + 3], definition.cameraPosition) ||
        !TuneGroups_ParseVectorLine(lines[field + 4], definition.cameraLookAt))
        return false;

    // The camera direction (pitch/yaw) is native-derived from these points.
    // Only the native roll parameter is configurable. A single float is the
    // canonical format; old three-float lines remain accepted and map Z to roll.
    if ((hasExplicitRotation || hasExplicitFov) &&
        !TuneGroups_ParseCameraRollLine(lines[field + 5], definition.cameraRollDegrees))
        return false;

    // FOV is the next logical line after the native camera roll/tilt setting.
    // Older seven-line .grp files keep the native general-tuning default (35 deg).
    if (hasExplicitFov &&
        !TuneGroups_ParseCameraFovLine(lines[field + 6], definition.cameraFovDegrees))
        return false;

    if (hasDependencies &&
        !TuneGroupsDependencyPolicy::ParseGroupIdListLine(
            lines[field + 7], definition.removeGroupIdsBeforeInstall))
        return false;

    return true;
}

static void TuneGroups_LoadDefinitions()
{
    if (g_tuneGroupsLoaded || g_tuneGroupsLoadInProgress)
        return;
    if (!*reinterpret_cast<void**>(0x7E5FF0))
    {
        return;
    }

    g_tuneGroupsLoadInProgress = true;
    g_tuneGroupDefinitions.clear();

    std::vector<std::string> definitionFiles;
    bool groupDirectoryEnumerated = false;
    const bool trkdataSet = TuneGroups_SetGameDirectory("TRKDATA");
    if (trkdataSet)
    {
        // Keep the trailing slash: native sub_69696C recognizes directory
        // paths ending in '/' or '\\' and goes straight to the wildcard
        // search ("tungrp/*.*"). Without it, the game first issues an exact
        // FindFirstFileA("tungrp") probe. ModLoader's existing overlay merge
        // handles the wildcard search across the base game and all enabled mods.
        void* directory = NumPlate_GameOpenDirectory("tungrp/");
        if (directory)
        {
            groupDirectoryEnumerated = true;
            void* entry = nullptr;
            while ((entry = NumPlate_GameNextDirectoryEntry(directory)) != nullptr)
            {
                const BYTE* record = static_cast<const BYTE*>(entry);
                const BYTE attributes = record[0x15];
                const char* name = reinterpret_cast<const char*>(record + 0x1E);
                if (!name || !name[0] || (attributes & 0x10) != 0)
                    continue;
                const std::string filename(name);
                const std::size_t dot = filename.find_last_of('.');
                if (dot != std::string::npos && TuneGroups_EqualsNoCase(filename.c_str() + dot, ".grp"))
                    definitionFiles.push_back(filename);
            }
            NumPlate_GameCloseDirectory(directory);
        }
    }

    // A missing directory handle can mean that the folder is absent or that
    // the wildcard search currently has no entries. Keep the load retryable
    // instead of permanently caching an empty definition set.
    if (!groupDirectoryEnumerated)
    {
        TuneGroups_SetGameDirectory("TRKDATA/WHEELS");
        g_tuneGroupsLoadInProgress = false;
        return;
    }

    std::sort(definitionFiles.begin(), definitionFiles.end(),
        [](const std::string& left, const std::string& right)
        {
            const std::size_t length = (std::min)(left.size(), right.size());
            for (std::size_t i = 0; i < length; ++i)
            {
                const unsigned char a = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(left[i])));
                const unsigned char b = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(right[i])));
                if (a != b)
                    return a < b;
            }
            return left.size() < right.size();
        });

    const bool groupDirectorySet = TuneGroups_SetGameDirectory("TRKDATA/TUNGRP");
    if (!groupDirectorySet)
    {
        TuneGroups_SetGameDirectory("TRKDATA/WHEELS");
        g_tuneGroupDefinitions.clear();
        g_tuneGroupsLoadInProgress = false;
        return;
    }

    {
        for (const std::string& filename : definitionFiles)
        {
            TuneGroupDefinition definition;
            if (!TuneGroups_ParseDefinitionFile(filename, definition))
                continue;
            const bool duplicateId = std::any_of(
                g_tuneGroupDefinitions.begin(), g_tuneGroupDefinitions.end(),
                [&definition](const TuneGroupDefinition& current)
                {
                    return TuneGroups_EqualsNoCase(current.id.c_str(), definition.id.c_str());
                });
            if (duplicateId || g_tuneGroupDefinitions.size() >= TuneGroupsRootSequence::kMaximumCustomGroups)
                continue;

            g_tuneGroupDefinitions.push_back(std::move(definition));
        }
    }

    std::sort(g_tuneGroupDefinitions.begin(), g_tuneGroupDefinitions.end(),
        [](const TuneGroupDefinition& left, const TuneGroupDefinition& right)
        {
            if (left.listIndex != right.listIndex)
                return left.listIndex < right.listIndex;
            const std::size_t length = (std::min)(left.id.size(), right.id.size());
            for (std::size_t i = 0; i < length; ++i)
            {
                const unsigned char a = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(left.id[i])));
                const unsigned char b = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(right.id[i])));
                if (a != b)
                    return a < b;
            }
            return left.id.size() < right.id.size();
        });

    // ArticleType is an identity for the native ArticleManager, not a root-list
    // position. Allocate one distinct custom slot per accepted group after the
    // deterministic sort; duplicate listIndex values therefore remain valid.
    for (std::size_t i = 0; i < g_tuneGroupDefinitions.size(); ++i)
        g_tuneGroupDefinitions[i].articleType = static_cast<BYTE>(0x10 + i);

    // sub_690670 has switched the VFS to TRKDATA/WHEELS at this point.
    // Restore that exact directory before returning to the original loader.
    TuneGroups_SetGameDirectory("TRKDATA/WHEELS");
    g_tuneGroupsLoaded = true;
    g_tuneGroupsLoadInProgress = false;
}

static const TuneGroupDefinition* TuneGroups_FindById(const char* id)
{
    if (!id || !id[0])
        return nullptr;

    for (const TuneGroupDefinition& group : g_tuneGroupDefinitions)
    {
        if (TuneGroups_EqualsNoCase(group.id.c_str(), id))
            return &group;
    }
    return nullptr;
}

// Resolve an ArticleManager record from the game String passed to sub_52DA90
// in EAX. The Hex-Rays prototype labels this routine __fastcall, but the
// original machine code at 0x52DA98 explicitly copies EAX into ESI (the
// article-name string), so EAX is the actual first argument register here.
// This mirrors the original lookup in sub_533430:
//   Article = sub_692760(*(__int16**)(dword_7EA2CC + 8), artname)
// and the native code reads Article+0x84 as its ArticleType.
// Using the selected article's actual type is more reliable than consulting
// Garage.PageName: the GUI can rebuild or retain that page string while the
// native preview callback is already operating on a concrete Article.
static DWORD TuneGroups_FindArticleRecordForPreview(void* articleNameGameString)
{
    if (!articleNameGameString)
        return 0;

    DWORD articleRecord = 0;
    __asm
    {
        mov eax, dword ptr ds:[07EA2CCh]
        test eax, eax
        jz no_article_manager
        mov eax, dword ptr [eax + 8]
        test eax, eax
        jz no_article_manager
        mov edx, articleNameGameString
        mov ecx, 0692760h
        call ecx
        mov articleRecord, eax
        jmp article_lookup_done

    no_article_manager:
        xor eax, eax
        mov articleRecord, eax

    article_lookup_done:
    }
    return articleRecord;
}

static const TuneGroupDefinition* TuneGroups_FindByArticleType(BYTE articleType)
{
    if (articleType < 0x10 || articleType == 0xFF)
        return nullptr;

    for (const TuneGroupDefinition& group : g_tuneGroupDefinitions)
    {
        if (group.articleType == articleType)
            return &group;
    }
    return nullptr;
}

static bool TuneGroups_IsDependencyArticleType(
    const std::vector<BYTE>& dependencyTypes, BYTE articleType)
{
    return TuneGroupsDependencyPolicy::ContainsArticleType(
        dependencyTypes, articleType) ? true : false;
}

static void TuneGroups_ResolveDependencyArticleTypes(
    BYTE selectedArticleType,
    const TuneGroupDefinition* selectedGroup,
    std::vector<BYTE>& articleTypes)
{
    std::vector<std::string> customGroupIds;
    std::vector<unsigned char> customArticleTypes;
    std::vector<std::vector<std::string>> customGroupDependencies;
    customGroupIds.reserve(g_tuneGroupDefinitions.size());
    customArticleTypes.reserve(g_tuneGroupDefinitions.size());
    customGroupDependencies.reserve(g_tuneGroupDefinitions.size());

    for (const TuneGroupDefinition& customGroup : g_tuneGroupDefinitions)
    {
        customGroupIds.push_back(customGroup.id);
        customArticleTypes.push_back(customGroup.articleType);
        customGroupDependencies.push_back(customGroup.removeGroupIdsBeforeInstall);
    }

    std::string selectedGroupId;
    TuneGroupsDependencyPolicy::ResolveGroupId(
        selectedArticleType, customGroupIds, customArticleTypes, selectedGroupId);

    const std::vector<std::string>* selectedGroupDependencies = selectedGroup
        ? &selectedGroup->removeGroupIdsBeforeInstall : nullptr;

    TuneGroupsDependencyPolicy::ResolveInstallConflictArticleTypes(
        selectedGroupId, selectedGroupDependencies,
        customGroupIds, customArticleTypes, customGroupDependencies,
        articleTypes);
}

// Call the game's own stock-removal routine for one installed article.
// Native garage code calls sub_5D7F30(PartsShop, articleName, 0, carName)
// when the player selects the stock row. That routine updates the PartsShop
// configuration using the article's real ArticleType and compatibility key;
// it also performs the native CurrTunings membership check. Calling it is
// materially different from editing the per-car CurrTunings string: the latter
// is only a snapshot and is overwritten by sub_5D6630 during preview rebuild.
static DWORD TuneGroups_GetActivePartsShopCarRecord(
    DWORD partsShop, void* carNameGameString)
{
    if (!partsShop || !carNameGameString)
        return 0;

    DWORD partsShopCarRecord = 0;
    __asm
    {
        push ebx
        push ebp
        push edi
        mov eax, partsShop
        mov edx, carNameGameString
        // EBP is the compiler's frame pointer here. Never use it as the
        // indirect-call register: the next local write is [EBP-4].
        mov edi, 05D8670h
        call edi
        mov partsShopCarRecord, eax
        pop edi
        pop ebp
        pop ebx
    }
    return partsShopCarRecord;
}

static DWORD TuneGroups_RemoveInstalledArticleNative(
    DWORD partsShop, void* installedArticleName, void* carNameGameString)
{
    if (!partsShop || !installedArticleName || !carNameGameString)
        return 0;

    DWORD result = 0;
    __asm
    {
        push ebx
        push ebp
        push edi
        mov eax, partsShop
        mov edx, installedArticleName
        xor ecx, ecx                 // native sub_5D7F30 a3 = 0
        mov ebx, carNameGameString   // native a4: exact PartsShop record car key
        // Preserve EBP as the compiler frame pointer for [EBP-4] below.
        mov edi, 05D7F30h
        call edi
        mov result, eax
        pop edi
        pop ebp
        pop ebx
    }
    return result;
}

// Remove installed conflicting groups from the actual PartsShop configuration
// using the same native stock-removal path the game uses for a user-selected
// __stock__ row. The active per-car CurrTunings GameString is used only to
// discover which real article IDs are installed; it is never rewritten
// directly. For each dependent ArticleType, one installed article ID is
// sufficient: sub_5D7F30 removes the matching group entry using native
// compatibility rules and updates the PartsShop configuration.
static DWORD TuneGroups_AddInstalledArticleNative(
    DWORD partsShop, void* articleName, void* carNameGameString)
{
    if (!partsShop || !articleName || !carNameGameString)
        return 0;

    DWORD result = 0;
    __asm
    {
        push ebx
        push ebp
        push edi
        mov eax, partsShop
        mov edx, articleName
        xor ecx, ecx                 // native sub_5D7A50 a3 = 0
        mov ebx, carNameGameString   // native a4: exact PartsShop record car key
        mov edi, 05D7A50h
        call edi
        mov result, eax
        pop edi
        pop ebp
        pop ebx
    }
    return result;
}

// sub_5D6630 copies the authoritative PartsShop car record into the player's
// garage mirror. Refresh it after temporary dependency removal and before the
// native preview snapshot, or the rollback compares against stale CurrTunings.
static void TuneGroups_SyncPreviewCarMirror(DWORD partsShopCarRecord, int carIndex)
{
    if (!partsShopCarRecord || carIndex < 0 || carIndex > 31)
        return;

    const DWORD carMirror = 0x78ED18u + static_cast<DWORD>(carIndex) * 0x70u;
    __asm
    {
        push ebx
        push ebp
        push edi
        mov eax, carMirror
        mov edx, partsShopCarRecord
        mov edi, 05D6630h
        call edi
        pop edi
        pop ebp
        pop ebx
    }
}

static std::vector<std::string> g_tuneGroupsPreviewRemovedArticles;
static std::string g_tuneGroupsPreviewCarName;
static int g_tuneGroupsPreviewCarIndex = -1;
static bool g_tuneGroupsPreviewDependencyRestorePending = false;

static void TuneGroups_ClearPreviewDependencyBackup()
{
    g_tuneGroupsPreviewRemovedArticles.clear();
    g_tuneGroupsPreviewCarName.clear();
    g_tuneGroupsPreviewCarIndex = -1;
    g_tuneGroupsPreviewDependencyRestorePending = false;
}

static int TuneGroups_RemoveDependencyArticlesBeforeApply(
    void* selectedArticleName, bool captureForPreview = false)
{
    if (!selectedArticleName || !g_tuneGroupsLoaded)
        return 0;

    const DWORD selectedArticle =
        TuneGroups_FindArticleRecordForPreview(selectedArticleName);
    if (!selectedArticle)
        return 0;

    const BYTE selectedArticleType =
        *reinterpret_cast<const BYTE*>(selectedArticle + 0x84);
    const TuneGroupDefinition* selectedGroup =
        TuneGroups_FindByArticleType(selectedArticleType);

    // Resolve both directions of every .grp incompatibility declaration.
    // A selected native category such as fbumper may have no own .grp file;
    // its reverse conflicts are derived from custom groups that list it.
    std::vector<BYTE> dependencyTypes;
    TuneGroups_ResolveDependencyArticleTypes(
        selectedArticleType, selectedGroup, dependencyTypes);
    if (dependencyTypes.empty())
        return 0;

    const int currentCar = static_cast<short>(
        injector::ReadMemory<WORD>(0x78ED16));
    const int carCount = static_cast<short>(
        injector::ReadMemory<WORD>(0x78ED14));
    if (currentCar < 0 || currentCar > 31 ||
        carCount <= 0 || currentCar >= carCount)
    {
        return 0;
    }

    const DWORD carData = 0x78ED18 + static_cast<DWORD>(currentCar) * 0x70;
    void* const carNameGameString = reinterpret_cast<void*>(carData + 0x04);

    const DWORD playerContext = injector::ReadMemory<DWORD>(0x7EA2CC);
    if (!playerContext)
        return 0;
    const DWORD partsShop = injector::ReadMemory<DWORD>(playerContext);
    if (!partsShop)
        return 0;

    // Native sub_5D8670 resolves a PartsShop car-record view, not a
    // GameString. Its return value is the record base used by sub_5D6630.
    // Native sub_5D6630 copies the car key from [record+0x04] and CurrTunings
    // from [record+0x14] into the player's 0x70-byte car mirror. The returned
    // pointer is therefore the start of the per-car record view, not a string.
    const DWORD activePartsShopCarRecord =
        TuneGroups_GetActivePartsShopCarRecord(partsShop, carNameGameString);
    if (!activePartsShopCarRecord ||
        activePartsShopCarRecord > 0xFFFFFFE8u)
    {
        return 0;
    }

    // Use both fields from the exact record returned by sub_5D8670:
    // +0x04 is the car-key GameString and +0x14 is CurrTunings.
    void* const activePartsShopCarNameGameString =
        reinterpret_cast<void*>(activePartsShopCarRecord + 0x04);
    void* const currentTuningsGameString =
        reinterpret_cast<void*>(activePartsShopCarRecord + 0x14);
    const char* currentTunings =
        TuneGroups_GameStringCStr(currentTuningsGameString);
    if (!currentTunings || !currentTunings[0])
        return 0;

    if (captureForPreview)
    {
        const char* carName =
            TuneGroups_GameStringCStr(activePartsShopCarNameGameString);
        if (!carName || !carName[0])
            return 0;
        g_tuneGroupsPreviewCarName = carName;
        g_tuneGroupsPreviewCarIndex = currentCar;
        g_tuneGroupsPreviewRemovedArticles.clear();
    }

    // Keep a stable copy because the native calls update this PartsShop record.
    // This is the active per-car CurrTunings set that sub_5D7F30 itself checks.
    const std::string installedTunings(currentTunings);
    std::vector<BYTE> processedTypes;
    int removedGroupCount = 0;

    const char* cursor = installedTunings.c_str();
    while (*cursor)
    {
        while (*cursor && std::isspace(static_cast<unsigned char>(*cursor)))
            ++cursor;
        if (!*cursor)
            break;

        const char* tokenStart = cursor;
        while (*cursor && !std::isspace(static_cast<unsigned char>(*cursor)))
            ++cursor;
        const std::string articleId(
            tokenStart, static_cast<std::size_t>(cursor - tokenStart));

        alignas(4) BYTE articleNameGameString[0x40] = {};
        NumPlate_GameStringInit(articleNameGameString, articleId.c_str());
        const DWORD articleRecord =
            TuneGroups_FindArticleRecordForPreview(articleNameGameString);

        if (articleRecord)
        {
            const BYTE installedArticleType =
                *reinterpret_cast<const BYTE*>(articleRecord + 0x84);
            const bool isDependency = TuneGroups_IsDependencyArticleType(
                dependencyTypes, installedArticleType);
            const bool alreadyProcessed = TuneGroups_IsDependencyArticleType(
                processedTypes, installedArticleType);

            if (isDependency && !alreadyProcessed)
            {
                // Native sub_5D7F30 expects the exact installed article ID,
                // not a group sentinel or a concatenated CurrTunings string.
                TuneGroups_RemoveInstalledArticleNative(
                    partsShop, articleNameGameString,
                    activePartsShopCarNameGameString);
                if (captureForPreview)
                    g_tuneGroupsPreviewRemovedArticles.push_back(articleId);
                processedTypes.push_back(installedArticleType);
                ++removedGroupCount;
            }
        }

        NumPlate_GameStringDestroy(articleNameGameString);
    }

    if (captureForPreview && !g_tuneGroupsPreviewRemovedArticles.empty())
    {
        // sub_52DA90 / the Career Shop inline preview snapshots the player's
        // mirror, not the PartsShop record directly. Make both identical first.
        TuneGroups_SyncPreviewCarMirror(
            activePartsShopCarRecord, g_tuneGroupsPreviewCarIndex);
        g_tuneGroupsPreviewDependencyRestorePending = true;
    }

    return removedGroupCount;
}

static void TuneGroups_PreparePreviewDependencies(void* selectedArticleName)
{
    if (!selectedArticleName || !g_tuneGroupsLoaded ||
        g_tuneGroupsPreviewDependencyRestorePending)
    {
        return;
    }

    TuneGroups_ClearPreviewDependencyBackup();
    TuneGroups_RemoveDependencyArticlesBeforeApply(selectedArticleName, true);
}

// The native cancel routine has already removed the temporary preview article
// when this callback runs. Re-add exactly the groups removed for this preview.
static void TuneGroups_RestorePreviewDependencies()
{
    if (!g_tuneGroupsPreviewDependencyRestorePending)
        return;

    const DWORD playerContext = injector::ReadMemory<DWORD>(0x7EA2CC);
    const DWORD partsShop = playerContext
        ? injector::ReadMemory<DWORD>(playerContext) : 0;
    if (!partsShop || g_tuneGroupsPreviewCarName.empty() ||
        g_tuneGroupsPreviewCarIndex < 0 || g_tuneGroupsPreviewCarIndex > 31)
    {
        TuneGroups_ClearPreviewDependencyBackup();
        return;
    }

    alignas(4) BYTE carNameGameString[0x40] = {};
    NumPlate_GameStringInit(
        carNameGameString, g_tuneGroupsPreviewCarName.c_str());
    const DWORD carRecord = TuneGroups_GetActivePartsShopCarRecord(
        partsShop, carNameGameString);
    if (carRecord)
    {
        for (const std::string& articleId : g_tuneGroupsPreviewRemovedArticles)
        {
            alignas(4) BYTE articleNameGameString[0x40] = {};
            NumPlate_GameStringInit(articleNameGameString, articleId.c_str());
            TuneGroups_AddInstalledArticleNative(
                partsShop, articleNameGameString, carNameGameString);
            NumPlate_GameStringDestroy(articleNameGameString);
        }

        const DWORD refreshedCarRecord = TuneGroups_GetActivePartsShopCarRecord(
            partsShop, carNameGameString);
        if (refreshedCarRecord)
        {
            TuneGroups_SyncPreviewCarMirror(
                refreshedCarRecord, g_tuneGroupsPreviewCarIndex);
        }
    }

    NumPlate_GameStringDestroy(carNameGameString);
    TuneGroups_ClearPreviewDependencyBackup();
}

// A preview followed by purchase commits the temporary conflict removals. If
// preview was disabled, remove the conflicting groups immediately before the
// native install call.
static void TuneGroups_HandleConfirmedInstall(void* selectedArticleName)
{
    if (g_tuneGroupsPreviewDependencyRestorePending)
    {
        TuneGroups_ClearPreviewDependencyBackup();
        return;
    }

    TuneGroups_RemoveDependencyArticlesBeforeApply(selectedArticleName);
}

// Apply the .grp preview policy to the exact article being previewed. The
// native sub_52DA90 argument a1 is the article-name GameString in EAX.
// Garage.ShopPreview.Active (0x7961C0) remains untouched and fully native.
static bool TuneGroups_PreviewAllowedForArticle(void* articleNameGameString)
{
    const DWORD articleRecord =
        TuneGroups_FindArticleRecordForPreview(articleNameGameString);
    const BYTE articleType = articleRecord
        ? *reinterpret_cast<const BYTE*>(articleRecord + 0x84) : 0;
    const TuneGroupDefinition* group = TuneGroups_FindByArticleType(articleType);

    if (!group)
    {
        return true;
    }

    return group->usePreview;
}

static int TuneGroups_ResolveArticleType(void* gameString)
{
    if (!gameString || !g_tuneGroupsLoaded)
        return 0;

    const char* id = TuneGroups_GameStringCStr(gameString);
    if (!id)
        return 0;

    const TuneGroupDefinition* group = TuneGroups_FindById(id);
    return group ? static_cast<int>(group->articleType) : 0;
}

// Resolve xshop.lst through the same native wildcard enumeration used for
// group definitions. This consumes the directory entries returned by the
// game's VFS, including the merged result produced by ModLoader, instead of
// starting a second path-resolution operation for the individual file.
static bool TuneGroups_GameDirectoryContainsFile(const char* filename)
{
    if (!filename || !filename[0])
        return false;
    // The trailing slash is significant: sub_69696C skips the exact-name
    // probe and builds "./*.*". ModLoader's wildcard path merges entries
    // from the base game and enabled mods.
    void* directory = NumPlate_GameOpenDirectory("./");
    if (!directory)
    {
        return false;
    }

    bool found = false;
    void* entry = nullptr;
    while ((entry = NumPlate_GameNextDirectoryEntry(directory)) != nullptr)
    {
        const BYTE* record = static_cast<const BYTE*>(entry);
        if ((record[0x15] & 0x10) != 0)
            continue;

        const char* name = reinterpret_cast<const char*>(record + 0x1E);
        if (name && TuneGroups_EqualsNoCase(name, filename))
        {
            found = true;
            break;
        }
    }

    NumPlate_GameCloseDirectory(directory);
    return found;
}

static int TuneGroups_CountFileArticles(const char* filename)
{
    // The caller has already confirmed the file through the merged VFS
    // directory listing. Keep this function focused on counting the native
    // Next: records rather than repeating a separate path lookup.
    if (!filename)
        return 0;

    alignas(4) BYTE gameFilename[0x40] = {};
    alignas(4) BYTE gameMode[0x20] = {};
    NumPlate_GameStringInit(gameFilename, filename);
    NumPlate_GameStringInit(gameMode, "r");
    TuneGroups_GameTokenizerOpen(gameFilename, gameMode);
    NumPlate_GameStringDestroy(gameMode);
    NumPlate_GameStringDestroy(gameFilename);

    int count = 0;
    for (unsigned int guard = 0; guard < 65536; ++guard)
    {
        const char* token = TuneGroups_GameTokenizerRead("Next:");
        if (token && std::strcmp(token, "Next:") == 0 && count < 32767)
            ++count;
        if (TuneGroups_GameTokenizerEOF("Next:"))
            break;
    }

    TuneGroups_GameTokenizerClose();
    return count;
}

static int TuneGroups_CountXShopArticles()
{
    if (!g_tuneGroupsLoaded || g_tuneGroupDefinitions.empty())
    {
        return 0;
    }

    // The directory enumeration handle belongs to the active VFS directory.
    // Never change the VFS directory while FindNextFile-style enumeration is
    // in progress: collect car names first, close the handle, then inspect the
    // individual xshop.lst files in separate directory contexts.
    if (!TuneGroups_SetGameDirectory("TRKDATA/CARS"))
    {
        return 0;
    }

    void* directory = NumPlate_GameOpenDirectory("../cars/");
    if (!directory)
    {
        TuneGroups_SetGameDirectory("TRKDATA/WHEELS");
        return 0;
    }

    std::vector<std::string> carDirectories;
    void* entry = nullptr;
    while ((entry = NumPlate_GameNextDirectoryEntry(directory)) != nullptr)
    {
        const BYTE* record = static_cast<const BYTE*>(entry);
        if ((record[0x15] & 0x10) == 0)
            continue;

        const char* name = reinterpret_cast<const char*>(record + 0x1E);
        if (!name || !name[0] || std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0)
            continue;

        const std::string carId(name);
        if (!TuneGroups_IsSafeCarFolderName(carId))
            continue;
        carDirectories.push_back(carId);
    }
    NumPlate_GameCloseDirectory(directory);

    int total = 0;
    for (const std::string& carId : carDirectories)
    {
        std::string carDirectory = "TRKDATA/CARS/";
        carDirectory += carId;
        if (!TuneGroups_SetGameDirectory(carDirectory.c_str()))
        {
            continue;
        }

        // sub_68F860's real ArticleManager constructor processes a car only
        // when both native shop.lst and carinfo.cca are present. Mirror that
        // predicate so this capacity pass matches the later parser pass.
        const bool missingShop = TuneGroups_GameFileMissing("shop.lst") != 0;
        const bool missingCarInfo = TuneGroups_GameFileMissing("carinfo.cca") != 0;
        if (missingShop || missingCarInfo)
        {
            continue;
        }

        // xshop.lst may exist only in a ModLoader overlay. Detect it via the
        // same merged wildcard path that exposes mod-provided .grp files.
        if (!TuneGroups_GameDirectoryContainsFile("xshop.lst"))
            continue;

        const int carArticles = TuneGroups_CountFileArticles("xshop.lst");
        total += carArticles;
        if (total >= 30000)
        {
            total = 30000;
            break;
        }
    }

    // The original sub_68F860 count pass ends in TRKDATA/WHEELS before it
    // calculates the final ArticleManager allocation size.
    TuneGroups_SetGameDirectory("TRKDATA/WHEELS");
    return total;
}

static void TuneGroups_AddXShopCapacity(short* articleCount)
{
    if (!articleCount)
    {
        return;
    }

    TuneGroups_LoadDefinitions();
    if (!g_tuneGroupsLoaded || g_tuneGroupDefinitions.empty())
    {
        return;
    }

    const int extraArticles = TuneGroups_CountXShopArticles();
    const int newCount = static_cast<int>(*articleCount) + extraArticles;
    *articleCount = static_cast<short>((std::min)(newCount, 32767));
}

static void TuneGroups_ParseXShopForCurrentCarFrame(
    DWORD articleManager, void* parserContextGameString, short* articleCount)
{
    if (!g_tuneGroupsLoaded || g_tuneGroupDefinitions.empty() ||
        !articleManager || !parserContextGameString || !articleCount)
    {
        return;
    }

    // The real callsite is inside sub_68F860's second (ArticleManager parse)
    // pass. Immediately before 0x6903F5 the game has switched the VFS to
    // TRKDATA/CARS/<car-id>. Keep that exact directory active, and reuse the
    // original parser's manager, parent GameString and insertion-count pointer.
    // Use the merged wildcard listing used by the capacity pass so the count
    // and parse passes agree on whether this car has xshop.lst.
    if (!TuneGroups_GameDirectoryContainsFile("xshop.lst"))
    {
        return;
    }

    NumPlate_GameStringInit(g_tuneXShopGameString, "xshop.lst");

    __asm
    {
        push esi
        push edi
        push dword ptr [g_tuneGroupsPerCarA5] // match the original car shop parser mode
        mov eax, articleManager  // same ArticleManager as shop.lst
        mov edx, offset g_tuneXShopGameString
        mov ecx, parserContextGameString // exact original ECX parser context
        mov ebx, articleCount   // same shared insertion-count pointer
        mov esi, 0691390h       // indirect CALL is required by MSVC x86 asm
        call esi                // native ret 4 consumes the saved parser-mode arg
        pop edi
        pop esi
    }

    NumPlate_GameStringDestroy(g_tuneXShopGameString);
}

// The first ArticleManager pass in sub_68F860 finishes counting native
// records, then loads the signed 16-bit count from [ECX] into BX. At 0x68FB40
// EAX is about to receive the ArticleManager pointer from [ESP+0x2B8], and BX
// is the allocation count consumed by the following MOVSX / allocator code.
// Add xshop records to the saved EBX value (pushad slot +0x10), so the original
// allocation logic stores and allocates the expanded count without changing
// any other part of the native function.
static __declspec(naked) void a_TuneGroups_CountXShopHook()
{
    __asm
    {
        pushfd
        pushad
        lea eax, [esp + 10h]       // address of saved EBX; its low WORD is BX
        push eax
        call TuneGroups_AddXShopCapacity
        add esp, 4
        popad                      // restores BX with the expanded count
        popfd

        // Replay the complete original 7-byte instruction at 0x68FB40.
        mov eax, dword ptr [esp + 2B8h]
        push 068FB47h
        retn
    }
}

// 0x6903F5 is the per-car shop.lst parser CALL inside the real ArticleManager
// constructor sub_68F860. The VFS switch to TRKDATA/CARS/<car-id> occurs at
// 0x6903AB. At this JMP-hook entry the native arguments are EAX=manager,
// EDX=shop.lst GameString, ECX=the exact third-argument GameString context,
// EBX=shared insertion-count pointer; [ESP] is the caller's pre-pushed a5.
// Run the original call first with a synthetic CALL so sub_691390 sees the
// original stack layout, then parse xshop.lst with the same five arguments.
// CAREER (0x68FC88) and WHEELS (0x68FD17) parser calls remain untouched.
static __declspec(naked) void a_TuneGroups_PerCarShopParserHook()
{
    __asm
    {
        mov dword ptr [g_tuneGroupsPerCarManager], eax
        mov dword ptr [g_tuneGroupsPerCarCount], ebx
        mov dword ptr [g_tuneGroupsPerCarContext], ecx
        // This is a JMP detour replacing the five-byte CALL, so the caller's
        // pre-pushed a5 is at [ESP] (there is no synthetic return address yet).
        mov eax, dword ptr [esp]
        mov dword ptr [g_tuneGroupsPerCarA5], eax
        mov eax, dword ptr [g_tuneGroupsPerCarManager] // restore original EAX

        // The indirect CALL now pushes its own return address. The native
        // callee therefore sees the original a5 at [ESP+4], just as at E8;
        // its ret 4 consumes that caller argument and restores the post-call ESP.
        call dword ptr [g_tuneGroupsNativeParser]

        pushfd
        pushad
        push dword ptr [g_tuneGroupsPerCarCount]
        push dword ptr [g_tuneGroupsPerCarContext]
        push dword ptr [g_tuneGroupsPerCarManager]
        call TuneGroups_ParseXShopForCurrentCarFrame
        add esp, 0Ch
        popad
        popfd

        // Skip the replaced five-byte CALL; resume at its original return VA.
        push 06903FAh
        retn
    }
}

// 0x69206B is the actual end of the vanilla ArticleType dispatch. The ID
// token is the engine string at [ESP+0x204], and the current ShopArticle
// pointer is at [ESP+0x35C]. 0x6922E5 is a different error path (availability
// condition), so it must remain completely untouched.
static __declspec(naked) void a_TuneGroups_UnknownArticleTypeHook()
{
    __asm
    {
        pushfd
        pushad
        lea eax, [esp + 0228h] // original [ESP+0x204] after pushfd + pushad
        push eax
        call TuneGroups_ResolveArticleType
        add esp, 4
        mov dword ptr [esp + 1Ch], eax
        popad
        popfd

        test eax, eax
        jz unsupported_type

        mov edx, dword ptr [esp + 35Ch]
        mov byte ptr [edx + 84h], al
        // All successful vanilla type branches converge at 0x6916D3, where
        // parsing of the remaining ShopArticle fields begins.
        push 06916D3h
        retn

    unsupported_type:
        // Reproduce the overwritten original PUSH 0x1AC before resuming
        // the vanilla unsupported-type error path.
        push 01ACh
        push 0692070h
        retn
    }
}

// -------------------------------------------------------------------------
// Garage integration
// -------------------------------------------------------------------------

// sub_52DA90 is the native part-preview start routine. Its rollback snapshot
// is captured from the player's current CurrTunings before the preview applies
// the selected article. Do not remove dependencies here: a preview can be
// canceled, so conflicting groups are removed here only as a temporary
// transaction and are restored after native rollback. A confirmed install
// commits those removals. This hook also applies the .grp usePreview policy and
// otherwise replays the original five-byte register-save prologue.
static __declspec(naked) void a_TuneGroups_PreviewStartHook()
{
    __asm
    {
        pushfd
        pushad
        // The native machine code uses EAX as the a1 article-name GameString
        // (see 0x52DA98: mov esi,eax), despite the Hex-Rays __fastcall label.
        push eax
        call TuneGroups_PreviewAllowedForArticle
        add esp, 4
        test al, al
        jz suppress_preview

        // Use the original article-name pointer saved by PUSHAD. Remove
        // dependencies and synchronize the mirror before native snapshot.
        push dword ptr [esp + 1Ch]
        call TuneGroups_PreparePreviewDependencies
        add esp, 4

        popad
        popfd
        // Original bytes at 0x52DA90: 53 51 52 56 57.
        push ebx
        push ecx
        push edx
        push esi
        push edi
        push 052DA95h
        retn

    suppress_preview:
        popad
        popfd
        // No native preview state was started.
        mov eax, 0
        retn
    }
}

// The Career Shop (mode 2) enters its inline preview branch inside sub_533B60
// only after the built-in category checks have failed. At 0x53453C EBP still
// holds the selected article-name GameString and the native code is about to
// execute `mov ecx, -1`. Gate here, before it creates a temporary artname.
// For usePreview=0, route to the native WANTTOBUYOFFER confirmation dialog.
// For usePreview=1, keep the native preview unchanged. Neither path mutates
// PartsShop: dependency removal is handled later at the confirmed install call
// in sub_533430 (0x533998), after native preview rollback has completed.
static __declspec(naked) void a_TuneGroups_ShopPreviewPolicyHook()
{
    __asm
    {
        pushfd
        pushad
        push ebp                // selected article-name GameString
        call TuneGroups_PreviewAllowedForArticle
        add esp, 4
        test al, al
        jz suppress_shop_preview

        // This inline preview path takes the same rollback snapshot as the
        // garage path; prepare its PartsShop configuration before continuing.
        push ebp
        call TuneGroups_PreparePreviewDependencies
        add esp, 4

        popad
        popfd
        // Original bytes at 0x53453C: B9 FF FF FF FF (mov ecx, -1).
        mov ecx, 0FFFFFFFFh
        push 0534541h
        retn

    suppress_shop_preview:
        popad
        popfd
        // EBP remains the selected article name expected by the native dialog.
        // The dialog is only a purchase prompt; no dependency is removed yet.
        push 053474Bh
        retn
    }
}

// Replace the actual native install call in sub_533430, not the handler entry
// and not any of its earlier preview-rollback calls. For action 8 (confirmed
// purchase), native sub_533430 first clears/rolls back Garage.ShopPreview.Active
// and only then reaches 0x533998 with EDX=selected article-name GameString,
// EAX=PartsShop, ECX=0 and EBX=car key. Remove configured dependencies here,
// then replay the original sub_5D7A50 call with every native argument intact.
// Cancel actions (6/9) never reach this call site and therefore never mutate
// the installed PartsShop configuration.
static __declspec(naked) void a_TuneGroups_PurchaseApplyHook()
{
    __asm
    {
        pushfd
        pushad
        push edx                // selected article-name GameString at 0x533998
        call TuneGroups_HandleConfirmedInstall
        add esp, 4
        popad
        popfd

        // Original instruction at 0x533998: call 0x005D7A50. Preserve the
        // live EDI value while using it as the indirect-call register.
        push edi
        mov edi, 05D7A50h
        call edi
        pop edi
        push 053399Dh
        retn
    }
}

// The regular Garage list has a separate, non-preview install path in
// sub_533B60. At 0x534077 EDX is the selected Article-name GameString, EBX
// is the car-key GameString, EAX is PartsShop, and ECX is zero. Unlike the
// Career Shop purchase site at 0x533998, this path does not pass through the
// Career Shop callback. Apply dependency removal immediately before the
// native add, then replay the exact original sub_5D7A50 call.
static __declspec(naked) void a_TuneGroups_GarageDirectInstallHook()
{
    __asm
    {
        pushfd
        pushad
        push dword ptr [esp + 14h] // original EDX: selected article GameString
        call TuneGroups_HandleConfirmedInstall
        add esp, 4
        popad
        popfd

        // Replay the original 0x534077 call while preserving the live EDI.
        push edi
        mov edi, 05D7A50h
        call edi
        pop edi
        push 053407Ch
        retn
    }
}

// sub_52DC70 exits through this epilogue after native garage-preview rollback.
static __declspec(naked) void a_TuneGroups_GaragePreviewCancelReturnHook()
{
    __asm
    {
        pushfd
        pushad
        call TuneGroups_RestorePreviewDependencies
        popad
        popfd
        // Replayed original epilogue at 0x52DF07.
        add esp, 0E0h
        pop edi
        pop esi
        pop edx
        pop ecx
        pop ebx
        retn
    }
}

// Career Shop cancel/No leaves the preview backup pending. A confirmed
// install has already committed and cleared it at 0x533998.
static __declspec(naked) void a_TuneGroups_ShopPreviewCancelReturnHook()
{
    __asm
    {
        pushfd
        pushad
        call TuneGroups_RestorePreviewDependencies
        popad
        popfd
        // Replayed original epilogue at 0x5335F6.
        add esp, 168h
        pop ebp
        pop edi
        pop esi
        pop ecx
        pop ebx
        retn
    }
}

// Native camera-animation selector: EAX=GarageBG, DL=CAMMOVE_*.
// sub_52E500 is the original CAMMOVE_GENERALROTATE callback and explicitly
// asserts that GarageBG->GetCameraAnimation() == 1. Custom .grp camera vectors
// are injected at its final sub_510280 call, so this mode must be selected when
// entering a group with useCustomCamera=1. Mode 10 is the native default
// customization camera used by sub_52D4D0 for the regular customization page.
static void TuneGroups_SelectCameraAnimation(BYTE animation)
{
    const DWORD cameraManager = injector::ReadMemory<DWORD>(0x7BC998);
    if (!cameraManager)
    {
        return;
    }

    const DWORD cameraMode = animation;
    __asm
    {
        mov eax, cameraManager
        mov edx, cameraMode
        mov ecx, 0510220h
        call ecx
    }

}

static void TuneGroups_ApplyCustomCamera(float* cameraPosition, float* cameraLookAt)
{
    if (!cameraPosition || !cameraLookAt)
        return;

    const std::string activePage = GetString(injector::ReadMemory<void*>(0x795D28));
    const TuneGroupDefinition* group = TuneGroups_FindById(activePage.c_str());
    if (!group || !group->useCustomCamera)
        return;
    for (int i = 0; i < 3; ++i)
    {
        cameraPosition[i] = group->cameraPosition[i];
        cameraLookAt[i] = group->cameraLookAt[i];
    }
}

// CAMMOVE_GENERALROTATE (1) normally turns the two front wheels for cars
// whose native per-car flag at 0x78ED84 is set. That is part of the stock
// rotating showroom presentation, not of a tuning-group camera. Custom .grp
// pages use this callback only to drive their camera target, so retain the
// native flag for all stock pages but suppress it while a custom camera page
// is active.
static bool TuneGroups_ShouldSuppressGeneralRotateWheelSteering()
{
    if (!g_tuneGroupsLoaded || g_tuneGroupDefinitions.empty())
        return false;

    const std::string activePage = GetString(injector::ReadMemory<void*>(0x795D28));
    if (activePage.empty())
        return false;

    const TuneGroupDefinition* group = TuneGroups_FindById(activePage.c_str());
    return group && group->useCustomCamera;
}

static void TuneGroups_ApplyCustomCameraRoll(float* cameraObject)
{
    if (!cameraObject || !g_tuneGroupsLoaded || g_tuneGroupDefinitions.empty())
        return;

    // sub_5DFE50 receives this exact object in EAX and reads its three native
    // orientation fields at +0x8C/+0x90/+0x94. The original tuning-camera
    // pipeline derives pitch/yaw from the position/look-at pair via
    // sub_5DF7B0, then sets only roll via sub_5DF790. Do not compare this
    // object against renderer+0x354B3C. The incoming native object is
    // authoritative because sub_5DFE50 reads this same object.
    const std::string activePage = GetString(injector::ReadMemory<void*>(0x795D28));
    if (activePage.empty())
        return;

    const TuneGroupDefinition* group = TuneGroups_FindById(activePage.c_str());
    if (!group || !group->useCustomCamera)
        return;
    TuneGroups_ApplyNativeCameraRoll(cameraObject, group->cameraRollDegrees);
}

static __declspec(naked) void a_TuneGroups_CustomCameraHook()
{
    __asm
    {
        // Hook replaces the original CALL sub_510280 at 0x52E6DE.
        // At entry EDX points to the camera-position vector and EBX to the
        // look-at-point vector. The original call is made afterward.
        pushfd
        pushad
        // pushfd + pushad layout: saved EBX at +0x10, saved EDX at +0x14,
        // saved EFLAGS at +0x20. Do not accidentally pass the flags as a pointer.
        mov eax, dword ptr [esp + 14h] // saved EDX: camera position
        mov edx, dword ptr [esp + 10h] // saved EBX: look-at point
        push edx
        push eax
        call TuneGroups_ApplyCustomCamera
        add esp, 8
        popad
        popfd

        call sub_510280
        push 052E6E3h
        retn

    sub_510280:
        push 0510280h
        retn
    }
}

// In sub_537CF0/CAMMOVE_GENERALROTATE, the original instruction at 0x538031
// loads byte_78ED84[currentCar] into BL. The following branch uses that flag
// to write -20 degrees into wheel objects 0 and 1 (sub_451670 + 0x10C).
// Replace only the six-byte MOV. For stock pages, replay the exact load; for
// a custom .grp camera page, put zero into the saved BL so the native TEST/JZ
// below skips the two wheel-steering writes. No vehicle data is modified.
static __declspec(naked) void a_TuneGroups_CustomCameraWheelSteeringFlagHook()
{
    __asm
    {
        pushfd
        pushad
        call TuneGroups_ShouldSuppressGeneralRotateWheelSteering
        test al, al
        jz keep_native_wheel_flag

        // pushfd + pushad layout: saved EBX (and thus saved BL) is at +0x10.
        mov byte ptr [esp + 10h], 0
        jmp restore_and_continue

    keep_native_wheel_flag:
        // Saved ESI is at +0x04. Replay the original MOV into saved BL.
        mov esi, dword ptr [esp + 4]
        mov bl, byte ptr [esi + 78ED84h]
        mov byte ptr [esp + 10h], bl

    restore_and_continue:
        popad
        popfd
        // Resume after the original six-byte MOV; the stock FSTP/TEST/JZ
        // and all subsequent camera calculations remain byte-for-byte native.
        push 0538037h
        retn
    }
}

// The page-process callback also updates the same camera-manager target every
// frame. Its second native sub_510280 call is at 0x538239 inside sub_537CF0.
// If only the sub_52E500 call above is hooked, this per-frame call overwrites
// the .grp vectors with the stock orbit vectors immediately afterward. Keep
// both native setter call sites in sync so custom position/rotation remains
// active for the entire time the custom group page is selected.
static __declspec(naked) void a_TuneGroups_CustomCameraPageProcessHook()
{
    __asm
    {
        // Hook replaces CALL sub_510280 at 0x538239. As at 0x52E6DE,
        // EDX is the camera-position vector and EBX is the look-at point.
        pushfd
        pushad
        // pushfd + pushad: saved EDX at +0x14, saved EBX at +0x10.
        mov eax, dword ptr [esp + 14h]
        mov edx, dword ptr [esp + 10h]
        push edx
        push eax
        call TuneGroups_ApplyCustomCamera
        add esp, 8
        popad
        popfd

        // Use this hook's own trampoline label. MSVC inline-assembler labels
        // are local to each __asm block; sub_510280 belongs to the other hook.
        call sub_510280_page_process

        // This routine updates only the camera-manager target vectors.
        // Orientation is applied later at the actual sub_5DFE50 consumer.
        push 053823Eh
        retn

    sub_510280_page_process:
        push 0510280h
        retn
    }
}

// The final Career Shop camera object is consumed at 0x4A08A1. The earlier
// BuildFix31/32 hook at 0x5104A7 edited the projection FOV during the separate
// camera-manager update path; runtime tests showed that it did not affect the
// camera object used by the shop's final view-matrix call. Apply the native
// projection setter to the exact object that is about to be consumed instead.
// sub_5DFD70 accepts EAX=camera object, ECX=context, and one stack float; its
// RET 4 consumes the pushed FOV. Passing the live camera manager as ECX mirrors
// the normal sub_5102E0 call context. This recomputes the native projection
// coefficients every shop frame before sub_5DFE50 reads this same object.
static DWORD g_tuneGroupsNativeCameraFovSetter = 0x005DFD70;
static DWORD g_tuneGroupsNativeCameraMatrixBuilder = 0x005DFE50;

static bool TuneGroups_ApplyCustomCameraFovToObject(float* cameraObject)
{
    if (!cameraObject || !g_tuneGroupsLoaded || g_tuneGroupDefinitions.empty())
        return false;

    const std::string activePage = GetString(injector::ReadMemory<void*>(0x795D28));
    if (activePage.empty())
        return false;

    const TuneGroupDefinition* group = TuneGroups_FindById(activePage.c_str());
    if (!group || !group->useCustomCamera ||
        !TuneGroups_IsValidNativeCameraFov(group->cameraFovDegrees))
        return false;

    const DWORD cameraManager = injector::ReadMemory<DWORD>(0x7BC998);
    const float requestedFov = group->cameraFovDegrees;

    // Match the native usercall contract exactly. sub_5DFD70 uses the object
    // in EAX, the camera-manager context in ECX and a stack float, then RET 4.
    __asm
    {
        mov eax, cameraObject
        mov ecx, cameraManager
        push requestedFov
        call dword ptr [g_tuneGroupsNativeCameraFovSetter]
    }
    return true;
}

static __declspec(naked) void a_TuneGroups_CustomCameraMatrixCall()
{
    __asm
    {
        pushfd
        pushad
        // At 0x4A08A1, EAX is loaded from renderer+0x354B3C immediately
        // before the native call. Apply projection and roll to this exact object.
        mov eax, dword ptr [esp + 1Ch]
        push eax
        call TuneGroups_ApplyCustomCameraFovToObject
        add esp, 4

        mov eax, dword ptr [esp + 1Ch]
        push eax
        call TuneGroups_ApplyCustomCameraRoll
        add esp, 4
        popad
        popfd

        // The indirect CALL preserves all original registers; unlike the old
        // MOV EDX / CALL EDX sequence it does not clobber the caller's EDX.
        call dword ptr [g_tuneGroupsNativeCameraMatrixBuilder]
        retn
    }
}

static bool TuneGroups_IsCustomGroupPage(const std::string& page)
{
    return TuneGroups_FindById(page.c_str()) != nullptr;
}

static int TuneGroups_HasDefinitions()
{
    if (!g_tuneGroupsLoaded)
        TuneGroups_LoadDefinitions();
    return g_tuneGroupsLoaded && !g_tuneGroupDefinitions.empty() ? 1 : 0;
}

static std::string TuneGroups_ResolveDisplayName(const TuneGroupDefinition& group)
{
    alignas(4) BYTE source[0x40] = {};
    alignas(4) BYTE destination[0x40] = {};
    NumPlate_GameStringInit(source, group.displayName.c_str());
    NumPlate_GameStringInit(destination, "");

    std::string result = group.displayName;
    if (group.displayName.size() >= 4 && group.displayName.compare(0, 4, "$ID ") == 0)
    {
        const DWORD hwnd = injector::ReadMemory<DWORD>(0x7E3110);
        __asm
        {
            push ebx
            mov eax, hwnd
            lea edx, destination
            lea ebx, source
            mov ecx, 06693F0h
            call ecx
            pop ebx
        }
        const char* resolved = TuneGroups_GameStringCStr(destination);
        if (resolved && resolved[0])
            result.assign(resolved);
    }

    NumPlate_GameStringDestroy(destination);
    NumPlate_GameStringDestroy(source);
    return result;
}

// Match the native root-category counters in sub_530880. The game calls
// sub_52F740 for the number of currently available/compatible articles
// (a5=0,a6=1,a7=0), then for the number present in the player's per-car
// tuning inventory (a5=1,a6=1,a7=0). The native title formats these as
// "(owned/available)". Use the same article manager, article-type filter,
// current-car GameString and condition/compatibility flags for custom groups.
static bool TuneGroups_CountRootGroupArticles(
    const TuneGroupDefinition& group, int& ownedCount, int& availableCount)
{
    ownedCount = 0;
    availableCount = 0;

    if (!group.articleType || !injector::ReadMemory<DWORD>(0x7EA2CC))
        return false;

    const int currentCar = static_cast<short>(injector::ReadMemory<WORD>(0x78ED16));
    if (currentCar < 0)
        return false;

    const DWORD carGameString = static_cast<DWORD>(0x78ED18 + currentCar * 0x70 + 4);
    const BYTE articleType = group.articleType;
    alignas(4) BYTE emptyFilter[0x40] = {};
    int nativeOwnedCount = 0;
    int nativeAvailableCount = 0;
    NumPlate_GameStringInit(emptyFilter, "");

    // sub_52F740 is a register-based usercall with three stack flags and
    // RET 0x0C. Preserve EBX (car GameString input) and ESI (call target),
    // both nonvolatile registers from this C++ function's perspective.
    __asm
    {
        // Keep both nonvolatile registers intact across the inline-assembly
        // block. ESI carries the fixed native function address between calls.
        push esi
        push ebx

        // Native available/compatible count: a5=0, a6=1, a7=0.
        push 0
        push 1
        push 0
        mov al, byte ptr [articleType]
        lea edx, emptyFilter
        xor ecx, ecx
        mov ebx, carGameString
        mov esi, 052F740h
        call esi
        movsx eax, ax
        mov dword ptr [nativeAvailableCount], eax

        // Native owned count: same predicate, additionally require
        // sub_5DA010 (article belongs to this player's per-car inventory).
        push 0
        push 1
        push 1
        mov al, byte ptr [articleType]
        lea edx, emptyFilter
        xor ecx, ecx
        mov ebx, carGameString
        mov esi, 052F740h
        call esi
        movsx eax, ax
        mov dword ptr [nativeOwnedCount], eax

        pop ebx
        pop esi
    }

    NumPlate_GameStringDestroy(emptyFilter);
    availableCount = nativeAvailableCount;
    ownedCount = nativeOwnedCount;

    // AX is the native signed 16-bit counter. A negative result would mean
    // the ArticleManager was corrupt; never format it as a plausible count.
    if (ownedCount < 0 || availableCount < 0 || ownedCount > availableCount)
    {
        ownedCount = 0;
        availableCount = 0;
        return false;
    }

    return true;
}

static inline bool TuneGroups_IsRootCategorySelectable(
    int ownedCount, int availableCount, bool careerShop)
{
    // The two native entry points have different purchase semantics.
    // In the single-player garage, require an already-owned part so the
    // category can only be used to modify an existing tuning inventory.
    // In Career Shop, require at least one eligible article to buy; ownership
    // is not required to enter the category for the first purchase.
    return careerShop ? availableCount > 0 : ownedCount > 0;
}

static std::string TuneGroups_ResolveRootDisplayName(
    const TuneGroupDefinition& group, bool& rowEnabled, bool careerShop)
{
    std::string result = TuneGroups_ResolveDisplayName(group);
    // The native root renderer passes byte_795DE4[row] into sub_497070.
    // That state selects the normal or disabled text style. Garage and Career
    // Shop deliberately use different counters: garage requires ownership;
    // Career Shop requires at least one eligible article available to buy.
    // Preserve the prior enabled fallback only while the ArticleManager cannot
    // yet provide a valid count during initialization.
    rowEnabled = true;

    int ownedCount = 0;
    int availableCount = 0;
    if (!TuneGroups_CountRootGroupArticles(group, ownedCount, availableCount))
        return result;

    rowEnabled = TuneGroups_IsRootCategorySelectable(ownedCount, availableCount, careerShop);
    // Match the vanilla root list: a disabled category has only its title,
    // without a misleading purchase counter. Show the yellow fraction only
    // when this category can actually be entered in the current menu.
    if (!rowEnabled)
    {
        return result;
    }

    char suffix[48] = {};
    // Crashday's inline text markup uses \3 for the yellow accent and \d
    // to restore the default color. Keep the parentheses in the normal color
    // and tint only the owned/available fraction, matching vanilla labels.
    sprintf_s(suffix, sizeof(suffix), " (\\3%d/%d\\d)", ownedCount, availableCount);
    result += suffix;
    return result;
}

static BYTE TuneGroups_SetGarageSubtitle(const std::string& text)
{
    alignas(4) BYTE value[0x40] = {};
    BYTE result = 0;
    NumPlate_GameStringInit(value, text.c_str());

    const DWORD widget = injector::ReadMemory<DWORD>(0x78EB9C);
    if (widget)
    {
        __asm
        {
            push ebx
            mov eax, widget
            mov ebx, dword ptr [eax + 164h]
            lea edx, value
            call dword ptr [ebx + 4]
            mov result, cl
            pop ebx
        }
    }

    NumPlate_GameStringDestroy(value);
    return result;
}

static int TuneGroups_WriteGarageRow(
    int rowIndex,
    const std::string& displayName,
    const std::string& pageId,
    const std::string& filter,
    bool enabled)
{
    if (rowIndex < 0 || rowIndex >= 13)
        return 0;

    const uintptr_t row = 0x795DE4 + static_cast<uintptr_t>(rowIndex) * 0x4C;

    // These are the three GameString members owned by an original garage row.
    // Use the engine allocator/assignment path so the game's string refcounts
    // remain correct; do not memcpy or memset over the objects.
    AllocString(static_cast<int>(row + 0x14), displayName);
    AllocString(static_cast<int>(row + 0x28), pageId);
    AllocString(static_cast<int>(row + 0x38), filter);

    injector::WriteMemory<BYTE>(row + 0x00, enabled ? 1 : 0, true);
    injector::WriteMemory<BYTE>(row + 0x01, 0, true);
    injector::WriteMemory<BYTE>(row + 0x02, 0, true);
    injector::WriteMemory<BYTE>(row + 0x03, 0, true);
    // Row status bytes live after the three 16-byte GameString fields.
    // +0x2C..+0x2F are inside the page-id GameString at +0x28 and must never
    // be overwritten: doing so corrupts the page identifier/refcount.
    injector::WriteMemory<BYTE>(row + 0x48, 0, true); // selected/installed marker
    injector::WriteMemory<BYTE>(row + 0x49, 0, true);
    injector::WriteMemory<BYTE>(row + 0x4A, 0, true);
    injector::WriteMemory<BYTE>(row + 0x4B, 0, true);
    return 1;
}

// Count raw articles for one ArticleType that belong to the selected car.
// This intentionally bypasses sub_52F740's a6 availability gate (a6=0), but
// keeps the native ArticleType, current-car GameString and hidden-article
// filtering. It answers only "does this car have any parts in this category?".
static bool TuneGroups_CountRootArticleTypeRaw(BYTE articleType, int& rawCount)
{
    rawCount = 0;
    if (!injector::ReadMemory<DWORD>(0x7EA2CC))
        return false;

    const short carCount = static_cast<short>(injector::ReadMemory<WORD>(0x78ED14));
    const short currentCar = static_cast<short>(injector::ReadMemory<WORD>(0x78ED16));
    if (currentCar < 0 || carCount <= currentCar)
        return false;

    const DWORD carGameString = static_cast<DWORD>(0x78ED18 + currentCar * 0x70 + 4);
    alignas(4) BYTE emptyFilter[0x40] = {};
    int nativeRawCount = -1;
    NumPlate_GameStringInit(emptyFilter, "");

    // sub_52F740 is a usercall: AL=ArticleType, EDX=empty category filter,
    // CL=0, EBX=current-car GameString, and three stack flags. Push a7/a6/a5
    // right-to-left. Passing a5=0,a6=0,a7=0 counts articles regardless of
    // ownership, purchase condition or unlock state while preserving the
    // same per-car matching used by the existing native root counters.
    __asm
    {
        push esi
        push ebx

        // Native raw count: a5=0, a6=0, a7=0.
        push 0
        push 0
        push 0
        mov al, byte ptr [articleType]
        lea edx, emptyFilter
        xor ecx, ecx
        mov ebx, carGameString
        mov esi, 052F740h
        call esi
        movsx eax, ax
        mov dword ptr [nativeRawCount], eax

        pop ebx
        pop esi
    }

    NumPlate_GameStringDestroy(emptyFilter);
    if (nativeRawCount < 0)
        return false;

    rawCount = nativeRawCount;
    return true;
}

// Root-list composition. The dispatch sequence is rebuilt for the selected car:
// custom groups and vanilla categories with no compatible articles are omitted.
// A category with articles but zero currently eligible/owned items remains in
// the sequence; the existing native/custom row builder marks it disabled.
static bool g_tuneGroupsShopActionAvailable = false;
static bool g_tuneGroupsRootInterleaveActive = false;
static int g_tuneGroupsRootVisibleCategoryRows = 0;
static int g_tuneGroupsRootTotalCategoryCount = 0;
static int g_tuneGroupsRootDispatchTokens[TuneGroupsRootSequence::kMaximumDispatchItems] = {};
static int g_tuneGroupsRootDispatchCount = 0;

static void TuneGroups_BeginRootPageBuild()
{
    g_tuneGroupsRootInterleaveActive = false;
    g_tuneGroupsShopActionAvailable = false;
    g_tuneGroupsRootVisibleCategoryRows = 0;
    g_tuneGroupsRootTotalCategoryCount = 0;
    g_tuneGroupsRootDispatchCount = 0;
}

static int TuneGroups_RootGroupCount()
{
    if (!g_tuneGroupsLoaded)
        TuneGroups_LoadDefinitions();
    return static_cast<int>(g_tuneGroupDefinitions.size());
}

static bool TuneGroups_IsShopRootGroupPage(const std::string& page)
{
    // Career Shop root filtering/pagination is active even without custom
    // definitions because vanilla categories must also be filtered per car.
    return page == "toplevel" &&
        injector::ReadMemory<BYTE>(0x78ED10) == 2;
}

static bool TuneGroups_IsRootGroupPage(const std::string& page)
{
    if (page != "toplevel")
        return false;

    if (injector::ReadMemory<BYTE>(0x78ED10) == 2)
        return TuneGroups_IsShopRootGroupPage(page);
    return true;
}

// Count raw compatible articles in every native and custom category, then
// build one compact sequence in native display order. listIndex remains the
// insertion point relative to the full vanilla order even when a native
// category at that position is hidden for this car.
static void TuneGroups_BuildRootDispatchSequence(bool careerShop)
{
    const int groupCount = TuneGroups_RootGroupCount();
    int customGroupListIndices[TuneGroupsRootSequence::kMaximumCustomGroups] = {};
    unsigned char customGroupHasParts[TuneGroupsRootSequence::kMaximumCustomGroups] = {};
    unsigned char nativeHasParts[TuneGroupsRootSequence::kCareerShopNativeCount] = {};

    for (int groupIndex = 0; groupIndex < groupCount; ++groupIndex)
    {
        const TuneGroupDefinition& group = g_tuneGroupDefinitions[groupIndex];
        customGroupListIndices[groupIndex] = group.listIndex;
        int groupRawCount = 0;
        const bool groupCountValid = TuneGroups_CountRootArticleTypeRaw(
            group.articleType, groupRawCount);
        // Each group has its own ArticleType even when multiple groups share
        // the same root insertion position.
        customGroupHasParts[groupIndex] = TuneGroupsRootSequence::HasApplicableParts(
            groupCountValid, groupRawCount) ? 1 : 0;
    }

    for (int nativeIndex = 0; nativeIndex < TuneGroupsRootSequence::kSinglePlayerNativeCount; ++nativeIndex)
    {
        int rawCount = 0;
        const BYTE articleType =
            TuneGroupsRootSequence::kNativeCategoryArticleTypes[nativeIndex];
        const bool countValid = TuneGroups_CountRootArticleTypeRaw(articleType, rawCount);
        nativeHasParts[nativeIndex] = TuneGroupsRootSequence::HasNativeCategoryApplicableParts(
            nativeIndex, countValid, rawCount) ? 1 : 0;
    }

    if (careerShop)
    {
        int weaponsRawCount = 0;
        const bool weaponsCountValid = TuneGroups_CountRootArticleTypeRaw(
            TuneGroupsRootSequence::kWeaponsArticleType, weaponsRawCount);
        nativeHasParts[TuneGroupsRootSequence::kWeaponsNativeIndex] =
            TuneGroupsRootSequence::HasApplicableParts(weaponsCountValid, weaponsRawCount) ? 1 : 0;
    }

    g_tuneGroupsRootDispatchCount = TuneGroupsRootSequence::BuildVisibleDispatchSequence(
        customGroupListIndices, customGroupHasParts, groupCount, nativeHasParts,
        careerShop, g_tuneGroupsRootDispatchTokens,
        TuneGroupsRootSequence::kMaximumDispatchItems);
    g_tuneGroupsRootTotalCategoryCount = g_tuneGroupsRootDispatchCount;
    g_tuneGroupsRootInterleaveActive = true;
}

// sub_530880 appends the native shop action after the category loop. Preserve
// the original selected-car flag test; this row is independent of ArticleType
// filtering and remains the final logical item even when categories are hidden.
static bool TuneGroups_HasNativeShopRootAction()
{
    if (injector::ReadMemory<BYTE>(0x78ED10) != 2)
        return false;

    const short carCount = static_cast<short>(injector::ReadMemory<WORD>(0x78ED14));
    const short currentCar = static_cast<short>(injector::ReadMemory<WORD>(0x78ED16));
    if (currentCar < 0 || carCount <= currentCar)
        return false;

    const uintptr_t carData = 0x78ED18 + static_cast<uintptr_t>(currentCar) * 0x70;
    return injector::ReadMemory<BYTE>(carData + 0x6D) != 0 ||
        injector::ReadMemory<BYTE>(carData + 0x6C) != 0;
}

static int TuneGroups_RootPaginationCount()
{
    if (!g_tuneGroupsRootInterleaveActive)
        return 0;

    const bool careerShop = injector::ReadMemory<BYTE>(0x78ED10) == 2;
    g_tuneGroupsShopActionAvailable = careerShop && TuneGroups_HasNativeShopRootAction();
    return g_tuneGroupsRootDispatchCount +
        (g_tuneGroupsShopActionAvailable ? 1 : 0);
}

static int TuneGroups_RootViewportCapacity()
{
    return TuneGroupsRootSequence::kRootViewportCapacity;
}

static int TuneGroups_RootVisibleCategoryCount()
{
    const bool careerShop = injector::ReadMemory<BYTE>(0x78ED10) == 2;
    g_tuneGroupsRootVisibleCategoryRows = 0;
    g_tuneGroupsShopActionAvailable = false;
    g_tuneGroupsRootTotalCategoryCount = 0;

    TuneGroups_BuildRootDispatchSequence(careerShop);
    g_tuneGroupsShopActionAvailable = careerShop && TuneGroups_HasNativeShopRootAction();

    // Clamp a stale page offset if the selected car has fewer visible
    // categories than the previous car. Count the deferred shop action as the
    // final logical item, but not as part of the category-dispatch sequence.
    int logicalOffset = entry_offset;
    if (logicalOffset < 0)
        logicalOffset = 0;
    const int totalItems = g_tuneGroupsRootDispatchCount +
        (g_tuneGroupsShopActionAvailable ? 1 : 0);
    const int maxOffset = TuneGroupsRootSequence::MaxScrollOffset(
        totalItems, TuneGroupsRootSequence::kRootViewportCapacity);
    if (logicalOffset > maxOffset)
    {
        logicalOffset = maxOffset;
        entry_offset = maxOffset;
    }

    const int categoryCapacity = careerShop
        ? TuneGroupsRootSequence::CategoryCapacityForPage(
            g_tuneGroupsRootDispatchCount, logicalOffset,
            g_tuneGroupsShopActionAvailable)
        : TuneGroupsRootSequence::kRootViewportCapacity;

    g_tuneGroupsRootVisibleCategoryRows =
        TuneGroupsRootSequence::VisibleCategoryCount(
            g_tuneGroupsRootDispatchCount, logicalOffset, categoryCapacity);
    return g_tuneGroupsRootVisibleCategoryRows;
}

static int TuneGroups_ResolveRootDispatchToken(int localIndex)
{
    if (!g_tuneGroupsRootInterleaveActive || localIndex < 0)
        return TuneGroupsRootSequence::kInvalidDispatchToken;

    return TuneGroupsRootSequence::ResolveVisibleDispatchToken(
        g_tuneGroupsRootDispatchTokens, g_tuneGroupsRootDispatchCount,
        entry_offset + localIndex);
}

static int TuneGroups_BuildRootGroupRow(int groupIndex)
{
    if (!g_tuneGroupsLoaded || groupIndex < 0 ||
        groupIndex >= static_cast<int>(g_tuneGroupDefinitions.size()))
    {
        return 0;
    }

    const int rowIndex = injector::ReadMemory<int>(0x795DBC);
    if (rowIndex < 0 || rowIndex >= TuneGroupsRootSequence::kRootViewportCapacity)
        return 0;

    const TuneGroupDefinition& group = g_tuneGroupDefinitions[groupIndex];
    const bool careerShop = injector::ReadMemory<BYTE>(0x78ED10) == 2;
    bool rowEnabled = true;
    const std::string displayName =
        TuneGroups_ResolveRootDisplayName(group, rowEnabled, careerShop);
    if (!TuneGroups_WriteGarageRow(rowIndex, displayName, group.id, "", rowEnabled))
        return 0;

    return static_cast<int>(0x795DE4 + rowIndex * 0x4C);
}

static bool TuneGroups_ShouldBuildNativeShopRootAction()
{
    if (!g_tuneGroupsRootInterleaveActive ||
        injector::ReadMemory<BYTE>(0x78ED10) != 2)
    {
        return true;
    }

    const std::string activePage = GetString(injector::ReadMemory<void*>(0x795D28));
    if (activePage != "toplevel")
        return true;

    if (!g_tuneGroupsShopActionAvailable)
        return false;

    const bool shouldBuild = TuneGroupsRootSequence::ShouldBuildNativeShopAction(
        true, true, true, entry_offset,
        g_tuneGroupsRootTotalCategoryCount,
        g_tuneGroupsShopActionAvailable);
    return shouldBuild;
}

// sub_52FDF0 uses a register-based usercall plus two stack bytes.
// a5 is HIBYTE(v312) from sub_530880, i.e. byte_78ED10 != 2.
// a6 is NOT the preview flag: vanilla passes the CL return value from the
// category-caption widget's vtable setter. The same setter is called below
// before building a custom article page, and its CL result is forwarded.
alignas(4) static BYTE g_tuneGroupArticleFilter[0x40] = {};
static DWORD g_tuneGroupArticleCarString = 0;
static BYTE g_tuneGroupArticleType = 0;
static BYTE g_tuneGroupArticleSinglePlayer = 0;
static BYTE g_tuneGroupArticleStockRow = 0;

static __declspec(naked) void TuneGroups_InvokeNativeArticleList()
{
    __asm
    {
        push ebx
        push esi
        push edi

        // sub_52FDF0 stack arguments are pushed right-to-left: a6, then a5.
        // a6 is the explicit garage stock-row policy, not the subtitle setter result.
        movzx eax, byte ptr [g_tuneGroupArticleStockRow]
        push eax
        movzx eax, byte ptr [g_tuneGroupArticleSinglePlayer]
        push eax

        // Match the original calls from sub_530880: CL=0 means apply the
        // article's vehicle-compatibility filter at Article+0x90.
        mov al, byte ptr [g_tuneGroupArticleType]
        mov edx, offset g_tuneGroupArticleFilter
        xor ecx, ecx
        mov ebx, dword ptr [g_tuneGroupArticleCarString]
        mov esi, 052FDF0h
        call esi                   // callee ret 8 consumes a5/a6

        pop edi
        pop esi
        pop ebx
        ret
    }
}

static void TuneGroups_BuildCustomArticlePage(const TuneGroupDefinition& group)
{
    NumPlate_GameStringInit(g_tuneGroupArticleFilter, "");

    const int currentCar = static_cast<short>(injector::ReadMemory<WORD>(0x78ED16));
    g_tuneGroupArticleCarString = static_cast<DWORD>(0x78ED18 + currentCar * 0x70 + 4);
    g_tuneGroupArticleType = group.articleType;
    g_tuneGroupArticleSinglePlayer =
        injector::ReadMemory<BYTE>(0x78ED10) != 2 ? 1 : 0;

    // Update the caption independently from stock-row creation. The setter's
    // CL return is not a stable stock-row policy: it can be zero when the
    // requested caption is already present, which made the __stock__ option
    // disappear on some otherwise identical visits to a custom group.
    // sub_52FDF0 uses a6 only as the request to append that sentinel row.
    const std::string caption = TuneGroups_ResolveDisplayName(group);
    TuneGroups_SetGarageSubtitle(caption);

    // Garage modes always expose the native stock setup row. Career Shop must
    // omit it because __stock__ is not an Article and its detail lookup asserts.
    const BYTE garageMode = injector::ReadMemory<BYTE>(0x78ED10);
    g_tuneGroupArticleStockRow =
        TuneGroupsStockPolicy::ShouldAppendStockSetupRow(garageMode);

    // The native sub_533B60 camera router knows only stock page IDs. A custom
    // .grp page therefore needs to select its camera animation explicitly.
    // CAMMOVE_GENERALROTATE (1) runs sub_52E500, whose final camera vectors
    // are replaced by a_TuneGroups_CustomCameraHook. When custom settings are
    // disabled, restore the same default customization camera (10) selected
    // by native sub_52D4D0 rather than inheriting the previous group's mode.
    TuneGroups_SelectCameraAnimation(group.useCustomCamera ? 1 : 0x0A);

    // This is the exact generic article-list routine used by vanilla tuning
    // categories. Keep the original CL=0 compatibility filtering semantics.
    TuneGroups_InvokeNativeArticleList();
    NumPlate_GameStringDestroy(g_tuneGroupArticleFilter);
}

static int TuneGroups_BuildCustomPageContent()
{
    if (!g_tuneGroupsLoaded)
        TuneGroups_LoadDefinitions();

    const std::string activePage = GetString(injector::ReadMemory<void*>(0x795D28));
    if (activePage == "toplevel")
    {
        // Root groups are injected into the native root-category loop by the
        // count/dispatch hooks below. There is no intermediate selector page.
        return 0;
    }

    if (!g_tuneGroupsLoaded || g_tuneGroupDefinitions.empty())
        return 0;

    const TuneGroupDefinition* group = TuneGroups_FindById(activePage.c_str());
    if (group)
    {
        TuneGroups_BuildCustomArticlePage(*group);
        return 1;
    }
    return 0;
}

// 0x53098F replaces the original `xor edx,edx; mov ecx,[ebp+62h]`.
// With custom groups present, v309 becomes the visible count in the combined
// native/custom sequence. Without groups it remains the exact native count.
static __declspec(naked) void a_TuneGroups_RootCategoryCount()
{
    __asm
    {
        pushfd
        pushad
        call TuneGroups_RootVisibleCategoryCount
        mov dword ptr [esp + 1Ch], eax
        popad
        popfd

        mov dword ptr [ebp + 62h], eax
        xor edx, edx
        mov ecx, dword ptr [ebp + 62h]
        push 0530994h
        retn
    }
}

// 0x5309A6 is the first dispatch in the native root-category loop. Resolve
// the current logical item into either its native jump-table slot or a custom
// group. The loop counter remains the logical page index; only v311 (the native
// jump-table byte offset) is remapped for stock categories.
static __declspec(naked) void a_TuneGroups_RootCategoryDispatch()
{
    __asm
    {
        cmp g_tuneGroupsRootInterleaveActive, 0
        je native_dispatch

        pushfd
        pushad
        mov eax, dword ptr [ebp + 5Eh]
        push eax
        call TuneGroups_ResolveRootDispatchToken
        add esp, 4
        mov dword ptr [esp + 1Ch], eax
        popad
        popfd

        cmp eax, -1
        je original_default
        cmp eax, -1
        jl custom_dispatch

        // Token >= 0 is a native category index. Rebuild v311 as the exact
        // original jump-table byte offset before dispatching that stock case.
        shl eax, 2
        mov dword ptr [ebp + 6Ah], eax
        mov eax, dword ptr [ebp + 6Ah]
        jmp dword ptr [eax + 0530850h]

    custom_dispatch:
        neg eax
        sub eax, 2
        pushfd
        pushad
        push eax
        call TuneGroups_BuildRootGroupRow
        add esp, 4
        mov dword ptr [esp + 1Ch], eax
        popad
        popfd
        test eax, eax
        jz original_default

        xor edx, edx
        push 0530C5Ah
        retn

    native_dispatch:
        cmp dword ptr [ebp + 5Eh], 0Bh
        ja original_default
        mov eax, dword ptr [ebp + 6Ah]
        jmp dword ptr [eax + 0530850h]

    original_default:
        push 0530A1Ah
        retn
    }
}

// 0x530CA4 begins the original Career Shop root buy/sell append block.
// Gate that native block before it writes a row: intermediate pages contain
// only category rows; the final page lets the original code append the real
// SHOPSELLRIDE / SHOPBUYRIDE row after Weapons and every custom category.
static __declspec(naked) void a_TuneGroups_ShopActionPaginationGate()
{
    __asm
    {
        pushfd
        pushad
        call TuneGroups_ShouldBuildNativeShopRootAction
        mov dword ptr [esp + 1Ch], eax
        popad
        popfd
        test eax, eax
        jz skip_native_action

        // Replay the original seven-byte CMP at 0x530CA4. Its flags are
        // consumed by the untouched native JNE at 0x530CAB.
        cmp byte ptr ds:[078ED10h], 2
        push 0530CABh
        retn

    skip_native_action:
        // Skip only the native action append; continue at the original
        // row-render call. The category rows and handlers remain untouched.
        push 0530E3Eh
        retn
    }
}

static __declspec(naked) void a_TuneGroups_BuildPageHook()
{
    __asm
    {
        pushfd
        pushad
        call TuneGroups_BuildCustomPageContent
        mov dword ptr [esp + 1Ch], eax
        popad
        popfd
        test eax, eax
        jnz custom_page

        // Original five-byte instruction at 0x53090E.
        mov eax, dword ptr ds:[078ED14h]
        push 0530913h
        retn

    custom_page:
        // 0x530E3E is the original shared exit from sub_530880: it renders
        // the rows via sub_52EC40 and performs the normal cursor fallback.
        // Do not fall through the vanilla category switch for unknown IDs.
        push 0530E3Eh
        retn
    }
}

static void XTuneGroups_InstallGarageHooks()
{
    // Insert .grp categories into the native root dispatch sequence at their
    // listIndex and paginate the combined list. Career Shop's original native
    // buy/sell branch is gated at its own entry (0x530CA4), so it is appended
    // by vanilla only on the final logical page, after Weapons and all groups.
    // The original 0x530E3E renderer CALL is no longer intercepted.
    injector::MakeJMP(0x53098F, a_TuneGroups_RootCategoryCount, true);
    injector::MakeJMP(0x5309A6, a_TuneGroups_RootCategoryDispatch, true);
    injector::MakeJMP(0x53090E, a_TuneGroups_BuildPageHook, true);
    injector::MakeJMP(0x530CA4, a_TuneGroups_ShopActionPaginationGate, true);
}

void XTuneGroups_InstallDataHooks()
{
    injector::MakeJMP(0x68FB40, a_TuneGroups_CountXShopHook, true);
    injector::MakeJMP(0x6903F5, a_TuneGroups_PerCarShopParserHook, true);
    injector::MakeJMP(0x69206B, a_TuneGroups_UnknownArticleTypeHook, true);
    // Remove dependencies temporarily before either native preview path,
    // synchronize the mirror before the rollback snapshot, and restore the
    // groups after native cancel. Confirmed installs commit at 0x533998
    // (Career Shop) and 0x534077 (regular Garage list).
    injector::MakeJMP(0x52DA90, a_TuneGroups_PreviewStartHook, true);
    injector::MakeJMP(0x53453C, a_TuneGroups_ShopPreviewPolicyHook, true);
    injector::MakeJMP(0x533998, a_TuneGroups_PurchaseApplyHook, true);
    injector::MakeJMP(0x534077, a_TuneGroups_GarageDirectInstallHook, true);
    injector::MakeJMP(0x52DF07, a_TuneGroups_GaragePreviewCancelReturnHook, true);
    injector::MakeJMP(0x5335F6, a_TuneGroups_ShopPreviewCancelReturnHook, true);
    // Custom groups select the native GeneralRotate camera animation when
    // custom vectors are enabled. Both native sub_510280 setter call sites
    // must be intercepted: sub_52E500 initializes the animation target, while
    // sub_537CF0 refreshes that target during page processing every frame.
    injector::MakeJMP(0x52E6DE, a_TuneGroups_CustomCameraHook, true);
    // Keep the GeneralRotate camera target update but suppress its native
    // front-wheel steering animation on custom .grp pages only.
    injector::MakeJMP(0x538031, a_TuneGroups_CustomCameraWheelSteeringFlagHook, true);
    injector::MakeJMP(0x538239, a_TuneGroups_CustomCameraPageProcessHook, true);
    // sub_537CF0/0x538239 updates camera-manager position/look-at targets;
    // it does not build the final view matrix. Apply the one native roll angle
    // to the actual camera object immediately before sub_5DFE50 consumes it.
    injector::MakeCALL(0x4A08A1, a_TuneGroups_CustomCameraMatrixCall, true);
    // Apply both native roll and native projection FOV to the final shop-camera
    // object immediately before its matrix builder runs.
    XTuneGroups_InstallGarageHooks();
}
