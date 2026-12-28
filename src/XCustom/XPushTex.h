#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "XPushTexPathPolicy.h"

// GameString and map accessors mirror the native helpers already used by XCarinfo.
static const char* __cdecl PushTex_GameStringCStr(void*);
static BOOL __cdecl PushTex_GameMapContains(void*, void*);
static void* __cdecl PushTex_GameMapGet(void*, void*, void*);

// Native Crashday texture/model APIs used by the model-material replacement path.
// The loader has a custom EAX/EDX/stack-float ABI and returns with RET 4.
extern "C" int __stdcall PushTexNativeLoadTexture(const char* textureName);
extern "C" int __stdcall PushTexNativeTextureExists(const char* localizedTextureName);
extern "C" void __stdcall PushTexNativeReleaseTexture(const char* rawTextureName);
extern "C" unsigned short __cdecl PushTexNativeReplaceMaterial(
    uintptr_t model, const char* sourceName, const char* replacementName);
extern "C" void __cdecl PushTexFlushPendingGarageShadowQueue();
extern "C" void PushTexGarageRenderQueueFlush();

namespace PushTexDetail
{

    struct Rule
    {
        std::string source;
        std::string replacement;
    };

    struct OwnerRules
    {
        uintptr_t owner = 0;
        std::vector<Rule> rules;
    };

    struct OwnerScope
    {
        uintptr_t owner = 0;
    };

    struct OwnerShadowReference
    {
        uintptr_t owner = 0;
        std::string textureName;
        unsigned short textureId = 0xFFFF;
        unsigned short sourceTextureId = 0xFFFF;
    };

    static SRWLOCK gLock = SRWLOCK_INIT;

    static std::vector<OwnerRules> gOwners;
    // The stock constructor always acquires sunshd.tga once. Shadow overrides
    // acquire one additional cache reference and release it from the matching
    // race destructor (0x44B958) or garage preview teardown (0x50FCC8/0x50FD98).
    static std::vector<OwnerShadowReference> gOwnerShadowReferences;
    // sub_4494A0 is shared by gameplay and the garage. Only the call from
    // sub_50F730 is a garage preview; keep that call context active through
    // the constructor epilogue so the secondary +0x758C sunshd layer is
    // replaced for this preview without misclassifying other car instances.
    static thread_local unsigned gGaragePreviewConstructorDepth = 0;
    // The garage quad functions receive a UI model wrapper, but their native
    // draw call has no CARSPEC argument. The preceding texture-lookup hooks
    // capture the exact owner from the native owner-view register so the
    // second draw pass can fetch its replacement without changing shadow.tga.
    static thread_local uintptr_t gGaragePreviewShadowOverlayOwner = 0;
    // The garage shadow submits two triangle descriptors in one sub_61AB30 call.
    // Each descriptor has a 0x48-byte stride; the second starts at +0x48.
    // sub_621F50 stores the a4 pointer in its queued command, so keep a full
    // aligned 0x90-byte copy alive until sub_623CF0 drains that command.
    alignas(16) static thread_local unsigned char gGarageShadowOverlayQuadBuffer[0x90]{};
    static thread_local bool gGarageShadowOverlayQuadPending = false;
    // sub_61AB30 is a __userpurge callee. The garage draw hook redirects its
    // native return address to a continuation so the first pass executes with
    // the original register set and the caller's exact stack arguments.
    static thread_local uintptr_t gGarageShadowOverlayReturnStack[16]{};
    static thread_local unsigned gGarageShadowOverlayReturnDepth = 0;
    static thread_local uintptr_t gCurrentOwner = 0;
    static thread_local OwnerScope gScopeStack[64]{};
    static thread_local unsigned gScopeDepth = 0;
    static thread_local unsigned gScopeOverflowDepth = 0;
    static std::string ReadOwnerCarFolder(uintptr_t owner);

    static OwnerRules* FindOwnerLocked(uintptr_t owner, bool create)
    {
        for (auto& entry : gOwners)
        {
            if (entry.owner == owner)
                return &entry;
        }
        if (!create)
            return nullptr;
        gOwners.push_back(OwnerRules{});
        gOwners.back().owner = owner;
        return &gOwners.back();
    }

    static void ClearOwner(uintptr_t owner)
    {
        if (!owner)
            return;
        AcquireSRWLockExclusive(&gLock);
        auto it = std::remove_if(gOwners.begin(), gOwners.end(), [owner](const OwnerRules& entry)
        {
            return entry.owner == owner;
        });
        gOwners.erase(it, gOwners.end());
        ReleaseSRWLockExclusive(&gLock);
    }

    static bool IsGaragePreviewConstructorActive()
    {
        return gGaragePreviewConstructorDepth != 0;
    }

    static std::string ReadMapString(uintptr_t map, const char* key)
    {
        if (!map || !key || !key[0])
            return {};

        alignas(4) BYTE keyObject[0x40]{};
        alignas(4) BYTE valueObject[0x40]{};
        NumPlate_GameStringInit(keyObject, key);
        if (!PushTex_GameMapContains(reinterpret_cast<void*>(map), keyObject))
        {
            NumPlate_GameStringDestroy(keyObject);
            return {};
        }

        // sub_677C00 returns the output GameString object, not its internal
        // storage. The game's native map callsite then dereferences its first DWORD.
        void* valueObjectResult = PushTex_GameMapGet(
            valueObject, reinterpret_cast<void*>(map), keyObject);
        const uintptr_t stringStorage = valueObjectResult
            ? *reinterpret_cast<const uintptr_t*>(valueObjectResult)
            : 0;

        std::string result;
        if (stringStorage >= 0x10000)
        {
            try
            {
                result = GetString(reinterpret_cast<void*>(stringStorage));
            }
            catch (...)
            {
                result.clear();
            }
        }

        NumPlate_GameStringDestroy(valueObject);
        NumPlate_GameStringDestroy(keyObject);
        return result;
    }

