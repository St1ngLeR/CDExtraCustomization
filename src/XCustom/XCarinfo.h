#include <array>
#include <cstdint>
#include <string>
#include "XDecalSlotsPolicy.h"
BYTE max_meshes = 32;	// 16 - default

void __declspec(naked) a_RegisterEngineIgnitionSound()
{
	__asm
	{
		pushad
		sub esp, 0x420

		lea edi, [esp]
		mov esi, 0x6B482D

	copy_ignition_prefix:
		mov al, byte ptr [esi]
		mov byte ptr [edi], al
		inc esi
		inc edi
		test al, al
		jnz copy_ignition_prefix
		dec edi

		mov eax, dword ptr [ebp+0x6A]
		lea esi, [eax+0x1CC]

	copy_ignition_name:
		mov al, byte ptr [esi]
		mov byte ptr [edi], al
		inc esi
		inc edi
		test al, al
		jnz copy_ignition_name

		lea eax, [esp+0x400]
		mov edx, esp
		mov ebx, 0xFFFFFFFF
		call sub_69586C

		mov ecx, dword ptr ds: [0x7DF0AC]
		mov edx, eax
		mov eax, ecx
		xor ebx, ebx
		call sub_6560D0

		lea eax, [esp+400h]
		xor edx, edx
		mov ecx, 0xFFFFFFFF
		call sub_6959C9

		add esp, 420h
		popad

		mov eax, dword ptr [ebp+0x6A]
		mov ebx, dword ptr [eax+0x1B8]
		push 0x46CBBF
		retn

	sub_69586C:
		push 0x69586C
		retn

	sub_6560D0:
		push 0x6560D0
		retn

	sub_6959C9:
		push 0x6959C9
		retn
	}
}


// Crashday's native Carspecs parser normalizes the 4x4 native decal mapping
// matrix. BuildFix135 extended the texture-index dimension to tex8 for those
// four channels. BuildFix136 extends the channel dimension to decal8 as well,
// without changing the native 0x2C per-kit record layout.
namespace DecalSlots
{
    static void SetDetailMapString(uintptr_t detailMap, const char* key, const std::string& value)
    {
        if (!detailMap || !key || !key[0])
            return;

        alignas(4) BYTE keyObject[0x40]{};
        alignas(4) BYTE valueObject[0x40]{};
        alignas(4) BYTE outputMap[0x40]{};

        NumPlate_GameStringInit(keyObject, key);
        NumPlate_GameStringInit(valueObject, value.c_str());
        NumPlate_GameStringInit(outputMap, "");

        // Native sub_6773C0 ABI:
        //   EAX = output map GameString, EDX = current map,
        //   EBX = key GameString, ECX = value GameString.
        // Its return value is copied back to the original map by sub_695F1D,
        // exactly as in sub_45F310's four native decal-texture assignments.
        __asm
        {
            push ebx
            push esi
            push edi
            push ebp

            lea eax, outputMap
            mov edx, detailMap
            lea ebx, keyObject
            lea ecx, valueObject
            mov esi, 06773C0h
            call esi

            mov edx, eax
            mov eax, detailMap
            mov esi, 0695F1Dh
            call esi

            pop ebp
            pop edi
            pop esi
            pop ebx
        }

        NumPlate_GameStringDestroy(outputMap);
        NumPlate_GameStringDestroy(valueObject);
        NumPlate_GameStringDestroy(keyObject);
    }

    static void NormalizeCarSpecsDetailMaps(uintptr_t carSpecs)
    {
        if (carSpecs < 0x10000)
            return;

        try
        {
            const std::string carFolder = PushTexDetail::ReadOwnerCarFolder(carSpecs);
            if (carFolder.empty())
                return;

            const uintptr_t records = injector::ReadMemory<uintptr_t>(carSpecs + 0x6668);
            const BYTE kitCount = injector::ReadMemory<BYTE>(carSpecs + 0x6664);
            if (records < 0x10000 || !kitCount)
                return;

            const std::string carTexturePrefix = DecalSlotsPolicy::BuildCarTexturePrefix(carFolder);
            for (unsigned kitIndex = 0; kitIndex < kitCount; ++kitIndex)
            {
                const uintptr_t recordMap = records + kitIndex * 0x2C + 0x10;
                for (unsigned decalIndex = DecalSlotsPolicy::kFirstNativeDecalIndex;
                    decalIndex <= DecalSlotsPolicy::kLastDecalIndex; ++decalIndex)
                {
                    for (unsigned textureIndex = DecalSlotsPolicy::kFirstNativeTextureIndex;
                        textureIndex <= DecalSlotsPolicy::kLastTextureIndex; ++textureIndex)
                    {
                        // Native sub_45F310 already prefixes tex1..tex4 for
                        // decal1..decal4. All other matrix cells need this pass.
                        if (textureIndex <= DecalSlotsPolicy::kLastNativeTextureIndex &&
                            decalIndex <= DecalSlotsPolicy::kLastNativeDecalIndex)
                            continue;
                        char key[32]{};
                        if (!DecalSlotsPolicy::BuildExtendedTextureKey(
                            textureIndex, decalIndex, key, sizeof(key)))
                            continue;

                        const std::string relativeTexture =
                            PushTexDetail::ReadMapString(recordMap, key);
                        if (relativeTexture.empty())
                            continue;

                        // The native parser prefixes every texXtoapplydecalY
                        // value with this exact car-folder path before storing
                        // it back into the DetailString map.
                        const std::string normalizedTexture =
                            carTexturePrefix + relativeTexture;
                        SetDetailMapString(recordMap, key, normalizedTexture);
                    }
                }
            }
        }
        catch (...)
        {
            // Keep native Carspecs construction alive if an optional extended
            // decal mapping cannot be read; native decal1..decal4 processing remains intact.
        }
    }

