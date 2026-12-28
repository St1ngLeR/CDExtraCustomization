uintptr_t gOriginalCarSetup = 0x44CDD0;
uintptr_t gOriginalTextureLookup = 0x5E7860;
uintptr_t gOriginalRenderMesh = 0x5E8B30;
uintptr_t gOriginalMaterialSubmit = 0x6134E0;

static SRWLOCK gColorEffectLock = SRWLOCK_INIT;
struct ColorEffectEntry
{
    bool used = false;
    bool attempted = false;
    uint32_t color1 = 0;
    uint32_t color2 = 0;
    uintptr_t effect = 0;
};
static ColorEffectEntry gColorEffects[32]{};
static uintptr_t gSubmitReturnStack[64]{};
static unsigned gSubmitReturnDepth = 0;
static uintptr_t gSubmitReturnAddressForStub = 0;

struct OwnerRecord
{
    uintptr_t owner;
    uint32_t color1;
    uint32_t color2;
    uint16_t targets[64];
    uint16_t targetCount;
};

struct RenderContext
{
    uintptr_t previousOwner;
    uintptr_t previousMesh;
};

OwnerRecord gOwners[64]{};
SRWLOCK gOwnerLock = SRWLOCK_INIT;
thread_local RenderContext gContextStack[64]{};
thread_local unsigned gContextDepth = 0;
thread_local unsigned gContextOverflow = 0;
thread_local uintptr_t gCurrentOwner = 0;
thread_local uintptr_t gCurrentMesh = 0;

struct FlipEffectSwapState
{
    bool active = false;
    uintptr_t renderer = 0;
    uint32_t originalRendererEnvmapEffect = 0;
    uint32_t originalRendererBaseEffect = 0;
    uintptr_t baseEffectOffset = 0;
    uint8_t originalCacheFlags = 0;
    uint8_t cacheBytes[0x15C]{};
};
thread_local FlipEffectSwapState gSwapState{};

bool IsFlipflopCar(uintptr_t owner)
{
    uint8_t enabled = injector::ReadMemory<uint8_t>(owner + 0x68A4, true);
    if (!owner || !enabled)
        return false;
    return enabled != 0;
}

OwnerRecord* FindOwnerLocked(uintptr_t owner, bool create);

OwnerRecord* FindOwnerLocked(uintptr_t owner, bool create)
{
    OwnerRecord* freeSlot = nullptr;
    for (auto& record : gOwners)
    {
        if (record.owner == owner)
            return &record;
        if (!record.owner && !freeSlot)
            freeSlot = &record;
    }
    if (!create || !freeSlot)
        return nullptr;
    memset(freeSlot, 0, sizeof(*freeSlot));
    freeSlot->owner = owner;
    freeSlot->color1 = injector::ReadMemory<uint32_t>(owner + 0x68A8, true);
    freeSlot->color2 = injector::ReadMemory<uint32_t>(owner + 0x68AC, true);
    freeSlot->color1 &= 0x00FFFFFFu;
    freeSlot->color2 &= 0x00FFFFFFu;
    return freeSlot;
}

bool ContainsTarget(const OwnerRecord& record, uint16_t id)
{
    for (uint16_t i = 0; i < record.targetCount; ++i)
        if (record.targets[i] == id)
            return true;
    return false;
}

extern "C" void __cdecl FFResetOwnerMaterialTracking(uintptr_t owner)
{
    if (!owner)
        return;
    uint8_t enabled = injector::ReadMemory<uint8_t>(owner + 0x68A4, true);
    if (!enabled)
        return;

    uint32_t rawColor1 = 0, rawColor2 = 0;
    rawColor1 = injector::ReadMemory<uint32_t>(owner + 0x68A8, true);
    rawColor2 = injector::ReadMemory<uint32_t>(owner + 0x68AC, true);
    const uint32_t color1 = rawColor1 & 0x00FFFFFFu;
    const uint32_t color2 = rawColor2 & 0x00FFFFFFu;

    AcquireSRWLockExclusive(&gOwnerLock);
    OwnerRecord* record = FindOwnerLocked(owner, true);
    if (record)
    {
        record->color1 = color1;
        record->color2 = color2;
        record->targetCount = 0;
    }
    ReleaseSRWLockExclusive(&gOwnerLock);
}