    static void RegisterKit(uintptr_t owner, uintptr_t detailMap, bool firstKit)
    {
        if (!owner || !detailMap)
            return;
        if (firstKit)
            ClearOwner(owner);

        std::vector<Rule> parsed;
        parsed.reserve(32);
        for (unsigned index = 1; index <= 32; ++index)
        {
            char sourceKey[16]{};
            char replacementKey[16]{};
            sprintf_s(sourceKey, sizeof(sourceKey), "pushtex%u", index);
            sprintf_s(replacementKey, sizeof(replacementKey), "repltex%u", index);

            std::string source = ReadMapString(detailMap, sourceKey);
            std::string replacement = ReadMapString(detailMap, replacementKey);
            if (source.empty() || replacement.empty())
                continue;
            if (!PushTexPathPolicy::IsSafeRelativeTexturePath(replacement) ||
                !PushTexPathPolicy::IsSupportedTextureExtension(replacement))
                continue;
            parsed.push_back({ std::move(source), std::move(replacement) });
        }
        AcquireSRWLockExclusive(&gLock);
        // Keep rules on the CARSPEC whose native installed-kit DetailString
        // supplied them. Different preview owners may share a car-folder name
        // while representing different active tuning selections; a rule from
        // one owner must never be copied to another owner by folder identity.
        OwnerRules* ownerRules = FindOwnerLocked(owner, true);
        if (ownerRules)
        {
            // Later installed kits on this same CARSPEC override earlier kits
            // for the same source texture.
            for (const Rule& rule : parsed)
            {
                const std::string sourceKey = PushTexPathPolicy::NormalizeSourceKey(rule.source);
                ownerRules->rules.erase(
                    std::remove_if(ownerRules->rules.begin(), ownerRules->rules.end(),
                        [&sourceKey](const Rule& oldRule)
                        {
                            return PushTexPathPolicy::NormalizeSourceKey(oldRule.source) == sourceKey;
                        }),
                    ownerRules->rules.end());
                ownerRules->rules.push_back(rule);
            }
        }
        ReleaseSRWLockExclusive(&gLock);
    }

    static int SelectedTuningCount(uintptr_t owner)
    {
        if (!owner)
            return 0;
        const uintptr_t tuningList = owner + 0x6824;
        int count = 0;
        __asm
        {
            push ebx
            push esi
            push edi
            mov eax, tuningList
            mov ecx, 0677EA0h
            call ecx
            mov count, eax
            pop edi
            pop esi
            pop ebx
        }
        return count;
    }

    static std::string ReadOwnerCarFolder(uintptr_t owner)
    {
        if (!owner)
            return {};
        const char* current = PushTex_GameStringCStr(
            reinterpret_cast<void*>(owner + 0x48B8));
        if (!current || !current[0])
            return {};
        try
        {
            return std::string(current);
        }
        catch (...)
        {
            return {};
        }
    }

    static std::string ReadGameRootDirectory()
    {
        char modulePath[MAX_PATH]{};
        const DWORD length = ::GetModuleFileNameA(nullptr, modulePath, MAX_PATH);
        if (!length || length >= MAX_PATH)
            return {};
        char* slash = strrchr(modulePath, '\\');
        if (!slash)
            return {};
        *slash = '\0';
        return PushTexPathPolicy::NormalizeSlashes(modulePath);
    }

    static bool HasNativeImage(const std::string& extensionlessPath)
    {
        if (extensionlessPath.empty() || extensionlessPath.size() >= MAX_PATH - 8)
            return false;
        const std::string dds = extensionlessPath + ".dds";
        if (TuneGroups_GameFileMissing(dds.c_str()) == 0)
            return true;
        const std::string tga = extensionlessPath + ".tga";
        return TuneGroups_GameFileMissing(tga.c_str()) == 0;
    }

    static std::string ReadNativeRendererDirectory()
    {
        const uintptr_t renderer = *reinterpret_cast<const volatile uintptr_t*>(0x007CF700);
        if (renderer < 0x10000)
            return {};
        const char* value = PushTex_GameStringCStr(reinterpret_cast<void*>(renderer + 0x30));
        if (!value || !value[0])
            return {};
        try
        {
            return PushTexPathPolicy::NormalizeSlashes(value);
        }
        catch (...)
        {
            return {};
        }
    }

    static bool IsAbsoluteDrivePath(const std::string& value)
    {
        return value.size() >= 3 && value[1] == ':' &&
            (value[2] == '/' || value[2] == '\\');
    }

    // sub_5E4D20 changes the process directory back to renderer+0x30 before
    // returning. Resolve the candidate relative to that native directory,
    // not merely to whatever transient CWD happened to be observed.
    static bool ResolveNativeTextureNameForRenderer(
        uintptr_t owner, const std::string& replacement, std::string& selectedName)
    {
        selectedName.clear();

        std::string nativeName;
        std::string unusedDds;
        std::string unusedTga;
        std::string unusedTex;
        PushTexPathPolicy::BuildNativeImageCandidates(
            replacement, nativeName, unusedDds, unusedTga, unusedTex);
        if (nativeName.empty() || nativeName.size() >= 220)
            return false;

        const std::string gameRoot = ReadGameRootDirectory();
        std::string rendererDirectory = ReadNativeRendererDirectory();
        const std::string carFolder = ReadOwnerCarFolder(owner);
        if (gameRoot.empty())
        {
            return false;
        }
        if (rendererDirectory.empty())
            rendererDirectory = ".";

        const std::string rendererAbsoluteDirectory = IsAbsoluteDrivePath(rendererDirectory)
            ? rendererDirectory
            : PushTexPathPolicy::JoinAbsoluteDirectory(gameRoot, rendererDirectory);
        const std::string carDirectory = PushTexPathPolicy::BuildCarTextureDirectory(carFolder);
        const std::string carAbsoluteDirectory = carDirectory.empty()
            ? std::string()
            : PushTexPathPolicy::JoinAbsoluteDirectory(gameRoot, carDirectory);
        const std::string sharedAbsoluteDirectory =
            PushTexPathPolicy::JoinAbsoluteDirectory(gameRoot, "TEXTURES");
        if (rendererAbsoluteDirectory.empty() || sharedAbsoluteDirectory.empty())
            return false;

        const std::string carRelativeDirectory = carAbsoluteDirectory.empty()
            ? std::string()
            : PushTexPathPolicy::BuildRelativeWindowsDirectoryPath(
                rendererAbsoluteDirectory, carAbsoluteDirectory);
        const std::string sharedRelativeDirectory =
            PushTexPathPolicy::BuildRelativeWindowsDirectoryPath(
                rendererAbsoluteDirectory, sharedAbsoluteDirectory);

        if (!carRelativeDirectory.empty() && !carAbsoluteDirectory.empty())
        {
            const std::string absoluteCandidate =
                PushTexPathPolicy::JoinAbsoluteDirectory(carAbsoluteDirectory, nativeName);
            if (HasNativeImage(absoluteCandidate))
            {
                selectedName = PushTexPathPolicy::BuildNativeLoaderInputName(
                    PushTexPathPolicy::JoinRelativePath(carRelativeDirectory, nativeName));

                return true;
            }
        }

        if (!sharedRelativeDirectory.empty())
        {
            const std::string absoluteCandidate =
                PushTexPathPolicy::JoinAbsoluteDirectory(sharedAbsoluteDirectory, nativeName);
            if (HasNativeImage(absoluteCandidate))
            {
                selectedName = PushTexPathPolicy::BuildNativeLoaderInputName(
                    PushTexPathPolicy::JoinRelativePath(sharedRelativeDirectory, nativeName));

                return true;
            }
        }

        return false;
    }