    static int MatchExtendedMaterial(uintptr_t materialString, uintptr_t frame, unsigned decalIndex)
    {
        if (materialString < 0x10000 || frame < 0x10000 ||
            decalIndex < DecalSlotsPolicy::kFirstNativeDecalIndex ||
            decalIndex > DecalSlotsPolicy::kLastNativeDecalIndex)
            return 0;

        try
        {
            // Locals recovered from sub_44CDD0:
            // v544 (copied DetailString map) = EBP-0x42E;
            // v537 (model/material prefix) = EBP-0x49E.
            const uintptr_t detailMap = frame - 0x42E;
            const uintptr_t materialPrefixObject = frame - 0x49E;
            const char* materialName = PushTex_GameStringCStr(
                reinterpret_cast<void*>(materialString));
            const char* materialPrefix = PushTex_GameStringCStr(
                reinterpret_cast<void*>(materialPrefixObject));
            if (!materialName || !materialPrefix)
                return 0;

            const std::string currentMaterial(materialName);
            const std::string prefix(materialPrefix);
            for (unsigned textureIndex = DecalSlotsPolicy::kFirstExtendedTextureIndex;
                textureIndex <= DecalSlotsPolicy::kLastExtendedTextureIndex; ++textureIndex)
            {
                char key[32]{};
                if (!DecalSlotsPolicy::BuildExtendedTextureKey(
                    textureIndex, decalIndex, key, sizeof(key)))
                    continue;
                const std::string mappedTexture =
                    PushTexDetail::ReadMapString(detailMap, key);
                if (DecalSlotsPolicy::MatchesMaterial(currentMaterial, prefix, mappedTexture))
                    return 1;
            }
        }
        catch (...)
        {
        }
        return 0;
    }

    static std::string ReadRawCString(uintptr_t address, size_t maximumLength)
    {
        if (address < 0x10000 || maximumLength == 0)
            return {};

        const char* value = reinterpret_cast<const char*>(address);
        size_t length = 0;
        while (length < maximumLength && value[length] != '\0')
            ++length;
        return std::string(value, length);
    }

    static bool HasDetailMapKey(uintptr_t detailMap, const char* key)
    {
        if (detailMap < 0x10000 || !key || !key[0])
            return false;

        alignas(4) BYTE keyObject[0x40]{};
        NumPlate_GameStringInit(keyObject, key);
        const bool present = PushTex_GameMapContains(
            reinterpret_cast<void*>(detailMap), keyObject) != FALSE;
        NumPlate_GameStringDestroy(keyObject);
        return present;
    }


    static uintptr_t NativeTextureImage(const char* textureName)
    {
        if (!textureName || !textureName[0])
            return 0;

        const uintptr_t renderer = injector::ReadMemory<uintptr_t>(0x7CF700);
        if (renderer < 0x10000)
            return 0;

        uintptr_t image = 0;
        __asm
        {
            pushad
            mov edx, textureName
            mov eax, renderer
            mov ecx, 05E7240h
            call ecx
            mov image, eax
            popad
        }
        return image;
    }

    static void NativeTintTexture(uintptr_t image, uint32_t color)
    {
        if (!image)
            return;

        __asm
        {
            pushad
            mov eax, image
            mov edx, color
            mov ecx, 05E3CB0h
            call ecx
            popad
        }
    }

    static void NativeMixTextures(uintptr_t targetImage, uintptr_t decalImage)
    {
        if (!targetImage || !decalImage)
            return;

        __asm
        {
            pushad
            mov eax, targetImage
            mov edx, decalImage
            mov ecx, 05E2FF0h
            call ecx
            popad
        }
    }

    static bool MatchesAnyMappedTexture(
        const std::string& materialName,
        const std::string& materialPrefix,
        const std::array<std::string, DecalSlotsPolicy::kLastTextureIndex>& mappings)
    {
        for (const std::string& mappedTexture : mappings)
        {
            if (DecalSlotsPolicy::MatchesMaterial(materialName, materialPrefix, mappedTexture))
                return true;
        }
        return false;
    }