extern "C" void __cdecl FFCaptureTargetMaterial(uintptr_t owner, uintptr_t modePointer)
{
    if (!owner)
        return;
    uint8_t enabled = injector::ReadMemory<uint8_t>(owner + 0x68A4, true);
    if (!enabled)
        return;

    uint32_t renderer = CDRender();
    if (!renderer || modePointer < renderer + 0xD3BC)
        return;
    const uintptr_t delta = modePointer - (renderer + 0xD3BC);
    if ((delta % 0x1CC) != 0)
        return;
    const uintptr_t materialIndexWide = delta / 0x1CC;
    if (materialIndexWide >= 0x400)
        return;
    const uint16_t materialId = static_cast<uint16_t>(materialIndexWide);

    AcquireSRWLockExclusive(&gOwnerLock);
    OwnerRecord* record = FindOwnerLocked(owner, true);
    if (record && record->targetCount < 64 && !ContainsTarget(*record, materialId))
        record->targets[record->targetCount++] = materialId;
    ReleaseSRWLockExclusive(&gOwnerLock);
}

extern "C" void __cdecl FFBeginRenderContext(uintptr_t mesh, uintptr_t owner)
{
    if (gContextOverflow || gContextDepth >= 64)
    {
        ++gContextOverflow;
        return;
    }
    gContextStack[gContextDepth++] = { gCurrentOwner, gCurrentMesh };
    gCurrentOwner = IsFlipflopCar(owner) ? owner : 0;
    gCurrentMesh = mesh;
}

extern "C" void __cdecl FFEndRenderContext()
{
    if (gContextOverflow)
    {
        --gContextOverflow;
        return;
    }
    if (!gContextDepth)
    {
        gCurrentOwner = 0;
        gCurrentMesh = 0;
        return;
    }
    const RenderContext previous = gContextStack[--gContextDepth];
    gCurrentOwner = previous.previousOwner;
    gCurrentMesh = previous.previousMesh;
}

extern "C" __declspec(naked) void FFHookCarSetupCall()
{
    __asm
    {
        pushad
        mov eax, dword ptr [esp+0x1C]
        push eax
        call FFResetOwnerMaterialTracking
        add esp, 0x4
        mov eax, dword ptr [esp+0x1C]
        push eax
        call PushTexEnterCarSetup
        add esp, 0x4
        popad
        // Keep the owner active after sub_44CDD0: the native car constructor
        // continues with child meshes and their materials. The matching scope
        // is closed by the corresponding constructor-epilogue hook.
        call dword ptr [gOriginalCarSetup]
        ret
    }
}

static DWORD gFFCarSetupReturn44A887Address = 0x0044B6C6;

extern "C" __declspec(naked) void FFHookCarSetupReturn_44A887()
{
    __asm
    {
        pushfd
        pushad
        call PushTexLeaveCarSetup
        popad
        popfd
        // Same native epilogue shape in sub_44A887.
        lea esp, [ebp + 82h]
        jmp dword ptr [gFFCarSetupReturn44A887Address]
    }
}

extern "C" __declspec(naked) void FFHookTextureMaterialLookup()
{
    __asm
    {
        push ebx
        push esi
        mov esi, edx
        call dword ptr [gOriginalTextureLookup]
        mov ebx, eax
        mov ecx, dword ptr [ebp+0x46]
        push ebx  
        push ecx 
        call FFCaptureTargetMaterial
        add esp, 0x8
        mov eax, ebx
        pop esi
        pop ebx
        ret
    }
}

extern "C" __declspec(naked) void FFHookRenderMesh()
{
    __asm
    {
        pushad
        mov eax, dword ptr [esp+0x14] 
        mov ecx, dword ptr [esp+0x1C]
        push eax
        push ecx
        call FFBeginRenderContext 
        add esp, 0x8
        popad

        call dword ptr [gOriginalRenderMesh]

        pushad
        call FFEndRenderContext
        popad
        ret
    }
}