    // The stock transparent fallback belongs to the shared TEXTURES directory.
    // Unlike a pushtex replacement, it must not be shadowed by a coincidentally
    // named file in an individual car folder.
    static bool ResolveSharedNativeTextureNameForRenderer(
        const std::string& replacement, std::string& selectedName)
    {
        selectedName.clear();
        std::string nativeName;
        std::string unusedDds;
        std::string unusedTga;
        std::string unusedTex;
        PushTexPathPolicy::BuildNativeImageCandidates(
            replacement, nativeName, unusedDds, unusedTga, unusedTex);
        if (nativeName.empty() || nativeName.size() >= MAX_PATH - 8)
            return false;

        const std::string gameRoot = ReadGameRootDirectory();
        std::string rendererDirectory = ReadNativeRendererDirectory();
        if (gameRoot.empty())
            return false;
        if (rendererDirectory.empty())
            rendererDirectory = ".";

        const std::string rendererAbsoluteDirectory = IsAbsoluteDrivePath(rendererDirectory)
            ? rendererDirectory
            : PushTexPathPolicy::JoinAbsoluteDirectory(gameRoot, rendererDirectory);
        const std::string sharedAbsoluteDirectory =
            PushTexPathPolicy::JoinAbsoluteDirectory(gameRoot, "TEXTURES");
        if (rendererAbsoluteDirectory.empty() || sharedAbsoluteDirectory.empty())
            return false;

        const std::string sharedCandidate =
            PushTexPathPolicy::JoinAbsoluteDirectory(sharedAbsoluteDirectory, nativeName);
        if (!HasNativeImage(sharedCandidate))
            return false;

        const std::string sharedRelativeDirectory =
            PushTexPathPolicy::BuildRelativeWindowsDirectoryPath(
                rendererAbsoluteDirectory, sharedAbsoluteDirectory);
        if (sharedRelativeDirectory.empty())
            return false;

        selectedName = PushTexPathPolicy::BuildNativeLoaderInputName(
            PushTexPathPolicy::JoinRelativePath(sharedRelativeDirectory, nativeName));
        return !selectedName.empty() && selectedName.size() < MAX_PATH;
    }

    static std::string LocalizeNativeMaterialName(const std::string& value)
    {
        std::string result = value;
        const uintptr_t localizer = *reinterpret_cast<const volatile uintptr_t*>(0x007E3110);
        if (localizer < 0x10000)
            return result;
        const BYTE* table = reinterpret_cast<const BYTE*>(localizer + 0x748);
        for (char& ch : result)
            ch = static_cast<char>(table[static_cast<unsigned char>(ch)]);
        return result;
    }

    static std::string UnlocalizeNativeMaterialName(const std::string& value)
    {
        std::string result = value;
        const uintptr_t localizer = *reinterpret_cast<const volatile uintptr_t*>(0x007E3110);
        if (localizer < 0x10000)
            return result;
        const BYTE* table = reinterpret_cast<const BYTE*>(localizer + 0x748);
        for (char& ch : result)
        {
            const BYTE localized = static_cast<BYTE>(ch);
            if (table[localized] == localized)
                continue;
            bool found = false;
            for (unsigned candidate = 0; candidate < 256; ++candidate)
            {
                if (table[candidate] == localized)
                {
                    ch = static_cast<char>(candidate);
                    found = true;
                    break;
                }
            }
            if (!found)
                return {};
        }
        if (LocalizeNativeMaterialName(result) != value)
            return {};
        return result;
    }

    struct ModelMaterialName
    {
        std::string nativeSource;
        unsigned slots = 0;
    };

    static std::vector<ModelMaterialName> FindModelMaterialNames(
        uintptr_t owner, const std::string& source)
    {
        std::vector<ModelMaterialName> matches;
        if (!owner)
            return matches;
        const unsigned count = *reinterpret_cast<const volatile WORD*>(owner + 0x100);
        const uintptr_t entries = *reinterpret_cast<const volatile uintptr_t*>(owner + 0x104);
        if (count > 4096 || (count && entries < 0x10000))
        {
            return matches;
        }

        const std::string sourceKey = PushTexPathPolicy::NormalizeSourceKey(source);
        for (unsigned index = 0; index < count; ++index)
        {
            const char* stored = reinterpret_cast<const char*>(entries + index * 0x102);
            const void* terminator = memchr(stored, 0, 0x100);
            if (!terminator)
                continue;
            const std::string storedName(stored, static_cast<const char*>(terminator) - stored);
            if (storedName.empty())
                continue;

            std::string nativeSource = UnlocalizeNativeMaterialName(storedName);
            if (nativeSource.empty())
            {
                const std::string localizedRule = LocalizeNativeMaterialName(source);
                if (localizedRule == storedName)
                    nativeSource = source;
            }
            if (nativeSource.empty() ||
                PushTexPathPolicy::NormalizeSourceKey(nativeSource) != sourceKey)
                continue;

            auto existing = std::find_if(matches.begin(), matches.end(),
                [&nativeSource](const ModelMaterialName& item)
                { return item.nativeSource == nativeSource; });
            if (existing == matches.end())
                matches.push_back({ std::move(nativeSource), 1 });
            else
                ++existing->slots;
        }
        return matches;
    }

    static unsigned CountStoredModelMaterialName(uintptr_t owner, const std::string& storedName)
    {
        if (!owner)
            return 0;
        const unsigned count = *reinterpret_cast<const volatile WORD*>(owner + 0x100);
        const uintptr_t entries = *reinterpret_cast<const volatile uintptr_t*>(owner + 0x104);
        if (count > 4096 || (count && entries < 0x10000))
            return 0;
        unsigned matches = 0;
        for (unsigned index = 0; index < count; ++index)
        {
            const char* stored = reinterpret_cast<const char*>(entries + index * 0x102);
            const void* terminator = memchr(stored, 0, 0x100);
            if (terminator && storedName == std::string(
                    stored, static_cast<const char*>(terminator) - stored))
                ++matches;
        }
        return matches;
    }

    static std::vector<Rule> CopyOwnerRules(uintptr_t owner)
    {
        std::vector<Rule> rules;
        AcquireSRWLockShared(&gLock);
        try
        {
            const OwnerRules* ownerRules = FindOwnerLocked(owner, false);
            if (ownerRules)
                rules = ownerRules->rules;
        }
        catch (...)
        {
            ReleaseSRWLockShared(&gLock);
            throw;
        }
        ReleaseSRWLockShared(&gLock);
        return rules;
    }

    static std::vector<Rule> CopyOwnerShadowRules(uintptr_t owner)
    {
        // Shadow replacements follow the same lifetime/scope as the installed
        // kit rules parsed for this exact CARSPEC. Never fall back to another
        // owner's rules based only on a matching car-folder string.
        return CopyOwnerRules(owner);
    }