    static void ApplyExtraDecalChannels(
        uintptr_t carSpecs,
        uintptr_t detailMap,
        uintptr_t materialPrefixObject,
        uint32_t nativeDecalTint)
    {
        if (carSpecs < 0x10000 || detailMap < 0x10000 || materialPrefixObject < 0x10000)
            return;

        try
        {
            // Match native sub_44CDD0 exactly: the decal branch is entered
            // only when decaltype exists and equals the literal "decal".
            // sub_6964B9 returns zero on equality; the original code tests
            // `!sub_6964B9(value, "decal")` before enabling the branch.
            const bool hasDecalType = HasDetailMapKey(detailMap, "decaltype");
            const std::string decalType = hasDecalType
                ? PushTexDetail::ReadMapString(detailMap, "decaltype")
                : std::string();
            if (!DecalSlotsPolicy::ShouldProcessDecalType(hasDecalType, decalType))
                return;

            const char* prefixText = PushTex_GameStringCStr(
                reinterpret_cast<void*>(materialPrefixObject));
            if (!prefixText || !prefixText[0])
                return;
            const std::string materialPrefix(prefixText);

            const std::string carFolder = PushTexDetail::ReadOwnerCarFolder(carSpecs);
            if (carFolder.empty())
                return;
            const std::string carTexturePrefix =
                DecalSlotsPolicy::BuildCarTexturePrefix(carFolder);

            const unsigned short firstListCount =
                injector::ReadMemory<unsigned short>(carSpecs + 0x100);
            const uintptr_t firstList =
                injector::ReadMemory<uintptr_t>(carSpecs + 0x104);
            const unsigned short secondListCount =
                injector::ReadMemory<unsigned short>(carSpecs + 0x65E8);
            const uintptr_t secondList =
                injector::ReadMemory<uintptr_t>(carSpecs + 0x65EC);
            const bool useSecondList =
                injector::ReadMemory<BYTE>(carSpecs + 0x68C8) == 0;

            if ((firstListCount && firstList < 0x10000) ||
                (useSecondList && secondListCount && secondList < 0x10000))
                return;

            for (unsigned decalIndex = DecalSlotsPolicy::kFirstExtendedDecalIndex;
                decalIndex <= DecalSlotsPolicy::kLastDecalIndex; ++decalIndex)
            {
                const std::string decalRelativePath = PushTexDetail::ReadMapString(
                    detailMap, ("decal" + std::to_string(decalIndex)).c_str());
                if (decalRelativePath.empty())
                    continue;

                const std::string decalPath = carTexturePrefix + decalRelativePath;
                std::array<std::string, DecalSlotsPolicy::kLastTextureIndex> mappings{};
                bool hasMapping = false;
                for (unsigned textureIndex = DecalSlotsPolicy::kFirstNativeTextureIndex;
                    textureIndex <= DecalSlotsPolicy::kLastTextureIndex; ++textureIndex)
                {
                    char key[32]{};
                    if (!DecalSlotsPolicy::BuildExtendedTextureKey(
                        textureIndex, decalIndex, key, sizeof(key)))
                        continue;

                    mappings[textureIndex - 1] = PushTexDetail::ReadMapString(detailMap, key);
                    hasMapping = hasMapping || !mappings[textureIndex - 1].empty();
                }
                if (!hasMapping)
                    continue;

                bool loadAttempted = false;
                bool textureReferenceAcquired = false;
                uintptr_t decalImage = 0;
                const auto applyMaterial = [&](const std::string& materialName)
                {
                    if (!MatchesAnyMappedTexture(materialName, materialPrefix, mappings))
                        return;

                    if (!loadAttempted)
                    {
                        loadAttempted = true;
                        const int textureId = PushTexNativeLoadTexture(decalPath.c_str());
                        if (textureId == 0xFFFF)
                            return;

                        textureReferenceAcquired = true;
                        decalImage = NativeTextureImage(decalPath.c_str());
                        // The original parser has already converted decalcolor
                        // through sub_6781C0/sub_483E50/sub_484190. At the
                        // 0x450A08 hook, the resulting native tint is still in ECX.
                        if (decalImage && nativeDecalTint != 0xFFFFFFu)
                            NativeTintTexture(decalImage, nativeDecalTint);
                    }

                    if (!decalImage)
                        return;

                    const uintptr_t targetImage = NativeTextureImage(materialName.c_str());
                    if (targetImage)
                        NativeMixTextures(targetImage, decalImage);
                };

                try
                {
                    for (unsigned index = 0; index < firstListCount; ++index)
                    {
                        const uintptr_t materialAddress = firstList + index * 0x102;
                        applyMaterial(ReadRawCString(materialAddress, 0x102));
                    }

                    if (useSecondList)
                    {
                        for (unsigned index = 0; index < secondListCount; ++index)
                        {
                            const uintptr_t entry = secondList + index * 0x104;
                            applyMaterial(ReadRawCString(entry + 0x82, 0x82));
                        }
                    }
                }
                catch (...)
                {
                    if (textureReferenceAcquired)
                        PushTexNativeReleaseTexture(decalPath.c_str());
                    throw;
                }

                if (textureReferenceAcquired)
                    PushTexNativeReleaseTexture(decalPath.c_str());
            }
        }
        catch (...)
        {
            // Optional decal5..decal8 entries must not interrupt the native
            // Carspec/material setup path if a malformed mapping is encountered.
        }
    }
}