static uintptr_t TryCreateEffect(uint32_t factory, const char* path)
{
    uint32_t vtable = injector::ReadMemory<uint32_t>(factory, true);
    uint32_t createAddress = injector::ReadMemory<uint32_t>(static_cast<uintptr_t>(vtable) + 0x30, true);
    if (!vtable || !createAddress)
        return 0;

    using CreateEffectFn = int (__stdcall*)(int, const char*, void*);
    uintptr_t effect = 0;
    __try
    {
        effect = reinterpret_cast<CreateEffectFn>(createAddress)(static_cast<int>(factory), path, reinterpret_cast<void*>(0x6EC3FE));
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        effect = 0;
    }
    return effect;
}

static bool GetGameShaderPaths(char* gameDir, size_t gameDirSize, char* sourceFx, size_t sourceFxSize,
                               uint32_t color1, uint32_t color2, char* variantFx, size_t variantFxSize)
{
    char gameExe[MAX_PATH]{};
    const DWORD length = GetModuleFileNameA(nullptr, gameExe, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return false;
    char* slash = strrchr(gameExe, '\\');
    char* forwardSlash = strrchr(gameExe, '/');
    if (!slash || (forwardSlash && forwardSlash > slash)) slash = forwardSlash;
    if (!slash) return false;
    *slash = '\0';
    if (strncpy_s(gameDir, gameDirSize, gameExe, _TRUNCATE) != 0) return false;
    if (_snprintf_s(sourceFx, sourceFxSize, _TRUNCATE, "%s\\shader\\flipflop.fx", gameDir) < 0) return false;
    if (_snprintf_s(variantFx, variantFxSize, _TRUNCATE, "%s\\shader\\flipflop_dyn_%06lX_%06lX.fx", gameDir,
                    (unsigned long)(color1 & 0xFFFFFFu), (unsigned long)(color2 & 0xFFFFFFu)) < 0) return false;
    return true;
}

static bool ReplaceColorDeclaration(std::string& source, const char* variable, uint32_t rgb)
{
    const std::string prefix = std::string("float4 ") + variable + " = float4(";
    const size_t begin = source.find(prefix);
    if (begin == std::string::npos) return false;
    const size_t end = source.find(';', begin);
    if (end == std::string::npos) return false;
    char declaration[192]{};
    const float r = static_cast<float>((rgb >> 16) & 0xFFu) / 255.0f;
    const float g = static_cast<float>((rgb >> 8) & 0xFFu) / 255.0f;
    const float b = static_cast<float>(rgb & 0xFFu) / 255.0f;
    if (_snprintf_s(declaration, sizeof(declaration), _TRUNCATE, "float4 %s = float4(%.9g, %.9g, %.9g, 1.0)", variable, r, g, b) < 0)
        return false;
    source.replace(begin, end - begin, declaration);
    return true;
}

static bool WriteDynamicShader(uint32_t color1, uint32_t color2, char* variantFx, size_t variantFxSize)
{
    char gameDir[MAX_PATH]{}, sourceFx[MAX_PATH]{};
    if (!GetGameShaderPaths(gameDir, sizeof(gameDir), sourceFx, sizeof(sourceFx),
                            color1, color2, variantFx, variantFxSize))
    {
        return false;
    }

    HANDLE input = CreateFileA(sourceFx, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (input == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(input, &size) || size.QuadPart <= 0 || size.QuadPart > 1024 * 1024)
    {
        CloseHandle(input);
        return false;
    }
    std::string source(static_cast<size_t>(size.QuadPart), '\0');
    DWORD bytesRead = 0;
    const BOOL readOk = ReadFile(input, &source[0], static_cast<DWORD>(source.size()), &bytesRead, nullptr);
    CloseHandle(input);
    if (!readOk || bytesRead != source.size())
    {
        return false;
    }
    if (!ReplaceColorDeclaration(source, "FlipFlopColor1", color1) ||
        !ReplaceColorDeclaration(source, "FlipFlopColor2", color2))
    {
        return false;
    }

    HANDLE output = CreateFileA(variantFx, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    DWORD bytesWritten = 0;
    const BOOL writeOk = WriteFile(output, source.data(), static_cast<DWORD>(source.size()), &bytesWritten, nullptr);
    FlushFileBuffers(output);
    CloseHandle(output);
    if (!writeOk || bytesWritten != source.size())
    {
        return false;
    }

    return true;
}

static uintptr_t CreateColorEffect(uint32_t factory, uint32_t color1, uint32_t color2)
{
    char gameDir[MAX_PATH]{}, sourceFx[MAX_PATH]{}, variantFx[MAX_PATH]{};
    if (!WriteDynamicShader(color1, color2, variantFx, sizeof(variantFx)))
    {
        return 0;
    }

    uintptr_t effect = TryCreateEffect(factory, variantFx);
    const BOOL deleted = DeleteFileA(variantFx);
    const DWORD deleteError = deleted ? ERROR_SUCCESS : GetLastError();
    const bool sourceClean = deleted || deleteError == ERROR_FILE_NOT_FOUND;

    if (!effect)
    {
        return 0;
    }

    uint32_t vtable = injector::ReadMemory<uint32_t>(effect, true);
    uint32_t getParameterAddress = injector::ReadMemory<uint32_t>(static_cast<uintptr_t>(vtable) + 0x14, true);
    if (!vtable || !getParameterAddress)
    {
        return 0;
    }

    using GetParameterFn = uint32_t (__stdcall*)(int, const char*);
    uint32_t c1 = 0, c2 = 0;
    __try
    {
        c1 = reinterpret_cast<GetParameterFn>(getParameterAddress)(static_cast<int>(effect), "FlipFlopColor1");
        c2 = reinterpret_cast<GetParameterFn>(getParameterAddress)(static_cast<int>(effect), "FlipFlopColor2");
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        c1 = c2 = 0;
    }

    if (!c1 || !c2)
    {
        return 0;
    }

    return effect;
}

static uintptr_t EnsureFlipEffectForColors(uint32_t color1, uint32_t color2)
{
    color1 &= 0x00FFFFFFu;
    color2 &= 0x00FFFFFFu;
    AcquireSRWLockExclusive(&gColorEffectLock);
    ColorEffectEntry* entry = nullptr;
    ColorEffectEntry* freeEntry = nullptr;
    for (auto& candidate : gColorEffects)
    {
        if (candidate.used && candidate.color1 == color1 && candidate.color2 == color2)
        {
            entry = &candidate;
            break;
        }
        if (!candidate.used && !freeEntry) freeEntry = &candidate;
    }
    if (!entry)
    {
        if (!freeEntry)
        {
            ReleaseSRWLockExclusive(&gColorEffectLock);
            return 0;
        }
        entry = freeEntry;
        entry->used = true;
        entry->color1 = color1;
        entry->color2 = color2;
    }
    if (entry->attempted)
    {
        const uintptr_t result = entry->effect;
        ReleaseSRWLockExclusive(&gColorEffectLock);
        return result;
    }
    entry->attempted = true;
    uint32_t factory = injector::ReadMemory<uint32_t>(0x7CF6FC, true);
    if (factory)
        entry->effect = CreateColorEffect(factory, color1, color2);
    const uintptr_t result = entry->effect;
    ReleaseSRWLockExclusive(&gColorEffectLock);
    return result;
}

extern "C" void __cdecl FFBeginFlipEffect(uint32_t materialIdRaw, uint32_t unk_bits)
{
    gSwapState.active = false;
    const uintptr_t owner = gCurrentOwner;
    const uint16_t materialId = static_cast<uint16_t>(materialIdRaw & 0xFFFFu);
    if (!owner || !gCurrentMesh || !IsFlipflopCar(owner))
    {
        return;
    }

    uint32_t color1 = 0, color2 = 0, renderer = 0, mode = 0xFFFFFFFFu;
    bool target = false;
    AcquireSRWLockShared(&gOwnerLock);
    OwnerRecord* record = FindOwnerLocked(owner, false);
    if (record)
    {
        target = ContainsTarget(*record, materialId);
        color1 = record->color1;
        color2 = record->color2;
    }
    ReleaseSRWLockShared(&gOwnerLock);
    if (!target)
    {
        return;
    }

    renderer = CDRender();
    if (!renderer || materialId >= 0x400)
    {
        return;
    }

	mode = injector::ReadMemory<uint32_t>(static_cast<uintptr_t>(renderer) + 0xD3BC + static_cast<uintptr_t>(materialId) * 0x1CC, true);
    if (!mode || mode != 4)
    {
        return;
    }

    const uintptr_t colorEffect = EnsureFlipEffectForColors(color1, color2);
    if (!colorEffect)
    {
        return;
    }

    float unk = 0.f;
    memcpy(&unk, &unk_bits, sizeof(unk));
    if (unk < 0.f)
        return;

    const uintptr_t envmapSlot = static_cast<uintptr_t>(renderer) + 0xD36C;
    const uintptr_t baseSlot = static_cast<uintptr_t>(renderer) + 0xD368;

    if (!injector::ReadMemoryRaw(envmapSlot, &gSwapState.originalRendererEnvmapEffect, sizeof(uint32_t), true) ||
        !injector::ReadMemoryRaw(baseSlot, &gSwapState.originalRendererBaseEffect, sizeof(uint32_t), true) ||
        !injector::ReadMemoryRaw(0x7DDEB0, gSwapState.cacheBytes, 0x15C, true) ||
        !injector::ReadMemoryRaw(0x7DE120, &gSwapState.originalCacheFlags, sizeof(gSwapState.originalCacheFlags), true))
    {
        return;
    }
    gSwapState.renderer = renderer;

    if (!injector::WriteMemory<uint32_t>(envmapSlot, colorEffect, true) ||
        !injector::WriteMemory<uint32_t>(baseSlot, colorEffect, true))
    {
        injector::WriteMemory<uint32_t>(envmapSlot, gSwapState.originalRendererEnvmapEffect, true);
        injector::WriteMemory<uint32_t>(baseSlot, gSwapState.originalRendererBaseEffect, true);
        return;
    }
    const uint8_t resetFlags = static_cast<uint8_t>(gSwapState.originalCacheFlags & ~(0x10u | 0x01u));
    if (!injector::WriteMemory<uint8_t>(0x7DE120, resetFlags, true))
    {
        injector::WriteMemory<uint32_t>(envmapSlot, gSwapState.originalRendererEnvmapEffect, true);
        injector::WriteMemory<uint32_t>(baseSlot, gSwapState.originalRendererBaseEffect, true);
        return;
    }
    gSwapState.active = true;
}

extern "C" void __cdecl FFEndFlipEffect()
{
    if (!gSwapState.active) return;
    const uintptr_t envmapSlot = gSwapState.renderer + 0xD36C;
    const uintptr_t baseSlot = gSwapState.renderer + 0xD368;
	injector::WriteMemory<uint32_t>(envmapSlot, gSwapState.originalRendererEnvmapEffect, true);
	injector::WriteMemory<uint32_t>(baseSlot, gSwapState.originalRendererBaseEffect, true);
	injector::WriteMemory<uint8_t>(0x7DE120, static_cast<uint8_t>(gSwapState.originalCacheFlags), true);
    injector::WriteMemoryRaw(0x7DDEB0, gSwapState.cacheBytes, 0x15C, true);
    gSwapState.active = false;
}

extern "C" void __cdecl FFPushSubmitReturnAddress(uintptr_t address)
{
    if (gSubmitReturnDepth < sizeof(gSubmitReturnStack) / sizeof(gSubmitReturnStack[0]))
    {
        gSubmitReturnStack[gSubmitReturnDepth++] = address;
    }
}

extern "C" void __cdecl FFPopSubmitReturnAddress()
{
    if (gSubmitReturnDepth)
    {
        gSubmitReturnAddressForStub = gSubmitReturnStack[--gSubmitReturnDepth];
    }
    else
    {
        gSubmitReturnAddressForStub = 0;
    }
}

extern "C" void FFMaterialSubmitReturnStub();

extern "C" __declspec(naked) void FFHookMaterialSubmit()
{
    __asm
    {
        pushfd
        pushad
        mov eax, dword ptr [esp+0x24]
        push eax
        call FFPushSubmitReturnAddress
        add esp, 0x4
        mov edx, dword ptr [esp+0x28]
        mov eax, dword ptr [esp+0x10]
        and eax, 0xFFFF
        push edx
        push eax
        call FFBeginFlipEffect
        add esp, 0x8
        popad
        popfd

        mov dword ptr [esp], offset FFMaterialSubmitReturnStub
        jmp dword ptr [gOriginalMaterialSubmit]
    }
}

extern "C" __declspec(naked) void FFMaterialSubmitReturnStub()
{
    __asm
    {
        pushfd
        pushad
        call FFEndFlipEffect
        call FFPopSubmitReturnAddress
        popad
        popfd
        push dword ptr [gSubmitReturnAddressForStub]
        ret
    }
}

void XFlipFlop()
{
    // The stock sub_44B760 destructor releases the shared sunshd.tga
    // reference at 0x44B958. Release the extra per-owner shadow reference
    // immediately before replaying that original release.
    injector::MakeCALL(0x44B958, PushTexCarShadowDestructorHook, true);
    // sub_4494A0 is shared by gameplay and garage callers. Only the call at
    // 0x50F78F from sub_50F730 is a garage preview; keep that context active
    // across construction. The projected shadow.tga remains in +0x7338;
    // the owner-local sunshd replacement is committed to +0x758C. Race draw
    // code consumes that field in secondary slot +0x108; garage rendering uses
    // the register-preserving two-triangle queued-copy continuation for the optional second pass. Restore +0x758C and release the
    // extra reference on both preview teardown paths.
    injector::MakeCALL(0x50F78F, PushTexGaragePreviewConstructorCall_50F78F, true);
    // Capture the exact CARSPEC owner at each native shadow.tga lookup without
    // changing its returned ID, then draw the same quad a second time with the
    // owner-local sunshd replacement when one exists.
    injector::MakeCALL(0x50EE60, PushTexGarageShadowTextureLookupCapture_50EE60, true);
    injector::MakeCALL(0x50F4A5, PushTexGarageShadowTextureLookupCapture_50F4A5, true);
    injector::MakeCALL(0x50EE89, PushTexGarageShadowQuadOverlayDraw, true);
    injector::MakeCALL(0x50F4CE, PushTexGarageShadowQuadOverlayDraw, true);
    // Mode-2 garage overlay calls retain their a4 vertex-record pointer in
    // the native render queue. Mark the private overlay copy reusable only
    // after these native sub_623CF0 call sites have drained the queue.
    injector::MakeCALL(0x50EE93, PushTexGarageRenderQueueFlush, true);
    injector::MakeCALL(0x5C1505, PushTexGarageRenderQueueFlush, true);
    injector::MakeCALL(0x5C16C0, PushTexGarageRenderQueueFlush, true);
    injector::MakeCALL(0x6385A7, PushTexGarageRenderQueueFlush, true);
    injector::MakeCALL(0x638ACE, PushTexGarageRenderQueueFlush, true);
    injector::MakeCALL(0x50FCC8, PushTexGaragePreviewShadowRelease_50FCC8, true);
    injector::MakeCALL(0x50FD98, PushTexGaragePreviewShadowRelease_50FD98, true);
    // Both native car-spec construction paths call sub_463730 after
    // sub_45F310 has loaded their shadow textures. The first path is shared;
    // its +0x4499F1 hook dispatches by the active 0x50F78F garage-call context.
    // The second constructor path at 0x44AAD9 uses the race +0x758C field.
    injector::MakeCALL(0x4499F1, PushTexAfterNativeCarTuning_4499F1, true);
    injector::MakeCALL(0x44AAD9, PushTexAfterNativeCarTuning_44AAD9, true);
    injector::MakeCALL(0x44A2B9, FFHookCarSetupCall, true);
    injector::MakeCALL(0x44B3A5, FFHookCarSetupCall, true);
    // The second constructor has no overlapping feature hook and closes its
    // scope here. The first constructor's 0x44A62D epilogue is already owned
    // by NitroColor's CarReadyHook; that hook performs PushTexLeaveCarSetup.
    injector::MakeCALL(0x44B6C0, FFHookCarSetupReturn_44A887, true);
    injector::MakeCALL(0x44D2F2, FFHookTextureMaterialLookup, true);
    injector::MakeCALL(0x601707, FFHookRenderMesh, true);
    injector::MakeCALL(0x601798, FFHookRenderMesh, true);
    injector::MakeCALL(0x5E8F37, FFHookMaterialSubmit, true);
}