    // A race/setup owner can be processed after native tuning and again from
    // the constructor epilogue. Once +0x758C contains the replacement, recover
    // the original native sunshd ID before inheriting metadata on a second pass.
    static unsigned short ResolveOwnerShadowSourceId(
        uintptr_t owner, unsigned short candidateTextureId)
    {
        if (!owner || candidateTextureId == 0xFFFF)
            return candidateTextureId;

        unsigned short sourceTextureId = candidateTextureId;
        AcquireSRWLockShared(&gLock);
        for (const OwnerShadowReference& entry : gOwnerShadowReferences)
        {
            if (entry.owner == owner && entry.textureId == candidateTextureId &&
                entry.sourceTextureId != 0xFFFF)
            {
                sourceTextureId = entry.sourceTextureId;
                break;
            }
        }
        ReleaseSRWLockShared(&gLock);
        return sourceTextureId;
    }

    static void ApplyModelMaterialReplacement(
        uintptr_t owner,
        const std::vector<ModelMaterialName>& matches,
        const std::string& replacement)
    {
        if (!owner || matches.empty() || replacement.empty())
            return;

        std::string selectedName;
        if (!ResolveNativeTextureNameForRenderer(owner, replacement, selectedName) ||
            selectedName.empty() || selectedName.size() >= 0x100)
            return;

        const std::string localizedTarget = LocalizeNativeMaterialName(selectedName);
        for (const ModelMaterialName& match : matches)
        {
            unsigned acquiredReferences = 0;
            bool preloadSucceeded = true;

            // sub_60C970 releases the old texture once per matching
            // material-table row but does not AddRef the replacement. Acquire
            // one native reference per row before changing the material IDs.
            for (unsigned reference = 0; reference < match.slots; ++reference)
            {
                PushTexNativeLoadTexture(selectedName.c_str());
                if (!PushTexNativeTextureExists(localizedTarget.c_str()))
                {
                    preloadSucceeded = false;
                    break;
                }
                ++acquiredReferences;
            }

            if (!preloadSucceeded || acquiredReferences != match.slots)
            {
                for (unsigned release = 0; release < acquiredReferences; ++release)
                    PushTexNativeReleaseTexture(selectedName.c_str());
                continue;
            }

            const std::string localizedSource = LocalizeNativeMaterialName(match.nativeSource);
            const unsigned beforeSource = CountStoredModelMaterialName(owner, localizedSource);
            PushTexNativeReplaceMaterial(
                owner, match.nativeSource.c_str(), selectedName.c_str());
            const unsigned afterSource = CountStoredModelMaterialName(owner, localizedSource);
            const unsigned changed = beforeSource >= afterSource ? beforeSource - afterSource : 0;

            // If the native API changed fewer rows than expected, drop the
            // extra references acquired for rows that remain untouched.
            if (changed < acquiredReferences)
            {
                for (unsigned release = changed; release < acquiredReferences; ++release)
                    PushTexNativeReleaseTexture(selectedName.c_str());
            }
        }
    }

    static void ApplyOwnerMaterialReplacements(uintptr_t owner)
    {
        if (!owner)
            return;
        try
        {
            const std::vector<Rule> rules = CopyOwnerRules(owner);
            for (const Rule& rule : rules)
            {
                // sunshd.tga is not a PolyObj material-table row in Crashday.
                // Its texture ID is stored in owner+0x758C and is substituted
                // separately by ApplyOwnerShadowTexture below.
                if (PushTexPathPolicy::IsSharedCarShadowSource(rule.source))
                    continue;

                ApplyModelMaterialReplacement(
                    owner, FindModelMaterialNames(owner, rule.source), rule.replacement);
            }
        }
        catch (...)
        {
        }
    }

    // A pushtex/repltex rule for sunshd.tga must inherit the alpha semantics
    // of the actual native sunshd resource (owner+0x758C). The projected
    // shadow.tga texture lives separately at +0x7338 and is not the source
    // material whose blend mode belongs to the sunshd replacement.
    //
    // The native image loader can report the replacement CBM without its
    // alpha flag even for a replacement intended to stand in for sunshd.tga.
    // Mirror the original sunshd CBM flag and renderer mode onto the per-car
    // replacement only. Never read alpha metadata from garage shadow.tga.
    static bool PrepareOwnerShadowTextureAlphaMode(
        unsigned short sourceSunshdTextureId,
        unsigned short replacementTextureId)
    {
        if (sourceSunshdTextureId >= 0x400 || replacementTextureId >= 0x400)
        {
            return false;
        }

        const uintptr_t renderer =
            *reinterpret_cast<volatile const uintptr_t*>(0x007CF700);
        if (renderer < 0x10000)
        {
            return false;
        }

        const uintptr_t sourceDescriptor = renderer + 0x1CCu * sourceSunshdTextureId;
        const uintptr_t replacementDescriptor = renderer + 0x1CCu * replacementTextureId;
        const bool sourceUsed =
            *reinterpret_cast<volatile const BYTE*>(sourceDescriptor + 0xD39C) != 0;
        const bool replacementUsed =
            *reinterpret_cast<volatile const BYTE*>(replacementDescriptor + 0xD39C) != 0;
        if (!sourceUsed || !replacementUsed)
        {
            return false;
        }

        const uintptr_t sourceCbm =
            *reinterpret_cast<volatile const uintptr_t*>(sourceDescriptor + 0xD3B4);
        const uintptr_t replacementCbm =
            *reinterpret_cast<volatile const uintptr_t*>(replacementDescriptor + 0xD3B4);
        if (sourceCbm < 0x10000 || sourceCbm >= 0x80000000 ||
            replacementCbm < 0x10000 || replacementCbm >= 0x80000000)
        {
            return false;
        }

        const DWORD sourceRenderMode =
            *reinterpret_cast<volatile const DWORD*>(sourceDescriptor + 0xD3BC);
        const DWORD sourceHasAlpha =
            *reinterpret_cast<volatile const DWORD*>(sourceCbm + 0x320);
        const DWORD previousReplacementMode =
            *reinterpret_cast<volatile const DWORD*>(replacementDescriptor + 0xD3BC);
        const DWORD previousReplacementHasAlpha =
            *reinterpret_cast<volatile const DWORD*>(replacementCbm + 0x320);

        // sunshd.tga is the semantic source for this rule. If its native CBM
        // does not advertise alpha, do not invent a mode; leave the native
        // shadow intact and leave the native replacement metadata unchanged.
        if (!sourceHasAlpha)
        {
            return false;
        }

        *reinterpret_cast<volatile DWORD*>(replacementCbm + 0x320) = sourceHasAlpha;
        *reinterpret_cast<volatile DWORD*>(replacementDescriptor + 0xD3BC) = sourceRenderMode;

        const DWORD finalReplacementMode =
            *reinterpret_cast<volatile const DWORD*>(replacementDescriptor + 0xD3BC);
        const DWORD finalReplacementHasAlpha =
            *reinterpret_cast<volatile const DWORD*>(replacementCbm + 0x320);
        return finalReplacementMode == sourceRenderMode &&
            finalReplacementHasAlpha == sourceHasAlpha;
    }