extern "C" void __cdecl DecalSlots_NormalizeExtraTextureMappings(uintptr_t carSpecs)
{
    DecalSlots::NormalizeCarSpecsDetailMaps(carSpecs);
}

extern "C" int __cdecl DecalSlots_MatchExtraTextureMaterial(
    uintptr_t materialString, uintptr_t frame, unsigned decalIndex)
{
    return DecalSlots::MatchExtendedMaterial(materialString, frame, decalIndex);
}

extern "C" void __cdecl DecalSlots_ApplyExtraDecalChannels(
    uintptr_t carSpecs,
    uintptr_t detailMap,
    uintptr_t materialPrefixObject,
    uint32_t nativeDecalTint)
{
    DecalSlots::ApplyExtraDecalChannels(
        carSpecs, detailMap, materialPrefixObject, nativeDecalTint);
}

// Called at the common end of each sub_44CDD0 tuning-kit iteration. EBP locals
// were recovered from the original Hex-Rays listing: v627=EBP+0x46,
// v544=EBP-0x42E, and v537=EBP-0x49E. The hook adds decal5..decal8 using the
// same native texture manager, precomputed ECX decal tint, material lookup,
// and mix functions.
void __declspec(naked) a_DecalSlots_ApplyExtraChannelsHook()
{
    __asm
    {
        pushfd
        pushad

        mov ebp, dword ptr [esp + 8]
        mov eax, dword ptr [esp + 24]
        push eax
        lea eax, [ebp - 49Eh]
        push eax
        lea eax, [ebp - 42Eh]
        push eax
        mov eax, dword ptr [ebp + 46h]
        push eax
        call DecalSlots_ApplyExtraDecalChannels
        add esp, 10h

        popad
        popfd

        // Replay the overwritten `inc [ebp+16h] ; jmp 44D097h` sequence.
        inc dword ptr [ebp + 16h]
        push 44D097h
        retn
    }
}

// Replaces the final native tex4 comparison at each decal index. The original
// comparison is executed first; only if it fails are tex5..tex8 tested.
// Keep these as explicit functions: MSVC's inline assembler does not reliably
// parse naked-function bodies emitted from a C++ macro in this header.
void __declspec(naked) a_DecalSlots_MatchDecal1()
{
    __asm
    {
        pushfd
        pushad
        mov eax, dword ptr [esp + 28]
        mov edx, dword ptr [esp + 20]
        mov ecx, 0696365h
        call ecx
        test eax, eax
        jnz decal_match_done_1
        mov esi, esp
        push 1
        push dword ptr [esi + 8]
        push dword ptr [esi + 28]
        call DecalSlots_MatchExtraTextureMaterial
        add esp, 0Ch
    decal_match_done_1:
        mov dword ptr [esp + 28], eax
        popad
        popfd
        ret
    }
}

void __declspec(naked) a_DecalSlots_MatchDecal2()
{
    __asm
    {
        pushfd
        pushad
        mov eax, dword ptr [esp + 28]
        mov edx, dword ptr [esp + 20]
        mov ecx, 0696365h
        call ecx
        test eax, eax
        jnz decal_match_done_2
        mov esi, esp
        push 2
        push dword ptr [esi + 8]
        push dword ptr [esi + 28]
        call DecalSlots_MatchExtraTextureMaterial
        add esp, 0Ch
    decal_match_done_2:
        mov dword ptr [esp + 28], eax
        popad
        popfd
        ret
    }
}

void __declspec(naked) a_DecalSlots_MatchDecal3()
{
    __asm
    {
        pushfd
        pushad
        mov eax, dword ptr [esp + 28]
        mov edx, dword ptr [esp + 20]
        mov ecx, 0696365h
        call ecx
        test eax, eax
        jnz decal_match_done_3
        mov esi, esp
        push 3
        push dword ptr [esi + 8]
        push dword ptr [esi + 28]
        call DecalSlots_MatchExtraTextureMaterial
        add esp, 0Ch
    decal_match_done_3:
        mov dword ptr [esp + 28], eax
        popad
        popfd
        ret
    }
}

void __declspec(naked) a_DecalSlots_MatchDecal4()
{
    __asm
    {
        pushfd
        pushad
        mov eax, dword ptr [esp + 28]
        mov edx, dword ptr [esp + 20]
        mov ecx, 0696365h
        call ecx
        test eax, eax
        jnz decal_match_done_4
        mov esi, esp
        push 4
        push dword ptr [esi + 8]
        push dword ptr [esi + 28]
        call DecalSlots_MatchExtraTextureMaterial
        add esp, 0Ch
    decal_match_done_4:
        mov dword ptr [esp + 28], eax
        popad
        popfd
        ret
    }
}