    static bool ValidateOwnerShadowTextureNativeAlphaMode(
        unsigned short replacementTextureId)
    {
        if (replacementTextureId >= 0x400)
        {
            return false;
        }

        const uintptr_t renderer =
            *reinterpret_cast<volatile const uintptr_t*>(0x007CF700);
        if (renderer < 0x10000)
        {
            return false;
        }

        const uintptr_t replacementDescriptor =
            renderer + 0x1CCu * replacementTextureId;
        const bool replacementUsed =
            *reinterpret_cast<volatile const BYTE*>(replacementDescriptor + 0xD39C) != 0;
        if (!replacementUsed)
        {
            return false;
        }

        const uintptr_t replacementCbm =
            *reinterpret_cast<volatile const uintptr_t*>(replacementDescriptor + 0xD3B4);
        if (replacementCbm < 0x10000 || replacementCbm >= 0x80000000)
        {
            return false;
        }

        const DWORD nativeRenderMode =
            *reinterpret_cast<volatile const DWORD*>(replacementDescriptor + 0xD3BC);
        const DWORD nativeHasAlpha =
            *reinterpret_cast<volatile const DWORD*>(replacementCbm + 0x320);
        const DWORD expectedNativeMode = nativeHasAlpha ? 2u : 1u;

        // sub_5E5D50/sub_5E5DF0 run as part of sub_5E4D20. A mismatch means
        // the native texture setup did not complete as expected; don't feed
        // an unverified descriptor to the projected-shadow renderer.
        return nativeRenderMode == expectedNativeMode;
    }

    static bool TryAcquireOwnerShadowTexture(
        uintptr_t owner,
        const std::string& replacement,
        bool sharedOnly,
        unsigned short sourceShadowTextureId,
        bool inheritSunshdAlphaMetadata,
        std::string& selectedName,
        unsigned short& textureId)
    {
        selectedName.clear();
        textureId = 0xFFFF;

        const bool resolved = sharedOnly
            ? ResolveSharedNativeTextureNameForRenderer(replacement, selectedName)
            : ResolveNativeTextureNameForRenderer(owner, replacement, selectedName);
        if (!resolved || selectedName.empty() || selectedName.size() >= MAX_PATH)
        {
            return false;
        }

        const int loadedId = PushTexNativeLoadTexture(selectedName.c_str());
        if (loadedId < 0 || loadedId > 0xFFFF || loadedId == 0xFFFF)
        {
            return false;
        }

        textureId = static_cast<unsigned short>(loadedId);
        const bool metadataReady = inheritSunshdAlphaMetadata
            ? PrepareOwnerShadowTextureAlphaMode(sourceShadowTextureId, textureId)
            : ValidateOwnerShadowTextureNativeAlphaMode(textureId);
        if (!metadataReady)
        {
            PushTexNativeReleaseTexture(selectedName.c_str());
            selectedName.clear();
            textureId = 0xFFFF;
            return false;
        }
        return true;
    }

    static bool StoreOwnerShadowReference(
        uintptr_t owner, const std::string& textureName, unsigned short textureId,
        unsigned short sourceTextureId, std::string& previousName)
    {
        previousName.clear();
        if (!owner || textureName.empty())
            return false;

        bool lockHeld = false;
        try
        {
            std::string replacementCopy = textureName;
            std::string oldName;
            AcquireSRWLockExclusive(&gLock);
            lockHeld = true;
            auto it = std::find_if(gOwnerShadowReferences.begin(), gOwnerShadowReferences.end(),
                [owner](const OwnerShadowReference& entry) { return entry.owner == owner; });
            if (it == gOwnerShadowReferences.end())
            {
                gOwnerShadowReferences.push_back({
                    owner, std::move(replacementCopy), textureId, sourceTextureId });
            }
            else
            {
                oldName.swap(it->textureName);
                it->textureName.swap(replacementCopy);
                it->textureId = textureId;
                it->sourceTextureId = sourceTextureId;
            }
            ReleaseSRWLockExclusive(&gLock);
            lockHeld = false;
            previousName.swap(oldName);
            return true;
        }
        catch (...)
        {
            if (lockHeld)
                ReleaseSRWLockExclusive(&gLock);
            return false;
        }
    }

    static void ApplyOwnerShadowTexture(
        uintptr_t owner,
        unsigned short sourceShadowTextureId = 0xFFFF,
        bool writeSunshdField = true)
    {
        if (!owner)
            return;
        // The native renderer has two distinct per-CARSPEC shadow resources:
        // +0x7338 is loaded from the projected-quad name at +0x49F4 (shadow.tga),
        // while +0x758C is the independent sunshd.tga layer copied by the native
        // draw builders into descriptor +0x108. Replace only +0x758C; the
        // projected shadow.tga resource remains native and unchanged.
        if (sourceShadowTextureId == 0xFFFF)
            sourceShadowTextureId =
                *reinterpret_cast<volatile const unsigned short*>(owner + 0x758C);
        sourceShadowTextureId = ResolveOwnerShadowSourceId(owner, sourceShadowTextureId);
        if (sourceShadowTextureId >= 0x400)
        {
            return;
        }
        try
        {
            const std::vector<Rule> rules = CopyOwnerShadowRules(owner);
            const auto shadowRule = std::find_if(rules.begin(), rules.end(),
                [](const Rule& rule)
                {
                    return PushTexPathPolicy::IsSharedCarShadowSource(rule.source);
                });

            std::string selectedName;
            unsigned short textureId = 0xFFFF;
            bool loaded = false;
            if (shadowRule != rules.end())
            {
                loaded = TryAcquireOwnerShadowTexture(
                    owner, shadowRule->replacement, false, sourceShadowTextureId,
                    true, selectedName, textureId);
            }

            // The stock game uses a shared texture-cache key for sunshd.tga.
            // Never rewrite that cache entry: acquire a unique car-local image
            // where configured, otherwise acquire the shared transp.tga image.
            if (!loaded)
            {
                loaded = TryAcquireOwnerShadowTexture(
                    owner, PushTexPathPolicy::DefaultCarShadowReplacement(),
                    true, sourceShadowTextureId, false, selectedName, textureId);
            }
            if (!loaded)
            {
                return; // Keep the native shadow ID if the required image is absent.
            }

            std::string previousName;
            if (!StoreOwnerShadowReference(
                owner, selectedName, textureId, sourceShadowTextureId, previousName))
            {
                PushTexNativeReleaseTexture(selectedName.c_str());
                return;
            }

            // Race draw builders copy owner+0x758C into descriptor +0x108.
            // Garage preview submits this same owner-local texture via the
            // optional garage overlay draw pass. Keep +0x7338 untouched so native
            // projected shadow.tga remains the first layer.
            if (writeSunshdField)
                *reinterpret_cast<volatile unsigned short*>(owner + 0x758C) = textureId;

            if (!previousName.empty())
                PushTexNativeReleaseTexture(previousName.c_str());
        }
        catch (...)
        {
        }
    }

    static void SetGaragePreviewShadowOverlayOwner(uintptr_t owner)
    {
        gGaragePreviewShadowOverlayOwner = owner >= 0x10000 ? owner : 0;
    }

    static unsigned short GetGaragePreviewShadowOverlayTextureId()
    {
        const uintptr_t owner = gGaragePreviewShadowOverlayOwner;
        unsigned short textureId = 0xFFFF;
        unsigned short fieldId = 0xFFFF;
        if (owner)
        {
            AcquireSRWLockShared(&gLock);
            const auto it = std::find_if(gOwnerShadowReferences.begin(), gOwnerShadowReferences.end(),
                [owner](const OwnerShadowReference& entry) { return entry.owner == owner; });
            if (it != gOwnerShadowReferences.end())
            {
                fieldId = *reinterpret_cast<volatile const unsigned short*>(owner + 0x758C);
                // Use only the still-live replacement attached to this CARSPEC.
                if (fieldId == it->textureId)
                    textureId = it->textureId;
            }
            ReleaseSRWLockShared(&gLock);
        }
        return textureId;
    }

    static uintptr_t PrepareGarageShadowOverlayQuad()
    {
        // The engine reuses both static triangle descriptors and this per-thread
        // overlay copy. Drain an older command before changing either buffer.
        if (gGarageShadowOverlayQuadPending)
            PushTexFlushPendingGarageShadowQueue();

        memcpy(gGarageShadowOverlayQuadBuffer,
            reinterpret_cast<const void*>(0x0078E630u), sizeof(gGarageShadowOverlayQuadBuffer));

        // Native sub_50EA30 builds triangle 0 at 0x78E630 and triangle 1 at
        // 0x78E678, then submits both with sub_61AB30(..., 2, 4, ...).
        // Keep each triangle's three white tint words in the matching record.
        volatile unsigned int* const tint0 =
            reinterpret_cast<volatile unsigned int*>(gGarageShadowOverlayQuadBuffer + 0x20u);
        volatile unsigned int* const tint1 =
            reinterpret_cast<volatile unsigned int*>(gGarageShadowOverlayQuadBuffer + 0x68u);
        for (unsigned i = 0; i < 3; ++i)
        {
            tint0[i] = 0x00FFFFFFu;
            tint1[i] = 0x00FFFFFFu;
        }

        return reinterpret_cast<uintptr_t>(gGarageShadowOverlayQuadBuffer);
    }

    static void MarkGarageShadowOverlayQuadPending()
    {
        gGarageShadowOverlayQuadPending = true;
    }

    static void CompleteGarageShadowOverlayQueue()
    {
        if (!gGarageShadowOverlayQuadPending)
            return;
        gGarageShadowOverlayQuadPending = false;
    }

    static void BeginGarageShadowOverlayDraw(uintptr_t callerReturn)
    {
        // A following garage object may overwrite 0x78E630. Force all commands
        // that reference the previous overlay copy/shared quad to complete first.
        if (gGarageShadowOverlayQuadPending)
            PushTexFlushPendingGarageShadowQueue();

        if (gGarageShadowOverlayReturnDepth < _countof(gGarageShadowOverlayReturnStack))
        {
            gGarageShadowOverlayReturnStack[gGarageShadowOverlayReturnDepth++] = callerReturn;
        }
        else
        {
            // Garage quad submission is not recursive in the native flow.
            // Keep the outermost slot valid rather than writing out of bounds.
            gGarageShadowOverlayReturnStack[_countof(gGarageShadowOverlayReturnStack) - 1] = callerReturn;
        }
    }

    static uintptr_t GetGarageShadowOverlayDrawReturn()
    {
        return gGarageShadowOverlayReturnDepth
            ? gGarageShadowOverlayReturnStack[gGarageShadowOverlayReturnDepth - 1]
            : 0;
    }

    static void EndGarageShadowOverlayDraw()
    {
        if (gGarageShadowOverlayReturnDepth)
            --gGarageShadowOverlayReturnDepth;
    }

    static void ReleaseOwnerShadowReference(uintptr_t owner)
    {
        if (!owner)
            return;
        if (gGarageShadowOverlayQuadPending)
            PushTexFlushPendingGarageShadowQueue();
        std::string textureName;
        unsigned short replacementTextureId = 0xFFFF;
        unsigned short sourceTextureId = 0xFFFF;
        bool lockHeld = false;
        try
        {
            AcquireSRWLockExclusive(&gLock);
            lockHeld = true;
            auto it = std::find_if(gOwnerShadowReferences.begin(), gOwnerShadowReferences.end(),
                [owner](const OwnerShadowReference& entry) { return entry.owner == owner; });
            if (it != gOwnerShadowReferences.end())
            {
                textureName.swap(it->textureName);
                replacementTextureId = it->textureId;
                sourceTextureId = it->sourceTextureId;
                gOwnerShadowReferences.erase(it);
            }
            ReleaseSRWLockExclusive(&gLock);
            lockHeld = false;
        }
        catch (...)
        {
            if (lockHeld)
                ReleaseSRWLockExclusive(&gLock);
            return;
        }

        // Restore the native ID before the game's own destructor releases
        // sunshd.tga by name. Do not overwrite a field changed by another path.
        if (replacementTextureId != 0xFFFF && sourceTextureId != 0xFFFF)
        {
            volatile unsigned short* const field =
                reinterpret_cast<volatile unsigned short*>(owner + 0x758C);
            const unsigned short current = *field;
            if (current == replacementTextureId)
            {
                *field = sourceTextureId;
            }
        }

        if (gGaragePreviewShadowOverlayOwner == owner)
            gGaragePreviewShadowOverlayOwner = 0;

        if (!textureName.empty())
        {
            PushTexNativeReleaseTexture(textureName.c_str());
        }
        ClearOwner(owner);
    }

}

extern "C" void __cdecl PushTexRegisterCurrentKit(
    uintptr_t owner, uintptr_t detailMap, int firstKit)
{
    PushTexDetail::RegisterKit(owner, detailMap, firstKit != 0);
}

extern "C" void __cdecl PushTexEnterCarSetup(uintptr_t owner)
{
    if (PushTexDetail::gScopeOverflowDepth)
    {
        ++PushTexDetail::gScopeOverflowDepth;
        return;
    }
    if (PushTexDetail::gScopeDepth >= _countof(PushTexDetail::gScopeStack))
    {
        PushTexDetail::gScopeOverflowDepth = 1;
        return;
    }

    if (owner && PushTexDetail::SelectedTuningCount(owner) == 0)
        PushTexDetail::ClearOwner(owner);

    PushTexDetail::gScopeStack[PushTexDetail::gScopeDepth].owner =
        PushTexDetail::gCurrentOwner;
    ++PushTexDetail::gScopeDepth;
    PushTexDetail::gCurrentOwner = owner;
}