// Hooked over sub_45F310's first post-kit-loop parser call at 0x462AA7.
// At this point all 0x2C per-kit records exist and EBP still points to CARSPEC.
void __declspec(naked) a_DecalSlots_NormalizeCarSpecsReturn()
{
    __asm
    {
        pushfd
        pushad
        push ebp
        call DecalSlots_NormalizeExtraTextureMappings
        add esp, 4
        popad
        popfd

        // Replay the native call replaced at 0x462AA7.
        mov eax, 0661200h
        call eax
        ret
    }
}

const char* var_torquecrv = "torquecrv";
const char* var_rpm_max = "rpm_max";
const char* var_rpm_idle = "rpm_idle";
const char* var_rpm_shift_down = "rpm_shift_down";
const char* var_rpm_shift_up = "rpm_shift_up";
const char* var_steerspeed = "steerspeed";
const char* var_gear_ratios = "gear_ratios";
const char* var_scale_shadowz = "scale_shadowz";
const char* var_add_wheelposzfront = "add_wheelposzfront";
const char* var_add_wheelposzrear = "add_wheelposzrear";
const char* var_shift_flagx = "shift_flagx";
const char* var_shift_flagy = "shift_flagy";
const char* var_shift_flagz = "shift_flagz";
const char* var_shift_bombx = "shift_bombx";
const char* var_shift_bomby = "shift_bomby";
const char* var_shift_bombz = "shift_bombz";
const char* var_drive = "drive";
const char* var_aftbur_accel = "aftbur_accel";

float mul_steerspeed = 0.5f;

void* ptr_curcrvfile;
std::string str_curcrvfile;

void* ptr_curcarfolder;
std::string str_curcarfolder;

void* ptr_gear_ratios;
std::string str_gear_ratios;
std::vector<float> arr_gear_ratios;

void* ptr_drive;
std::string str_drive;

int drive_bm;
BYTE drive_whls;

int ptr_curcar;

void GetCRVFile()
{
	str_curcrvfile = GetString(ptr_curcrvfile);
}

void GetFullCRVFilePath()
{
	if (str_curcrvfile != "default")
	{
		str_curcarfolder = GetStringSimple(ptr_curcarfolder);
		std::string str_fullpath = "trkdata/cars/" + str_curcarfolder + "/" + str_curcrvfile;
		AllocString(ptr_curcar + 0x4910, str_fullpath);
	}
	else
	{
		AllocString(ptr_curcar + 0x4910, str_curcrvfile);
	}
}

void GetGearRatios()
{
	arr_gear_ratios.clear();

	str_gear_ratios = GetString(ptr_gear_ratios);

	std::stringstream ss(str_gear_ratios);
	std::string token;

	while (std::getline(ss, token, '|'))
	{
		if (!token.empty())
		{
			arr_gear_ratios.push_back(std::stof(token));
		}
	}
}

void GetDrive()
{
	str_drive = GetString(ptr_drive);

	if (str_drive == "front")
	{
		drive_bm = 0x00000101;
		drive_whls = 2;
	}
	else if (str_drive == "rear")
	{
		drive_bm = 0x01010000;
		drive_whls = 2;
	}
	else if (str_drive == "4wd")
	{
		drive_bm = 0x01010101;
		drive_whls = 4;
	}
	else
	{
		drive_bm = -1;
		drive_whls = -1;
	}
}

uint32_t gameStr[4] = { 0 };	// спиздил у фиксика