extern "C" void __cdecl PushTexLeaveCarSetup()
{
    if (PushTexDetail::gScopeOverflowDepth)
    {
        --PushTexDetail::gScopeOverflowDepth;
        return;
    }
    if (PushTexDetail::gScopeDepth)
    {
        const uintptr_t leavingOwner = PushTexDetail::gCurrentOwner;
        PushTexDetail::ApplyOwnerMaterialReplacements(leavingOwner);
        if (PushTexDetail::IsGaragePreviewConstructorActive())
        {
            // Preserve the original sunshd ID for metadata inheritance. The
            // replacement is committed to +0x758C, the native secondary layer.
            const unsigned short sunshdTextureId =
                *reinterpret_cast<volatile const unsigned short*>(leavingOwner + 0x758C);
            PushTexDetail::ApplyOwnerShadowTexture(
                leavingOwner, sunshdTextureId, true);
        }
        else
        {
            PushTexDetail::ApplyOwnerShadowTexture(leavingOwner);
        }
        --PushTexDetail::gScopeDepth;
        PushTexDetail::gCurrentOwner =
            PushTexDetail::gScopeStack[PushTexDetail::gScopeDepth].owner;
    }
    else
    {
        PushTexDetail::gCurrentOwner = 0;
    }
}

extern "C" void __cdecl PushTexApplyGarageShadowAfterTuning(uintptr_t owner)
{
    if (!owner)
        return;
    // Replace the separate sunshd layer at +0x758C. Garage projected shadow
    // geometry continues using native shadow.tga from +0x7338.
    const unsigned short sunshdTextureId =
        *reinterpret_cast<volatile const unsigned short*>(owner + 0x758C);
    PushTexDetail::ApplyOwnerShadowTexture(owner, sunshdTextureId, true);
}

extern "C" void __cdecl PushTexApplyRaceShadowAfterTuning(uintptr_t owner);

extern "C" void __cdecl PushTexApplyFirstConstructorShadowAfterTuning(uintptr_t owner)
{
    // 0x4499F1 belongs to shared sub_4494A0. The caller at 0x50F78F wraps
    // only the garage's invocation in this thread-local context; other callers
    // must continue using the race sunshd field at +0x758C.
    if (PushTexDetail::IsGaragePreviewConstructorActive())
        PushTexApplyGarageShadowAfterTuning(owner);
    else
        PushTexApplyRaceShadowAfterTuning(owner);
}

extern "C" unsigned int __cdecl PushTexGetGarageShadowOverlayTextureId()
{
    return PushTexDetail::GetGaragePreviewShadowOverlayTextureId();
}

extern "C" uintptr_t __cdecl PushTexPrepareGarageShadowOverlayQuad()
{
    return PushTexDetail::PrepareGarageShadowOverlayQuad();
}

extern "C" void __cdecl PushTexMarkGarageShadowOverlayQuadPending()
{
    PushTexDetail::MarkGarageShadowOverlayQuadPending();
}

extern "C" void __cdecl PushTexCompleteGarageShadowOverlayQueue()
{
    PushTexDetail::CompleteGarageShadowOverlayQueue();
}

extern "C" void __cdecl PushTexCaptureGarageShadowOwner(uintptr_t owner)
{
    PushTexDetail::SetGaragePreviewShadowOverlayOwner(owner);
}

extern "C" void __cdecl PushTexBeginGarageShadowOverlayDraw(uintptr_t callerReturn)
{
    PushTexDetail::BeginGarageShadowOverlayDraw(callerReturn);
}

extern "C" uintptr_t __cdecl PushTexGetGarageShadowOverlayDrawReturn()
{
    return PushTexDetail::GetGarageShadowOverlayDrawReturn();
}

extern "C" void __cdecl PushTexEndGarageShadowOverlayDraw()
{
    PushTexDetail::EndGarageShadowOverlayDraw();
}

extern "C" void __cdecl PushTexBeginGaragePreviewConstructor()
{
    ++PushTexDetail::gGaragePreviewConstructorDepth;
}

extern "C" void __cdecl PushTexEndGaragePreviewConstructor()
{
    if (PushTexDetail::gGaragePreviewConstructorDepth)
        --PushTexDetail::gGaragePreviewConstructorDepth;
}

extern "C" void __cdecl PushTexApplyRaceShadowAfterTuning(uintptr_t owner)
{
    // Race rendering consumes the true shared sunshd.tga ID in +0x758C.
    // Preserve its native descriptor semantics and replace that field only.
    PushTexDetail::ApplyOwnerShadowTexture(owner);
}

static __declspec(naked) const char* __cdecl PushTex_GameStringCStr(void*)
{
    __asm
    {
        push ebx
        mov eax, [esp + 8]
        xor edx, edx
        mov ecx, 0695B53h
        call ecx
        pop ebx
        ret
    }
}

static __declspec(naked) BOOL __cdecl PushTex_GameMapContains(void*, void*)
{
    __asm
    {
        push ebx
        mov eax, [esp + 8]
        mov edx, [esp + 0Ch]
        mov ecx, 0676250h
        call ecx
        movzx eax, al
        pop ebx
        ret
    }
}

static __declspec(naked) void* __cdecl PushTex_GameMapGet(void*, void*, void*)
{
    __asm
    {
        push ebx
        mov eax, [esp + 8]
        mov edx, [esp + 0Ch]
        mov ebx, [esp + 10h]
        mov ecx, 0677C00h
        call ecx
        pop ebx
        ret
    }
}

// The original functions use custom x86 register ABIs. These bridges call
// them directly without patching any global resource-manager entrypoint.
static DWORD gPushTexNativeTextureLoadAddress = 0x005E4D20;

extern "C" __declspec(naked) int __stdcall PushTexNativeLoadTexture(const char*)
{
    __asm
    {
        // Keep the original float directly after the native return address.
        // A PUSH of any saved register here would make RET 4 consume that register.
        mov edx, dword ptr [esp + 4]  // stdcall path argument
        mov eax, dword ptr ds:[007CF700h]
        push 0                        // native float argument; sub_5E4D20 RET 4 consumes it
        call dword ptr [gPushTexNativeTextureLoadAddress]
        ret 4
    }
}

extern "C" __declspec(naked) int __stdcall PushTexNativeTextureExists(const char*)
{
    __asm
    {
        push esi
        mov edx, dword ptr [esp + 8]  // already-localized texture-manager cache key
        mov esi, 005E7080h            // this helper consumes only EDX and uses the global cache map
        call esi                      // EDX=localized key; native helper uses the global cache map
        movzx eax, al
        pop esi
        ret 4
    }
}

extern "C" __declspec(naked) void __stdcall PushTexNativeReleaseTexture(const char*)
{
    __asm
    {
        push esi
        mov edx, dword ptr [esp + 8]  // raw name; sub_5E6CE0 applies the native CharMap
        mov eax, dword ptr ds:[007CF700h] // verified native ABI: renderer in EAX, name in EDX
        mov esi, 005E6CE0h
        call esi                      // release exactly one native texture reference
        pop esi
        ret 4
    }
}

// The x86 naked garage draw trampoline is implemented in a dedicated .cpp TU
// so MSVC always parses it as a free function (not in any including class scope).
extern "C" void PushTexGarageShadowQuadOverlayDraw();

// Preserve the native shadow.tga lookup while recording the exact CARSPEC
// for the immediately following draw call. The owner view is passed in EDI
// by sub_50EA30 and in ESI by sub_50F05D; both are owner+0x48C8.
extern "C" __declspec(naked) unsigned short PushTexGarageShadowTextureLookupCapture_50EE60()
{
    __asm
    {
        sub esp, 06Ch
        fnsave [esp]
        pushad
        mov eax, dword ptr [esp]
        sub eax, 048C8h
        push eax
        call PushTexCaptureGarageShadowOwner
        add esp, 4
        mov edx, dword ptr [esp + 014h]
        mov eax, dword ptr ds:[007CF700h]
        mov ecx, 005E70A0h
        call ecx
        mov dword ptr [esp + 01Ch], eax
        popad
        frstor [esp]
        add esp, 06Ch
        ret
    }
}

extern "C" __declspec(naked) unsigned short PushTexGarageShadowTextureLookupCapture_50F4A5()
{
    __asm
    {
        sub esp, 06Ch
        fnsave [esp]
        pushad
        mov eax, dword ptr [esp + 4]
        sub eax, 048C8h
        push eax
        call PushTexCaptureGarageShadowOwner
        add esp, 4
        mov edx, dword ptr [esp + 014h]
        mov eax, dword ptr ds:[007CF700h]
        mov ecx, 005E70A0h
        call ecx
        mov dword ptr [esp + 01Ch], eax
        popad
        frstor [esp]
        add esp, 06Ch
        ret
    }
}

extern "C" void __cdecl PushTexReleaseOwnerShadowReference(uintptr_t owner)
{
    PushTexDetail::ReleaseOwnerShadowReference(owner);
}

// Garage preview teardown has two native paths. Both pass the original
// owner+0x48C8+0x12C name to sub_5E6CE0; recover the owner from that exact
// pointer (0x49F4 displacement) and release the additional owner-local ref.
extern "C" __declspec(naked) void PushTexGaragePreviewShadowRelease_50FCC8()
{
    __asm
    {
        pushfd
        pushad
        sub esp, 06Ch
        fnsave [esp]
        mov eax, dword ptr [esp + 080h] // saved EDX = owner + 0x49F4
        sub eax, 049F4h
        push eax
        call PushTexReleaseOwnerShadowReference
        add esp, 4
        frstor [esp]
        add esp, 06Ch
        popad
        popfd
        push esi
        mov esi, 005E6CE0h
        call esi
        pop esi
        ret
    }
}

extern "C" __declspec(naked) void PushTexGaragePreviewShadowRelease_50FD98()
{
    __asm
    {
        pushfd
        pushad
        sub esp, 06Ch
        fnsave [esp]
        mov eax, dword ptr [esp + 080h] // saved EDX = owner + 0x49F4
        sub eax, 049F4h
        push eax
        call PushTexReleaseOwnerShadowReference
        add esp, 4
        frstor [esp]
        add esp, 06Ch
        popad
        popfd
        push esi
        mov esi, 005E6CE0h
        call esi
        pop esi
        ret
    }
}

// sub_50F730 is the garage-only caller of the shared sub_4494A0 constructor.
// Wrap its call site (0x50F78F) to keep a TLS context active until the entire
// constructor returns. The wrapped native function performs its own stack-arg
// cleanup, so this trampoline returns normally without an extra RET immediate.
static DWORD gPushTexNativeGaragePreviewConstructorAddress = 0x004494A0;

extern "C" __declspec(naked) void PushTexGaragePreviewConstructorCall_50F78F()
{
    __asm
    {
        pushfd
        pushad
        call PushTexBeginGaragePreviewConstructor
        popad
        popfd
        call dword ptr [gPushTexNativeGaragePreviewConstructorAddress]
        pushfd
        pushad
        call PushTexEndGaragePreviewConstructor
        popad
        popfd
        ret
    }
}

// sub_463730 is an EAX-only __usercall (no stack arguments; plain RET).
// Preserve the incoming register context and original stack layout for the
// native call. Save EAX below the native return address, call the game first,
// then invoke PushTex only after the full installed-kit parser has returned.
static DWORD gPushTexNativeCarTuningParserAddress = 0x00463730;

extern "C" __declspec(naked) void PushTexAfterNativeCarTuning_4499F1()
{
    __asm
    {
        push eax                         // save CD3DCAROBJECT owner; EAX remains unchanged
        call dword ptr [gPushTexNativeCarTuningParserAddress]
        sub esp, 06Ch                    // preserve native x87 state across C++ helper
        fnsave [esp]
        pushfd                           // preserve native return flags
        pushad                           // preserve native return registers
        mov eax, dword ptr [esp + 090h]  // saved owner: 0x6C FPU + 4 flags + 0x20 PUSHAD
        push eax
        call PushTexApplyFirstConstructorShadowAfterTuning
        add esp, 4
        popad
        popfd
        frstor [esp]
        add esp, 06Ch
        add esp, 4                       // discard saved owner
        ret
    }
}

extern "C" __declspec(naked) void PushTexAfterNativeCarTuning_44AAD9()
{
    __asm
    {
        push eax
        call dword ptr [gPushTexNativeCarTuningParserAddress]
        sub esp, 06Ch
        fnsave [esp]
        pushfd
        pushad
        mov eax, dword ptr [esp + 090h]
        push eax
        call PushTexApplyRaceShadowAfterTuning
        add esp, 4
        popad
        popfd
        frstor [esp]
        add esp, 06Ch
        add esp, 4
        ret
    }
}

// Replaces the stock sub_5E6CE0("sunshd.tga") call at 0x44B958. At that
// exact point ECX still holds the car-spec owner. Release its additional
// owner-local texture reference, then perform the original stock release.
extern "C" __declspec(naked) void PushTexCarShadowDestructorHook()
{
    __asm
    {
        pushfd
        pushad
        push ecx
        call PushTexReleaseOwnerShadowReference
        add esp, 4
        popad
        popfd

        // Replay the original call's EAX/EDX inputs unchanged.
        push esi
        mov esi, 005E6CE0h
        call esi
        pop esi
        ret
    }
}

extern "C" __declspec(naked) unsigned short __cdecl PushTexNativeReplaceMaterial(
    uintptr_t, const char*, const char*)
{
    __asm
    {
        push ebx                      // sub_60C970 consumes replacement in EBX and clobbers it
        push esi
        mov eax, dword ptr [esp + 0Ch]// PolyObj / model (original arg1)
        mov edx, dword ptr [esp + 10h]// exact source material name (original arg2)
        mov ebx, dword ptr [esp + 14h]// loaded replacement resource name (original arg3)
        mov esi, 0060C970h
        call esi
        pop esi
        pop ebx
        ret                           // caller cleans the three cdecl arguments
    }
}