void __declspec(naked) a_TorqueCrv()
{
	__asm
	{
		mov ptr_curcar, esi

		// Collect pushtex/repltex pairs from this fitted kit's DetailString.
		// [ESP+0x758] is sub_463730's current installed-kit index. EDI is
		// only the inner CarTunings search index and must not be used here.
		pushad
		mov eax, esi
		lea edx, [esp + 0x40] // address of the native DetailString map object
		mov ecx, dword ptr [esp + 0x778]
		test ecx, ecx
		sete cl
		movzx ecx, cl
		push ecx
		push edx
		push eax
		call PushTexRegisterCurrentKit
		add esp, 0x0C
		popad

		// ============ torquecrv ============

		mov ebx, -1
		mov edx, var_torquecrv
		lea eax, [esp + 0x210]
		call sub_69586C
		mov edx, eax
		lea eax, [esp + 0x20]
		call sub_676250
		test al, al
		setne cl
		xor edx, edx
		lea eax, [esp + 0x210]
		call sub_6959C9
		test cl, cl
		je rpm_max

		mov ebx, -1
		mov edx, var_torquecrv
		lea eax, [esp + 0x640]
		call sub_69586C

		lea edx, [esp + 0x20]
		mov ebx, eax
		lea eax, [esp + 0x470]
		call sub_677C00

		mov eax, [eax]
		mov ptr_curcrvfile, eax
		call GetCRVFile

		mov eax, esi	// car
		lea edx, gameStr
		call sub_4512C0

		lea  eax, gameStr
		call sub_695B53

		mov ptr_curcarfolder, eax

		call GetFullCRVFilePath

		lea eax, [esp + 0x470]
		xor edx, edx
		call sub_6959C9

		lea eax, [esp + 0x640]
		xor edx, edx
		call sub_6959C9

		// ============ rpm_max ============

	rpm_max:
		mov ebx, -1
		mov edx, var_rpm_max
		lea eax, [esp + 0x210]
		call sub_69586C
		mov edx, eax
		lea eax, [esp + 0x20]
		call sub_676250
		test al, al
		setne cl
		xor edx, edx
		lea eax, [esp + 0x210]
		call sub_6959C9
		test cl, cl
		je rpm_idle

		mov ebx, -1
		mov edx, var_rpm_max
		lea eax,[esp+0x50]
		call sub_69586C

		mov edx,eax
		lea eax,[esp+0x20]
		call sub_677960
		lea eax,[esp+0x50]
		xor edx,edx
		fstp dword ptr [esi+0x494C]
		call sub_6959C9

		// ============ rpm_idle ============

	rpm_idle:
		mov ebx, -1
		mov edx, var_rpm_idle
		lea eax, [esp + 0x210]
		call sub_69586C
		mov edx, eax
		lea eax, [esp + 0x20]
		call sub_676250
		test al, al
		setne cl
		xor edx, edx
		lea eax, [esp + 0x210]
		call sub_6959C9
		test cl, cl
		je rpm_shift_down

		mov ebx, -1
		mov edx, var_rpm_idle
		lea eax,[esp+0x50]
		call sub_69586C

		mov edx,eax
		lea eax,[esp+0x20]
		call sub_677960
		lea eax,[esp+0x50]
		xor edx,edx
		fstp dword ptr [esi+0x4950]
		call sub_6959C9

		// ============ rpm_shift_down ============

	rpm_shift_down:
		mov ebx, -1
		mov edx, var_rpm_shift_down
		lea eax, [esp + 0x210]
		call sub_69586C
		mov edx, eax
		lea eax, [esp + 0x20]
		call sub_676250
		test al, al
		setne cl
		xor edx, edx
		lea eax, [esp + 0x210]
		call sub_6959C9
		test cl, cl
		je rpm_shift_up

		mov ebx, -1
		mov edx, var_rpm_shift_down
		lea eax,[esp+0x50]
		call sub_69586C

		mov edx,eax
		lea eax,[esp+0x20]
		call sub_677960
		lea eax,[esp+0x50]
		xor edx,edx
		fstp dword ptr [esi+0x4954]
		call sub_6959C9

		// ============ rpm_shift_up ============

	rpm_shift_up:
		mov ebx, -1
		mov edx, var_rpm_shift_up
		lea eax, [esp + 0x210]
		call sub_69586C
		mov edx, eax
		lea eax, [esp + 0x20]
		call sub_676250
		test al, al
		setne cl
		xor edx, edx
		lea eax, [esp + 0x210]
		call sub_6959C9
		test cl, cl
		je steerspeed

		mov ebx, -1
		mov edx, var_rpm_shift_up
		lea eax,[esp+0x50]
		call sub_69586C

		mov edx,eax
		lea eax,[esp+0x20]
		call sub_677960
		lea eax,[esp+0x50]
		xor edx,edx
		fstp dword ptr [esi+0x4958]
		call sub_6959C9

		// ============ steerspeed ============

	steerspeed:
		mov ebx, -1
		mov edx, var_steerspeed
		lea eax, [esp + 0x210]
		call sub_69586C
		mov edx, eax
		lea eax, [esp + 0x20]
		call sub_676250
		test al, al
		setne cl
		xor edx, edx
		lea eax, [esp + 0x210]
		call sub_6959C9
		test cl, cl
		je gear_ratios

		mov ebx, -1
		mov edx, var_steerspeed
		lea eax,[esp+0x50]
		call sub_69586C

		mov edx,eax
		lea eax,[esp+0x20]
		call sub_677960
		lea eax,[esp+0x50]
		xor edx,edx

		fmul dword ptr [mul_steerspeed]

		fstp dword ptr [esi+0x6634]
		call sub_6959C9

		// ============ gear_ratios ============

	gear_ratios:
		mov ebx, -1
		mov edx, var_gear_ratios
		lea eax, [esp + 0x210]
		call sub_69586C
		mov edx, eax
		lea eax, [esp + 0x20]
		call sub_676250
		test al, al
		setne cl
		xor edx, edx
		lea eax, [esp + 0x210]
		call sub_6959C9
		test cl, cl
		je scale_shadowz

		mov ebx, -1
		mov edx, var_gear_ratios
		lea eax, [esp + 0x640]
		call sub_69586C

		lea edx, [esp + 0x20]
		mov ebx, eax
		lea eax, [esp + 0x470]
		call sub_677C00

		mov eax, [eax]
		mov ptr_gear_ratios, eax
		call GetGearRatios

		mov ecx, [arr_gear_ratios]
		mov edx, [arr_gear_ratios + 4]
		sub edx, ecx  
		shr edx, 2  

		cmp edx, 255
		jbe size_ok
		mov edx, 255  

	size_ok:
		dec dl
		mov byte ptr [esi + 0x490C], dl
		inc dl

		test edx, edx
		jz copy_done

		lea edi, [esi + 0x496C] 
		mov ecx, [arr_gear_ratios]

	copy_loop:
		mov eax, [ecx]  
		mov [edi], eax 
		add ecx, 4   
		add edi, 4    
		dec edx  
		jnz copy_loop        

	copy_done:
		lea eax, [esp + 0x470]
		xor edx, edx
		call sub_6959C9

		lea eax, [esp + 0x640]
		xor edx, edx
		call sub_6959C9

		// ============ scale_shadowz ============

	scale_shadowz:
		mov ebx, -1
		mov edx, var_scale_shadowz
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je add_wheelposzfront

		mov ebx, -1
		mov edx, var_scale_shadowz
		lea eax,[esp+0x4F0]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_677960
		fmul dword ptr [esi+0x4A78]
		lea eax,[esp+0x4F0]
		xor edx,edx
		fstp dword ptr [esi+0x4A78]
		call sub_6959C9

		// ============ add_wheelposzfront ============

	add_wheelposzfront:
		mov ebx,-1
		mov edx,var_add_wheelposzfront
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je add_wheelposzrear

		mov ebx,-1
		mov edx, var_add_wheelposzfront
		lea eax,[esp+0x310]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		mov ebx,-1
		call sub_677960
		lea eax,[esp+0x310]
		fadd dword ptr [esi+0x6674]
		xor edx,edx
		fstp dword ptr [esi+0x6674]
		call sub_6959C9

		mov edx, var_add_wheelposzfront
		lea eax,[esp+0x320]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_677960
		lea eax,[esp+0x320]
		fadd dword ptr [esi+0x6680]
		xor edx,edx
		fstp dword ptr [esi+0x6680]
		call sub_6959C9

		// ============ add_wheelposzrear ============

	add_wheelposzrear:
		mov ebx,-1
		mov edx,var_add_wheelposzrear
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je shift_flagx

		mov ebx,-1
		mov edx, var_add_wheelposzrear
		lea eax,[esp+0x310]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		mov ebx,-1
		call sub_677960
		lea eax,[esp+0x310]
		fadd dword ptr [esi+0x668C]
		xor edx,edx
		fstp dword ptr [esi+0x668C]
		call sub_6959C9

		mov edx, var_add_wheelposzrear
		lea eax,[esp+0x320]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_677960
		lea eax,[esp+0x320]
		fadd dword ptr [esi+0x6698]
		xor edx,edx
		fstp dword ptr [esi+0x6698]
		call sub_6959C9
			
		// ============ shift_flagx ============

	shift_flagx:
		mov ebx,-1
		mov edx,var_shift_flagx
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je shift_flagy

		mov ebx,-1
		mov edx, var_shift_flagx
		lea eax,[esp+0x310]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		mov ebx,-1
		call sub_677960
		lea eax,[esp+0x310]
		fadd dword ptr [esi+0x6760]
		xor edx,edx
		fstp dword ptr [esi+0x6760]
		call sub_6959C9

		// ============ shift_flagy ============

	shift_flagy:
		mov ebx,-1
		mov edx,var_shift_flagy
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je shift_flagz

		mov ebx,-1
		mov edx, var_shift_flagy
		lea eax,[esp+0x310]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		mov ebx,-1
		call sub_677960
		lea eax,[esp+0x310]
		fadd dword ptr [esi+0x6764]
		xor edx,edx
		fstp dword ptr [esi+0x6764]
		call sub_6959C9

		// ============ shift_flagz ============

	shift_flagz:
		mov ebx,-1
		mov edx,var_shift_flagz
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je shift_bombx

		mov ebx,-1
		mov edx, var_shift_flagz
		lea eax,[esp+0x310]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		mov ebx,-1
		call sub_677960
		lea eax,[esp+0x310]
		fadd dword ptr [esi+0x6768]
		xor edx,edx
		fstp dword ptr [esi+0x6768]
		call sub_6959C9
			
		// ============ shift_bombx ============

	shift_bombx:
		mov ebx,-1
		mov edx,var_shift_bombx
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je shift_bomby

		mov ebx,-1
		mov edx, var_shift_bombx
		lea eax,[esp+0x310]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		mov ebx,-1
		call sub_677960
		lea eax,[esp+0x310]
		fadd dword ptr [esi+0x676C]
		xor edx,edx
		fstp dword ptr [esi+0x676C]
		call sub_6959C9

		// ============ shift_bomby ============

	shift_bomby:
		mov ebx,-1
		mov edx,var_shift_bomby
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je shift_bombz

		mov ebx,-1
		mov edx, var_shift_bomby
		lea eax,[esp+0x310]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		mov ebx,-1
		call sub_677960
		lea eax,[esp+0x310]
		fadd dword ptr [esi+0x6770]
		xor edx,edx
		fstp dword ptr [esi+0x6770]
		call sub_6959C9

		// ============ shift_bombz ============

	shift_bombz:
		mov ebx,-1
		mov edx,var_shift_bombz
		lea eax,[esp+0x580]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		call sub_676250
		test al,al
		setne cl
		xor edx,edx
		lea eax,[esp+0x580]
		call sub_6959C9
		test cl,cl
		je drive

		mov ebx,-1
		mov edx, var_shift_bombz
		lea eax,[esp+0x310]
		call sub_69586C
		mov edx,eax
		lea eax,[esp+0x20]
		mov ebx,-1
		call sub_677960
		lea eax,[esp+0x310]
		fadd dword ptr [esi+0x6774]
		xor edx,edx
		fstp dword ptr [esi+0x6774]
		call sub_6959C9

		// ============ drive ============

	drive:
		mov ebx, -1
		mov edx, var_drive
		lea eax, [esp + 0x210]
		call sub_69586C
		mov edx, eax
		lea eax, [esp + 0x20]
		call sub_676250
		test al, al
		setne cl
		xor edx, edx
		lea eax, [esp + 0x210]
		call sub_6959C9
		test cl, cl
		je end

		mov ebx, -1
		mov edx, var_drive
		lea eax, [esp + 0x640]
		call sub_69586C

		lea edx, [esp + 0x20]
		mov ebx, eax
		lea eax, [esp + 0x470]
		call sub_677C00

		mov eax, [eax]
		mov ptr_drive, eax
		call GetDrive

		cmp dword ptr [drive_bm], -1
		je drive_end
		cmp dword ptr [drive_whls], -1
		je drive_end

		mov eax, drive_bm
		mov dword ptr [esi + 0x6621], eax
		mov al, drive_whls
		mov byte ptr [esi + 0x6620], al

	drive_end:
		lea eax, [esp + 0x470]
		xor edx, edx
		call sub_6959C9

		lea eax, [esp + 0x640]
		xor edx, edx
		call sub_6959C9
					
	end:
		mov ebx, -1
		jmp loc_464770

	sub_677960:
		push 0x677960
		retn

	sub_4512C0:
		push 0x4512C0
		retn

	sub_46D540:
		push 0x46D540
		retn

	sub_69586C:
		push 0x69586C
		retn

	sub_676250:
		push 0x676250
		retn

	sub_6959C9:
		push 0x6959C9
		retn

	sub_677C00:
		push 0x677C00
		retn

	sub_695B53:
		push 0x695B53
		retn

	loc_464770:
		push 0x464770
		retn
	}
}

void XCarinfo()
{
	injector::WriteMemory(0x44C501, max_meshes, true);
	injector::WriteMemory(0x44C65E, max_meshes, true);

	injector::WriteMemory(0x44CD52, 0, true);	// hide fallback front flare
	injector::WriteMemory<BYTE>(0x44C9E2, 0x74, true);	// hide fallback rear flare

	injector::MakeNOP(0x46C26A, 5, true);

	injector::MakeJMP(0x46CBB6, a_RegisterEngineIgnitionSound, true);
	injector::WriteMemory(0x65610F, 0x78AC70, true);

	injector::MakeJMP(0x46D73D, 0x46D585, true);	// use default torque curve values as a fallback if torque curve file doesn't exists

	injector::MakeJMP(0x46476B, a_TorqueCrv, true);

    // Native Carspecs normalization handles the native 4x4 mapping matrix.
    // Extend every other tex1..tex8/decal1..decal8 cell after all kit records
    // are built. The existing final comparisons still extend tex5..tex8 for
    // decal1..decal4; the common end of sub_44CDD0 applies decal5..decal8.
    injector::MakeCALL(0x462AA7, a_DecalSlots_NormalizeCarSpecsReturn, true);
    injector::MakeCALL(0x44DF5F, a_DecalSlots_MatchDecal1, true);
    injector::MakeCALL(0x44E51C, a_DecalSlots_MatchDecal1, true);
    injector::MakeCALL(0x44EAD5, a_DecalSlots_MatchDecal2, true);
    injector::MakeCALL(0x44F088, a_DecalSlots_MatchDecal2, true);
    injector::MakeCALL(0x44F635, a_DecalSlots_MatchDecal3, true);
    injector::MakeCALL(0x44FBF2, a_DecalSlots_MatchDecal3, true);
    injector::MakeCALL(0x4501A3, a_DecalSlots_MatchDecal4, true);
    injector::MakeCALL(0x45075B, a_DecalSlots_MatchDecal4, true);
    injector::MakeJMP(0x450A08, a_DecalSlots_ApplyExtraChannelsHook, true);
}