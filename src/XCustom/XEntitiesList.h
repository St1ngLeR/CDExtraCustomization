#include "XTuneGroupsRootSequence.h"
#include "XTuneGroupsRootScrollState.h"
#include "XTuneGroupsStockSelectionPolicy.h"


// Garage list pagination for tuning parts and wheel styles.
// The list enumerator is shared by both menu families in Crashday.

int entry_offset = 0;
int available_entries = 0;
int cursel = 0;
int level_page = 0;
bool has_pages = false; // Prevent focus-reset logic while rebuilding a page.
int last_available_btn = -1;

// These counters describe the logical list, not only the 13 rows stored by the game.
int pagination_total_count = 0;
int pagination_skip_remaining = 0;
// The first completed build defines the real viewport capacity for this
// category. It remains stable while scrolling, so short tail pages cannot
// create extra empty offsets. Some game list types expose 12 rows, others 13.
int pagination_viewport_capacity = 0;
bool pagination_active = false;
// The top-level root list is a special case: its native category loop is
// interleaved with custom groups by .grp listIndex and paged as one logical
// sequence. It has no native article enumerator and must not use regular
// article skipping.
bool pagination_root_mode = false;
static TuneGroupsRootScrollState::Snapshot pagination_saved_root_scroll;
// A group opened from the root list remembers its logical row, independently
// from the restored viewport offset. This returns focus to that exact group.
static int pagination_root_cursor_target_logical = -1;
static bool pagination_root_navigation_cursor_pending = false;
int pagination_page_level = -1;
std::string pagination_page_name;

// Preserve the focused row while the one-item scrolling operation rebuilds
// the list. The disabled-row fallback at 0x530834 can replace 0x795DC0 with
// the current row counter (often zero) while the new page is being built.
int pagination_cursor_restore = 0;
int pagination_scroll_direction = 0; // +1 = down, -1 = up
bool pagination_cursor_restore_pending = false;

// Preserve the original installed-part marker behavior unless the exact
// matcher finds the installed tuning part outside the current 13-row window.
bool pagination_hidden_selected_found = false;
int pagination_current_list_type = -1;
// Scratch descriptor for the native item-string comparison used while
// scanning filtered entries beyond the visible 13-row array.
int pagination_match_temp[4] = { 0, 0, 0, 0 };

// sub_530880 has 17 original indirect setter calls for lblGarageMainSubCap.
// The earlier per-widget interface shadow did not reliably intercept the
// real call path. Hook each native callsite instead. During pagination we
// return the cached CL result for that exact branch and do not invoke the
// setter; during real category/page changes the native setter runs unchanged.
// Keeping a cache per callsite matters because a page may execute more than
// one subtitle branch (for example the wheels root and its default sub-page).
BYTE pagination_subtitle_cached_cl[17] = { 0 };
BYTE pagination_subtitle_cached_valid[17] = { 0 };

void __declspec(naked) a_PaginationSubtitleSetter_005317D6()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 0], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 0]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [ebx + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 0], cl
		mov byte ptr [pagination_subtitle_cached_valid + 0], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x346]
		push 0x005317DF
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00531E2D()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 1], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 1]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 1], cl
		mov byte ptr [pagination_subtitle_cached_valid + 1], 1

	subtitle_setter_done:
		lea eax, [ebp - 0xA6]
		push 0x00531E36
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00531ED4()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 2], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 2]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 2], cl
		mov byte ptr [pagination_subtitle_cached_valid + 2], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x276]
		push 0x00531EDD
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00531F89()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 3], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 3]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 3], cl
		mov byte ptr [pagination_subtitle_cached_valid + 3], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x5D6]
		push 0x00531F92
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00532033()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 4], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 4]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 4], cl
		mov byte ptr [pagination_subtitle_cached_valid + 4], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x26]
		push 0x00532039
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_005320DD()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 5], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 5]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 5], cl
		mov byte ptr [pagination_subtitle_cached_valid + 5], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x136]
		push 0x005320E6
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_0053218A()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 6], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 6]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 6], cl
		mov byte ptr [pagination_subtitle_cached_valid + 6], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x3D6]
		push 0x00532193
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00532239()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 7], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 7]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 7], cl
		mov byte ptr [pagination_subtitle_cached_valid + 7], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x726]
		push 0x00532242
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_005322EE()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 8], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 8]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 8], cl
		mov byte ptr [pagination_subtitle_cached_valid + 8], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x476]
		push 0x005322F7
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_0053239A()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 9], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 9]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 9], cl
		mov byte ptr [pagination_subtitle_cached_valid + 9], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x76]
		push 0x005323A0
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00532441()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 10], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 10]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [ebx + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 10], cl
		mov byte ptr [pagination_subtitle_cached_valid + 10], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x96]
		push 0x0053244A
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_005324EB()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 11], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 11]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [ebx + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 11], cl
		mov byte ptr [pagination_subtitle_cached_valid + 11], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x446]
		push 0x005324F4
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00532716()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 12], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 12]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 12], cl
		mov byte ptr [pagination_subtitle_cached_valid + 12], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x196]
		push 0x0053271F
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00532A3F()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 13], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 13]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [ebx + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 13], cl
		mov byte ptr [pagination_subtitle_cached_valid + 13], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x2B6]
		push 0x00532A48
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00532BA2()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 14], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 14]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [ecx + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 14], cl
		mov byte ptr [pagination_subtitle_cached_valid + 14], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x216]
		push 0x00532BAB
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00532C68()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 15], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 15]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 15], cl
		mov byte ptr [pagination_subtitle_cached_valid + 15], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x126]
		push 0x00532C71
		retn
	}
}

void __declspec(naked) a_PaginationSubtitleSetter_00532CD8()
{
	__asm
	{
		cmp has_pages, 0
		je call_native_setter
		cmp byte ptr [pagination_subtitle_cached_valid + 16], 0
		je call_native_setter
		mov cl, byte ptr [pagination_subtitle_cached_cl + 16]
		jmp subtitle_setter_done

	call_native_setter:
		call dword ptr [edi + 4]
		mov byte ptr [pagination_subtitle_cached_cl + 16], cl
		mov byte ptr [pagination_subtitle_cached_valid + 16], 1

	subtitle_setter_done:
		lea eax, [ebp - 0x6E6]
		push 0x00532CE1
		retn
	}
}

// sub_52EC40 refreshes every list row and then explicitly calls sub_497BA0
// for btnGarageBack at 0x52EDD2. Skip only that widget refresh while paging;
// ordinary menu/category updates and the Continue-button refresh stay native.
void __declspec(naked) a_PaginationBackButtonRefresh()
{
	__asm
	{
		cmp has_pages, 0
		jne skip_back_refresh
		call sub_497BA0

	skip_back_refresh:
		push 0x52EDD7
		retn

	sub_497BA0:
		push 0x497BA0
		retn
	}
}

const char* btnListUp_Name = "btnListUp";
uintptr_t btnListUp_Ptr = 0;
const char* btnListDown_Name = "btnListDown";
uintptr_t btnListDown_Ptr = 0;
std::string page_name;

// Off-screen installed Article retained by the native list enumerator.
// The pointer is captured from the exact ArticleManager item which passed
// the game's CurrTunings matcher while the first page scans its hidden suffix.
// It is consumed only at the native no-visible-selection exit of __stock__.
static volatile LONG g_tuneGroupsStockFallbackActive = 0;
static volatile DWORD g_tuneGroupsHiddenSelectedCandidate = 0;
static volatile DWORD g_tuneGroupsHiddenSelectedArticle = 0;
static DWORD g_tuneGroupsNativeGameStringNotEqual = 0x6964B9;
static DWORD g_tuneGroupsNativeGameStringCopy = 0x696097;

// Native sub_6964B9 compares two GameString objects and returns zero when
// equal, one when different. Use the game's own __stock__ GameString object
// (0x6CE4CF), not a reconstructed UI string or a C-string pointer.
static int TuneGroups_NativeGameStringNotEqual(DWORD left, DWORD right)
{
    int result = 1;
    __asm
    {
        mov eax, left
        mov edx, right
        call dword ptr [g_tuneGroupsNativeGameStringNotEqual]
        mov result, eax
    }
    return result;
}

static int __cdecl TuneGroups_ShouldUseHiddenStockArticle(DWORD clickedRow, DWORD garageMode)
{
    if (clickedRow != 0 || !pagination_active || pagination_root_mode || entry_offset != 0)
        return 0;
    if (g_tuneGroupsHiddenSelectedArticle == 0)
        return 0;

    const bool stockSentinel = TuneGroups_NativeGameStringNotEqual(
        0x795DE4 + 0x38, 0x6CE4CF) == 0;
    const bool activeTuningPage = pagination_active && !pagination_root_mode && entry_offset == 0;
    return TuneGroupsStockSelectionPolicy::ShouldRecoverAtNativeNoSelection(
        clickedRow, activeTuningPage, stockSentinel,
        g_tuneGroupsHiddenSelectedArticle != 0,
        static_cast<BYTE>(garageMode)) ? 1 : 0;
}

// Hooked only at 0x534433: the native code has already recognized the
// __stock__ row and failed to find an installed marker in visible rows 1..N.
// Read the actual clicked row from sub_533B60's stack frame, then re-enter the
// native stock-application tail with EDI=0 so row zero is used for setup data.
static __declspec(naked) void a_TuneGroups_StockNoVisibleSelectionFallback()
{
    __asm
    {
        pushfd
        pushad

        // After PUSHFD/PUSHAD, [ESP+2B8h] is the native row-index local at
        // [original ESP+294h], and [ESP+10h] is the saved original EBX (BL=mode).
        mov eax, dword ptr [esp + 2B8h]
        movzx edx, byte ptr [esp + 10h]
        push edx
        push eax
        call TuneGroups_ShouldUseHiddenStockArticle
        add esp, 8
        mov dword ptr [esp + 1Ch], eax

        popad
        popfd
        test eax, eax
        jz native_exit

        mov g_tuneGroupsStockFallbackActive, 1
        xor edi, edi
        push 05342D4h
        retn

    native_exit:
        test bl, bl
        jnz play_native_sound
        push 0533CABh
        retn

    play_native_sound:
        push 0534185h
        retn
    }
}

// Native 0x534338 copies the selected row's Article ID into the temporary
// passed to sub_5D7F30. On the fallback path only, replace the source with the
// Article object captured during the real list scan. All 13 GUI row records
// remain untouched; no button is moved, hidden, or disabled.
static __declspec(naked) void a_TuneGroups_StockInstalledPartSource()
{
    __asm
    {
        cmp g_tuneGroupsStockFallbackActive, 0
        je copy_native_row_id

        mov g_tuneGroupsStockFallbackActive, 0
        mov edx, dword ptr [g_tuneGroupsHiddenSelectedArticle]
        test edx, edx
        jnz copy_hidden_article_id

        push 0534433h
        retn

    copy_hidden_article_id:
        call dword ptr [g_tuneGroupsNativeGameStringCopy]
        push 053433Dh
        retn

    copy_native_row_id:
        call dword ptr [g_tuneGroupsNativeGameStringCopy]
        push 053433Dh
        retn
    }
}

int PaginationMaxOffset()
{
	// Use the capacity measured on the first page build for this category.
	// Do not recalculate it from the current page: the final page may contain
	// fewer entries, which must not increase the maximum offset.
	int visible = pagination_viewport_capacity;
	if (visible <= 0 || visible > 13)
		visible = 13;

	const int maxOffset = pagination_total_count - visible;
	return maxOffset > 0 ? maxOffset : 0;
}

bool IsPaginatedGaragePage(const std::string& name)
{
	// Page identifiers recovered from the Crashday IDB / executable string table.
	static const char* tuningPages[] =
	{
		"performance", "crashpower", "armor", "suspension", "fbumper",
		"rbumper", "sidekit", "hood", "rearwing", "paint"
	};

	for (const char* page : tuningPages)
	{
		if (name == page)
			return true;
	}

	// Additional tungrp pages use the same native article enumerator and
	// therefore participate in the existing pagination implementation.
	if (TuneGroups_IsCustomGroupPage(name))
		return true;

	// The wheels root exposes style pages; each style page is enumerated by
	// the same list helper (wheels_defaults / sports / supersports / offroad).
	return name == "wheels" ||
		name == "wheels_defaults" ||
		name == "wheels_sports" ||
		name == "wheels_supersports" ||
		name == "wheels_offroad" ||
		name.compare(0, 14, "wheels_sports_") == 0 ||
		name.compare(0, 19, "wheels_supersports_") == 0 ||
		name.compare(0, 15, "wheels_offroad_") == 0 ||
		name.compare(0, 16, "wheels_defaults_") == 0;
}

int PaginationCanScrollDown()
{
	return (pagination_active && entry_offset < PaginationMaxOffset()) ? 1 : 0;
}

void CapturePaginationCursorForScroll(int direction)
{
	pagination_cursor_restore = injector::ReadMemory<int>(0x795DC0);
	if (pagination_cursor_restore < 0)
		pagination_cursor_restore = 0;
	pagination_scroll_direction = direction;
	pagination_cursor_restore_pending = true;
}

int PaginationShouldSkipEntry(int listType)
{
	pagination_current_list_type = listType;
    if (!pagination_active || pagination_root_mode)
		return 0;

	// This is before row construction. Count every source item that passed
	// the early game filters, but only use this hook to protect the fixed
	// 13-row UI buffer. Offset skipping happens after the row is fully built.
	++pagination_total_count;
	return injector::ReadMemory<int>(0x795DBC) >= 13;
}

int PaginationShouldSkipCompletedEntry()
{
    if (!pagination_active || pagination_root_mode || pagination_skip_remaining <= 0)
		return 0;

	// The original tuning matcher has already populated this row's selected
	// marker at 0x53050A. Capture it before the row slot is reused by the next
	// source item. Only type 5 (wheels) uses a separate native matcher at 0x530769.
	if (pagination_current_list_type != 5)
	{
		const int row = injector::ReadMemory<int>(0x795DBC);
		if (row >= 0 && row < 13 &&
			injector::ReadMemory<BYTE>(0x795E2C + row * 0x4C) == 1)
		{
			pagination_hidden_selected_found = true;
		}
	}

	--pagination_skip_remaining;

	// The game may already have reset 0x795DC0 to zero while starting the
	// rebuild. Never sample that transient value: restore the cursor captured
	// by the arrow callback before the next source item reuses this row slot.
	if (pagination_cursor_restore_pending)
		injector::WriteMemory<int>(0x795DC0, pagination_cursor_restore);

	return 1;
}

void RestoreCapturedPaginationCursorDuringBuild()
{
	if (pagination_active && has_pages && pagination_cursor_restore_pending)
		injector::WriteMemory<int>(0x795DC0, pagination_cursor_restore);
}

// In the original enumerator, [ESP+0xCC] is the list/article type.
// Type 5 is the wheel=default list (verified at the type-5 checks around
// 0x530105, 0x530629 and the call site at 0x532A91). The game normally
// reserves row 13 for the current car's stock wheel when 12 rows are filled.
// That reservation must be bypassed for every build of this list, including
// the initial open where the GUI page name/depth may not yet be stable.
void __declspec(naked) a_WheelDefaultStockReservation()
{
	__asm
	{
		// 0x5303FF is the start of the original 7-byte CMP instruction.
		// The list type is available in this function's original stack frame.
		// Do not depend on GUI page-name/depth state: type 5 uniquely identifies
		// wheels-defaults here and is valid on the very first enumeration.
		cmp byte ptr [esp + 0xCC], 0x05
		je bypass_reservation

		// Preserve the original reservation path for every other list type:
		// CMP [0x795DBC], 12; JNE 0x530463.
		cmp dword ptr ds:[0x795DBC], 0x0C
		jne continue_enumerator

		// Full original selected-stock-wheel lookup and register setup.
		push 0x530408
		retn

	bypass_reservation:
	continue_enumerator:
		// Continue with normal candidate construction; the wheel is now
		// emitted only at its actual source-list position.
		push 0x530463
		retn
	}
}

int PaginationShouldSkipAuxiliaryEntry()
{
    if (!pagination_active || pagination_root_mode)
		return 0;

	++pagination_total_count;
	if (pagination_skip_remaining > 0)
	{
		--pagination_skip_remaining;
		return 1;
	}

	return 0;
}

void ResetPaginationForPageIdentity(const std::string& nextPageName,
                                    int nextPageLevel,
                                    bool forceFreshBuild)
{
    const bool identityChanged = nextPageName != pagination_page_name ||
        nextPageLevel != pagination_page_level;
    if (!identityChanged && !forceFreshBuild)
        return;

    const bool previousWasRoot = pagination_page_name == "toplevel";
    const bool nextIsRoot = TuneGroups_IsRootGroupPage(nextPageName);
    const int currentCarIndex = static_cast<int>(injector::ReadMemory<WORD>(0x78ED16));
    const int currentGameMode = static_cast<int>(injector::ReadMemory<BYTE>(0x78ED10));

    // Capture the selected root row as a logical index before leaving the root.
    // The viewport offset and selected row together identify the exact group,
    // even when that group is on a later page of the 13-row root sequence.
    const int currentSelectedRow = previousWasRoot
        ? injector::ReadMemory<int>(0x795DC0) : -1;
    const bool returningToRoot = identityChanged && !previousWasRoot && nextIsRoot;
    const bool savedRootContextMatches = pagination_saved_root_scroll.valid &&
        pagination_saved_root_scroll.carIndex == currentCarIndex &&
        pagination_saved_root_scroll.gameMode == currentGameMode;
    const int savedRootLogicalCursor = returningToRoot && savedRootContextMatches
        ? pagination_saved_root_scroll.selectedLogicalIndex : -1;

    // entry_offset is shared by the native category root and the article list.
    // Save/restore only across a real navigation transition; the child article
    // page still starts at offset zero. RootVisibleCategoryCount later clamps
    // the restored offset against the current car's filtered category count.
    entry_offset = TuneGroupsRootScrollState::ResolvePageTransition(
        pagination_saved_root_scroll,
        identityChanged,
        has_pages,
        previousWasRoot,
        nextIsRoot,
        entry_offset,
        currentCarIndex,
        currentGameMode,
        currentSelectedRow);

    if (returningToRoot && savedRootLogicalCursor >= 0)
    {
        pagination_root_cursor_target_logical = savedRootLogicalCursor;
        pagination_root_navigation_cursor_pending = true;
    }

    pagination_viewport_capacity = 0;
    pagination_page_name = nextPageName;
    pagination_page_level = nextPageLevel;
}

void BeginPaginationPageBuild()
{
    // Clear the previous custom group's ArticleType before any page dispatcher
    // runs. The custom-page hook at 0x53090E assigns it again for the page
    // being built; vanilla pages must not inherit a stale custom ArticleType.
    g_tuneGroupArticleType = 0;
	level_page = injector::ReadMemory<int>(0x795D38);
	page_name = GetString(injector::ReadMemory<void*>(0x795D28));
	if (page_name == "toplevel")
		TuneGroups_BeginRootPageBuild();

	// A normal category/page transition starts a fresh focus context. During
	// an arrow-button rebuild has_pages remains set, so keep the saved cursor.
	if (!has_pages)
	{
		pagination_cursor_restore_pending = false;
		pagination_scroll_direction = 0;
        pagination_root_navigation_cursor_pending = false;
        pagination_root_cursor_target_logical = -1;
	}

    // The root viewport has its own saved offset; the active article list does
    // not inherit it. Restore it only when navigation returns to toplevel.
    ResetPaginationForPageIdentity(page_name, level_page, !has_pages);

	pagination_total_count = 0;
	available_entries = 0;
    pagination_root_mode = TuneGroups_IsRootGroupPage(page_name);
    pagination_skip_remaining = pagination_root_mode ? 0 : entry_offset;
	pagination_hidden_selected_found = false;
    g_tuneGroupsHiddenSelectedCandidate = 0;
    g_tuneGroupsHiddenSelectedArticle = 0;
    g_tuneGroupsStockFallbackActive = 0;
	pagination_current_list_type = -1;
    pagination_active = pagination_root_mode ||
        (level_page > 0 && IsPaginatedGaragePage(page_name));
}

// 0x5308ED: replay the game's page-name copy, then initialize our logical
// pagination state before the common list enumerator starts at 0x52FE35.
void __declspec(naked) a_BeginPaginationPageBuild()
{
	__asm
	{
		// 0x5308ED normally copies the current page name into Garage.PageName.
		// That copy is redundant during an arrow rebuild and causes the garage
		// navigation controls (including btnGarageBack) to refresh. Keep it for
		// real category/page changes, but leave the existing path untouched when
		// has_pages marks a pagination-only rebuild.
		cmp has_pages, 0
		jne skip_page_path_update
		call sub_695F1D

	skip_page_path_update:
		pushfd
		pushad
		call BeginPaginationPageBuild
		popad
		popfd

		push 0x5308F2
		retn

	sub_695F1D:
		push 0x695F1D
		retn
	}
}

// 0x530463 is reached after the game's early item filters. It counts logical
// entries and protects the 13-row UI buffer. It must not skip page-offset
// entries here, because the wheel-default-specific code still runs afterward.
void __declspec(naked) a_EntriesList()
{
	__asm
	{
		// The original list/article type is still at [ESP+0xCC] here.
		// Pass it through so hidden-item matching follows the native type-1/
		// type-5 exceptions instead of applying tuning matching indiscriminately.
		movzx eax, byte ptr [esp + 0xCC]
		pushfd
		pushad
		push eax
		call PaginationShouldSkipEntry
		add esp, 4
		mov [esp + 0x1C], eax
		popad
		popfd

		test eax, eax
		jnz skip_entry

		// Original instructions at 0x530463.
		movsx ecx, di
		mov eax, esi
		mov edx, ecx
		push 0x53046A
		retn

	skip_entry:
		// Entries after the 13-row UI buffer are not materialized. Still run
		// the exact native tuning-part matcher (same item lookup, string copy,
		// current-car field and sub_676250 comparison as 0x5304E1..0x53050A)
		// so the row-zero fallback is suppressed only when a selected part is
		// genuinely located outside the visible page.
		cmp pagination_active, 0
		je skip_source_entry
		cmp pagination_current_list_type, 5
		je skip_source_entry

		pushad
		movsx ecx, di
		mov eax, esi
		mov edx, ecx
		mov ebp, 06926E0h
		call ebp
        mov dword ptr [g_tuneGroupsHiddenSelectedCandidate], eax
		xor ebx, ebx
		mov ecx, 0FFFFFFFFh
		mov edx, eax
		lea eax, pagination_match_temp
		mov ebp, 0696097h
		call ebp

		mov edx, dword ptr ds:[0x78ED14]
		sar edx, 10h
		imul edx, edx, 70h
		add edx, 78ED18h
		lea ecx, [edx + 14h]
		mov edx, eax
		mov eax, ecx
		mov ebp, 0676250h
		call ebp
		test al, al
		jz hidden_match_done
		mov pagination_hidden_selected_found, 1
        // Capture only on page zero: that is where the native __stock__ row
        // is present and where the off-screen suffix is scanned. The native
        // article list is already filtered for the active custom ArticleType;
        // the CurrTunings matcher above is the authoritative installed check.
        cmp entry_offset, 0
        jne hidden_match_done
        mov ecx, dword ptr [g_tuneGroupsHiddenSelectedCandidate]
        test ecx, ecx
        jz hidden_match_done
        // Keep the first native candidate, matching the stock handler's
        // own forward scan order if malformed data contains duplicate IDs.
        cmp dword ptr [g_tuneGroupsHiddenSelectedArticle], 0
        jne hidden_match_done
        mov eax, dword ptr [g_tuneGroupsHiddenSelectedCandidate]
        mov dword ptr [g_tuneGroupsHiddenSelectedArticle], eax

	hidden_match_done:
		lea eax, pagination_match_temp
		xor edx, edx
		mov ebp, 06959C9h
		call ebp
		popad

	skip_source_entry:
		push 0x52FE84
		retn
	}
}

// The enumerator may prepend an auxiliary row for some list types. Hook its
// construction entry before it writes into the 13-row UI buffer. Type 5
// (wheel defaults) bypasses this path in the original executable.
void __declspec(naked) a_AuxiliaryEntryPagination()
{
	__asm
	{
		pushfd
		pushad
		call PaginationShouldSkipAuxiliaryEntry
		mov [esp + 0x1C], eax
		popad
		popfd

		test eax, eax
		jnz skip_auxiliary_row

		// Original instruction at 0x52FEEF.
		mov ebx, 0x6CD709
		push 0x52FEF4
		retn

	skip_auxiliary_row:
		push 0x52FE35
		retn
	}
}

// 0x530659 is the row-commit point. All original per-item logic has already
// run, including type-5 wheel matching and wheel size/availability checks.
// Offset rows are discarded here without incrementing the visible row count;
// later entries overwrite the same slot. Paginated lists continue scanning.
void __declspec(naked) a_EntriesListCountContinue()
{
	__asm
	{
		cmp pagination_active, 0
		jne paginated_list

		// Original instruction sequence for non-paginated lists. Keep this
		// path byte-for-byte equivalent in behavior and do not clobber EAX.
		mov ecx, dword ptr ds:[0x795DBC]
		inc ecx
		mov dword ptr ds:[0x795DBC], ecx
		cmp ecx, 0xD
		jne continue_scan
		push 0x53066F
		retn

	paginated_list:
		pushfd
		pushad
		call PaginationShouldSkipCompletedEntry
		mov [esp + 0x1C], eax
		popad
		popfd

		test eax, eax
		jnz continue_scan

		mov ecx, dword ptr ds:[0x795DBC]
		inc ecx
		mov dword ptr ds:[0x795DBC], ecx

	continue_scan:
		push 0x52FE84
		retn
	}
}

// Original 0x530834 fallback selects the current row whenever the old
// cursor points at an uninitialized/disabled row. During pagination rebuilds
// this may be row zero even when the correct fallback is the previous row.
// Keep the saved cursor until EntriesList_MainFunc restores the nearest
// selectable button after all 13 rows have been rebuilt.
void __declspec(naked) a_PaginationCursorFallback()
{
	__asm
	{
		cmp pagination_active, 0
		je original_fallback
		cmp has_pages, 0
		je original_fallback
		cmp pagination_cursor_restore_pending, 0
		je original_fallback

		pushfd
		pushad
		call RestoreCapturedPaginationCursorDuringBuild
		popad
		popfd
		push 0x53083E
		retn

	original_fallback:
		// Original instructions at 0x530834 and 0x530839.
		mov eax, dword ptr ds:[0x795DBC]
		mov dword ptr ds:[0x795DC0], eax
		push 0x53083E
		retn
	}
}

// At 0x530843 the original code marks the first row as selected when no
// visible row has the installed-part flag. Do not do that when our skipped
// prefix/suffix scan already found the installed tuning part off-screen.
void __declspec(naked) a_PaginationSelectedMarkerFallback()
{
	__asm
	{
		// The original fallback is retained on the first page so the game's
		// native first-item/default selection behavior remains intact.
		// On later pages it must never mark row zero merely because the actual
		// installed part is outside this 13-row viewport. A native match on a
		// visible row has already been written by 0x53050A and bypasses this
		// fallback before reaching the hook.
		cmp pagination_active, 0
		je original_row_zero_fallback

		cmp entry_offset, 0
		jne suppress_row_zero_fallback
		cmp pagination_hidden_selected_found, 0
		jne suppress_row_zero_fallback

	original_row_zero_fallback:
		mov byte ptr ds:[0x795E2C], 1

	suppress_row_zero_fallback:
		push 0x53084A
		retn
	}
}

int GetFirstAvailableButton();
void RestorePaginationCursorAfterRebuild();

// 0x5306D0 is the final temporary-string destructor call in sub_52FDF0.
// At this point all 13-row availability bytes are final. Restore the cursor
// here, before sub_530880 performs its final first-available fallback.
void __declspec(naked) a_PaginationListBuildComplete()
{
	__asm
	{
		// Replay original instructions at 0x5306D0.
		lea eax, [esp + 0x20]
		xor edx, edx
		mov ecx, 06959C9h
		call ecx

		pushfd
		pushad
		call RestorePaginationCursorAfterRebuild
		popad
		popfd

		// Resume at the original stack-frame epilogue.
		push 0x5306D5
		retn
	}
}

void __declspec(naked) a_BtnUpDownElemsDeclr()
{
	__asm
	{
		call sub_6959C9

		// declaring the UI elements
		mov ebx, -1
		mov edx, dword ptr [btnListUp_Name]
		lea eax, [esp + 0x8B0]
		call sub_69586C
		mov edx, eax
		mov eax, ecx
		call sub_49B170
		mov ds:[btnListUp_Ptr], eax
		xor edx, edx
		lea eax, [esp + 0x8B0]
		call sub_6959C9

		mov ebx, -1
		mov edx, dword ptr [btnListDown_Name]
		lea eax, [esp + 0x8D0]
		call sub_69586C
		mov edx, eax
		mov eax, ecx
		call sub_49B170
		mov ds:[btnListDown_Ptr], eax
		xor edx, edx
		lea eax, [esp + 0x8D0]
		call sub_6959C9

		// assigning the functions to the UI elements
		mov ebx, -1
		mov edx, dword ptr [btnListUp_Name]
		lea eax, [esp + 0x8F0]
		call sub_69586C
		mov ebx, btnListUp_Func
		mov edx, eax
		mov eax, ecx
		call sub_4A0410
		mov ds:[btnListUp_Ptr], eax
		xor edx, edx
		lea eax, [esp + 0x8F0]
		call sub_6959C9

		mov ebx, -1
		mov edx, dword ptr [btnListDown_Name]
		lea eax, [esp + 0x920]
		call sub_69586C
		mov ebx, btnListDown_Func
		mov edx, eax
		mov eax, ecx
		call sub_4A0410
		mov ds:[btnListDown_Ptr], eax
		xor edx, edx
		lea eax, [esp + 0x920]
		call sub_6959C9

		jmp loc_537681

	btnListDown_Func:
		push ebx
		push ecx
		push esi
		push edi
		sub esp, 0x40
		cmp dl, 03
		jne skip

		mov eax, cursel
		cmp last_available_btn, -1
		je check_down_limit
		cmp eax, last_available_btn
		jb skip

	check_down_limit:

		pushfd
		pushad
		call PaginationCanScrollDown
		mov [esp + 0x1C], eax
		popad
		popfd
		test eax, eax
		jz skip
		jmp inc_entry_offset

	btnListUp_Func:
		push ebx
		push ecx
		push esi
		push edi
		sub esp, 0x40
		cmp dl, 03
		jne skip

		// Root categories now share the same sliding logical viewport as
		// article lists. Use the first selectable row, never a fixed row 11/12
		// boundary, because custom groups can appear anywhere in the sequence.
		pushfd
		pushad
		call GetFirstAvailableButton
		mov [esp + 0x1C], eax
		popad
		popfd
		cmp eax, -1
		je check_up_limit
		cmp cursel, eax
		ja skip

	check_up_limit:
		cmp entry_offset, 0
		jle skip
		jmp dec_entry_offset

	dec_entry_offset:
		pushfd
		pushad
		push -1
		call CapturePaginationCursorForScroll
		add esp, 4
		popad
		popfd
		mov byte ptr [has_pages], 1
		dec entry_offset

		mov ebx, -1
		lea edx, page_name
		mov eax, esp
		mov ecx, 0x69586C
		call ecx

		xor edx, edx
		mov ecx, 0x530880
		call ecx

		mov eax, esp
		xor edx, edx
		mov ecx, 0x6959C9
		call ecx

		mov byte ptr [has_pages], 0
		jmp skip

	inc_entry_offset:
		pushfd
		pushad
		push 1
		call CapturePaginationCursorForScroll
		add esp, 4
		popad
		popfd
		mov byte ptr [has_pages], 1
		inc entry_offset

		mov ebx, -1
		lea edx, page_name
		mov eax, esp
		mov ecx, 0x69586C
		call ecx

		xor edx, edx
		mov ecx, 0x530880
		call ecx

		mov eax, esp
		xor edx, edx
		mov ecx, 0x6959C9
		call ecx

		mov byte ptr [has_pages], 0
		jmp skip

	skip:
		add esp, 0x40
		pop edi
		pop esi
		pop ecx
		pop ebx
		retn

	sub_695AA9:
		push 0x695AA9
		retn

	sub_695DB9:
		push 0x695DB9
		retn

	sub_69586C:
		push 0x69586C
		retn

	sub_6959C9:
		push 0x6959C9
		retn

	sub_49B170:
		push 0x49B170
		retn

	loc_537681:
		push 0x537681
		retn

	sub_4A0410:
		push 0x4A0410
		retn

	sub_52CE50:
		push 0x52CE50
		retn

	sub_539A0F:
		push 0x539A0F
		retn

	sub_4AF990:
		push 0x4AF990
		retn

	sub_672700:
		push 0x672700
		retn

	sub_5E4D20:
		push 0x5E4D20
		retn
	}
}

void __declspec(naked) a_PageCheck()
{
	__asm
	{
		cmp has_pages, 0
		je normal_page_build

		// This is the page rebuild caused by a pagination arrow. Restore the
		// pre-scroll cursor instead of allowing the rebuild's EDI value to
		// overwrite 0x795DC0.
		pushfd
		pushad
		call RestoreCapturedPaginationCursorDuringBuild
		popad
		popfd
		push 0x530900
		retn

	normal_page_build:
		cmp entry_offset, 0
		je store_game_cursor
		mov edi, last_available_btn
		cmp edi, 0
		jge continue_page_build
		xor edi, edi
		push 0x530900
		retn

	store_game_cursor:
		mov ds:[0x795DC0], edi

	continue_page_build:
		push 0x530900
		retn
	}
}

void __declspec(naked) a_PageCheck2()
{
	__asm
	{
		cmp has_pages, 0
		je normal_list_build

		// The common list enumerator initially zeros ECX. During pagination,
		// explicitly restore the cursor captured before invoking the rebuild.
		pushfd
		pushad
		call RestoreCapturedPaginationCursorDuringBuild
		popad
		popfd
		push 0x52FE2D
		retn

	normal_list_build:
		cmp entry_offset, 0
		je store_game_cursor
		mov ecx, last_available_btn
		cmp ecx, 0
		jge continue_list_build
		xor ecx, ecx
		push 0x52FE2D
		retn

	store_game_cursor:
		mov ds:[0x795DC0], ecx

	continue_list_build:
		push 0x52FE2D
		retn
	}
}

int GetFirstAvailableButton()
{
	static const uintptr_t buttonPointerAddresses[13] =
	{
		0x78EBB4, 0x78EBB8, 0x78EBBC, 0x78EBC0, 0x78EBC4,
		0x78EBC8, 0x78EBCC, 0x78EBD0, 0x78EBD4, 0x78EBD8,
		0x78EBDC, 0x78EBE0, 0x78EBE4
	};
	const int scanCount = TuneGroupsRootSequence::VisibleButtonCount(available_entries);

	for (int i = 0; i < scanCount; ++i)
	{
		const DWORD button = injector::ReadMemory<DWORD>(buttonPointerAddresses[i]);
		if (button == 0)
			continue;

		if (injector::ReadMemory<BYTE>(button + 0x54) == 1)
			return i;
	}

	return -1;
}

int GetLastAvailableButton()
{
	static const uintptr_t buttonPointerAddresses[13] =
	{
		0x78EBB4, 0x78EBB8, 0x78EBBC, 0x78EBC0, 0x78EBC4,
		0x78EBC8, 0x78EBCC, 0x78EBD0, 0x78EBD4, 0x78EBD8,
		0x78EBDC, 0x78EBE0, 0x78EBE4
	};
	const int scanCount = TuneGroupsRootSequence::VisibleButtonCount(available_entries);

	for (int i = scanCount - 1; i >= 0; --i)
	{
		const DWORD button = injector::ReadMemory<DWORD>(buttonPointerAddresses[i]);
		if (button == 0)
			continue;

		if (injector::ReadMemory<BYTE>(button + 0x54) == 1)
			return i;
	}

	return -1;
}

// The original list builder and its disabled-row fallback use the row's
// availability byte at 0x795DE4 + index*0x4C (see 0x530637..0x530653).
// GUI button state is not authoritative while a page is being reconstructed.
int GetAvailableListEntryAt(int index)
{
	if (index < 0 || index >= 13)
		return 0;
	return injector::ReadMemory<BYTE>(0x795DE4 + index * 0x4C) != 0 ? 1 : 0;
}

int FindDirectionalAvailableListEntry(int direction, int rowCount)
{
	if (rowCount < 0)
		rowCount = 0;
	if (rowCount > 13)
		rowCount = 13;

	unsigned char availability[13] = {};
	for (int i = 0; i < rowCount; ++i)
		availability[i] = GetAvailableListEntryAt(i) ? 1 : 0;

	return TuneGroupsRootSequence::FindDirectionalAvailableRow(
		availability, rowCount, direction);
}

int GetAvailableButtonAt(int index, bool* buttonExists = nullptr)
{
	static const uintptr_t buttonPointerAddresses[13] =
	{
		0x78EBB4, 0x78EBB8, 0x78EBBC, 0x78EBC0, 0x78EBC4,
		0x78EBC8, 0x78EBCC, 0x78EBD0, 0x78EBD4, 0x78EBD8,
		0x78EBDC, 0x78EBE0, 0x78EBE4
	};

	if (buttonExists)
		*buttonExists = false;
	if (index < 0 || index >= 13)
		return 0;

	const DWORD button = injector::ReadMemory<DWORD>(buttonPointerAddresses[index]);
	if (button == 0)
		return 0;

	if (buttonExists)
		*buttonExists = true;
	return injector::ReadMemory<BYTE>(button + 0x54) == 1 ? 1 : 0;
}

int FindNearestAvailableButton(int preferred, int direction, int rowCount, bool* anyButtonExists)
{
	if (anyButtonExists)
		*anyButtonExists = false;
	if (rowCount < 0)
		rowCount = 0;
	if (rowCount > 13)
		rowCount = 13;
	if (rowCount == 0)
		return -1;

	if (preferred < 0)
		preferred = direction > 0 ? rowCount - 1 : 0;
	if (preferred >= rowCount)
		preferred = rowCount - 1;

	// Moving down: keep focus on the closest available row at or above the
	// requested row. Moving up: use the closest available row at or below it.
	// This prevents an unavailable newly exposed item from sending focus to 0.
	if (direction >= 0)
	{
		for (int i = preferred; i >= 0; --i)
		{
			bool exists = false;
			if (GetAvailableButtonAt(i, &exists))
				return i;
			if (exists && anyButtonExists)
				*anyButtonExists = true;
		}
		for (int i = preferred + 1; i < rowCount; ++i)
		{
			bool exists = false;
			if (GetAvailableButtonAt(i, &exists))
				return i;
			if (exists && anyButtonExists)
				*anyButtonExists = true;
		}
	}
	else
	{
		for (int i = preferred; i < rowCount; ++i)
		{
			bool exists = false;
			if (GetAvailableButtonAt(i, &exists))
				return i;
			if (exists && anyButtonExists)
				*anyButtonExists = true;
		}
		for (int i = preferred - 1; i >= 0; --i)
		{
			bool exists = false;
			if (GetAvailableButtonAt(i, &exists))
				return i;
			if (exists && anyButtonExists)
				*anyButtonExists = true;
		}
	}

	return -1;
}

void RestorePaginationCursorAfterRebuild()
{
	if (!pagination_cursor_restore_pending)
		return;
	if (pagination_root_mode)
		return; // The root list restores focus by logical group, not article row.
	if (!pagination_active)
	{
		pagination_cursor_restore_pending = false;
		return;
	}

	// Read the final row count and the exact availability bytes produced by
	// the native enumerator. Do not inspect GUI button +0x54: those controls
	// may still carry stale state during the synchronous page rebuild.
	int rowCount = injector::ReadMemory<int>(0x795DBC);
	if (rowCount <= 0)
		return; // The rebuild has not produced its list rows yet.
	if (rowCount > 13)
		rowCount = 13;

	const int restored = FindDirectionalAvailableListEntry(
		pagination_scroll_direction, rowCount);
	if (restored >= 0)
	{
		injector::WriteMemory<int>(0x795DC0, restored);
		cursel = restored;
	}

	// If no row is available, do not manufacture row zero as a selection.
	pagination_cursor_restore_pending = false;
}

void RestoreRootGroupCursorAfterRebuild()
{
	if (!pagination_root_mode || !pagination_cursor_restore_pending)
		return;

	int rowCount = injector::ReadMemory<int>(0x795DBC);
	if (rowCount < 0)
		rowCount = 0;
	if (rowCount > 13)
		rowCount = 13;

	// The root page is now a true sliding window over native and custom rows.
	// Restore focus to the new directional edge using the same native row
	// availability byte as normal article-list pagination.
	const int restored = FindDirectionalAvailableListEntry(
		pagination_scroll_direction, rowCount);
	if (restored >= 0)
	{
		injector::WriteMemory<int>(0x795DC0, restored);
		cursel = restored;
	}

	pagination_cursor_restore_pending = false;
}

// The original root builder resets 0x795DC0 to zero on every rebuild, then
// runs its own top-first availability fallback after row rendering. The root
// row records are complete immediately before the native sub_52EC40 renderer;
// choose the directional edge there so the renderer applies its highlight to
// the correct widget. If no row is selectable, leave the cursor untouched.
void RestoreRootGroupCursorBeforeRender()
{
    if (!pagination_active || !pagination_root_mode)
        return;

    int rowCount = injector::ReadMemory<int>(0x795DBC);
    if (rowCount < 0)
        rowCount = 0;
    if (rowCount > 13)
        rowCount = 13;

    // Back from a group is a navigation transition, not an arrow rebuild.
    // Restore the exact logical category that was selected before entering it.
    if (pagination_root_navigation_cursor_pending)
    {
        unsigned char availability[13] = {};
        for (int i = 0; i < rowCount; ++i)
            availability[i] = GetAvailableListEntryAt(i) ? 1 : 0;

        const int restored = TuneGroupsRootScrollState::ResolveVisibleCursorRow(
            pagination_root_cursor_target_logical, entry_offset,
            availability, rowCount);
        if (restored < 0)
            return;

        injector::WriteMemory<int>(0x795DC0, restored);
        cursel = restored;
        pagination_root_navigation_cursor_pending = false;
        pagination_root_cursor_target_logical = -1;
        return;
    }

    // Directional focus for root pagination arrows remains unchanged.
    if (!has_pages || !pagination_cursor_restore_pending)
        return;

    const int restored = FindDirectionalAvailableListEntry(
        pagination_scroll_direction, rowCount);
    if (restored < 0)
        return;

    injector::WriteMemory<int>(0x795DC0, restored);
    cursel = restored;
    pagination_cursor_restore_pending = false;
}

// 0x530E3E is the native CALL sub_52EC40. The root rows and their availability
// bytes are fully populated at this point, but the native renderer has not yet
// applied the selected-row highlight. Set the directional cursor BEFORE calling
// it, so sub_52EC40 highlights the correct row instead of visually selecting
// row zero and leaving only Garage.SelectedIndex updated afterwards.
// The original top-first fallback at 0x530E43 then runs unchanged and skips its
// scan when the selected row is already available. Ordinary opens and
// non-root menus are completely untouched.
static const DWORD g_tuneGroupsNativeRootRender = 0x52EC40;
void __declspec(naked) a_RootPaginationCursorBeforeRender()
{
	__asm
	{
		// All category rows have been committed before this original CALL.
		// Restore focus before the renderer consumes Garage.SelectedIndex.
		pushfd
		pushad
		call RestoreRootGroupCursorBeforeRender
		popad
		popfd

		call dword ptr [g_tuneGroupsNativeRootRender]
		// Continue at the original CMP [0x795DC0],0 and native fallback.
		push 0530E43h
		retn
	}
}

void EntriesList_MainFunc()
{
	level_page = injector::ReadMemory<int>(0x795D38);
	page_name = GetString(injector::ReadMemory<void*>(0x795D28));
	pagination_root_mode = TuneGroups_IsRootGroupPage(page_name);
	pagination_active = pagination_root_mode ||
		(level_page > 0 && IsPaginatedGaragePage(page_name));

	// 0x795D1C is the exact visibility gate for the regular Garage UI. Career
	// Shop (mode 2) shares these arrow widgets and pager callbacks, but does not
	// set that Garage-only byte. Do not let the Garage flag hide Shop arrows;
	// both menus still require a supported paginated list with actual overflow.
	const BYTE currentMenuMode = injector::ReadMemory<BYTE>(0x78ED10);
	const BYTE garageArrowModeFlag = injector::ReadMemory<BYTE>(0x795D1C);
	const bool listArrowModeEnabled =
		TuneGroupsRootSequence::IsArrowVisibilityModeEnabled(
			currentMenuMode, garageArrowModeFlag);

	// Keep state coherent even if the game changes the active page through a
	// route that does not pass through our normal page-build entry hook.
	if (page_name != pagination_page_name || level_page != pagination_page_level)
	{
        ResetPaginationForPageIdentity(page_name, level_page, false);
		pagination_total_count = 0;
		pagination_skip_remaining = 0;
		pagination_hidden_selected_found = false;
		pagination_current_list_type = -1;
		available_entries = 0;
		pagination_active = pagination_root_mode ||
			(level_page > 0 && IsPaginatedGaragePage(page_name));
		pagination_cursor_restore_pending = false;
		pagination_scroll_direction = 0;
	}

	if (level_page <= 0 && !pagination_root_mode)
	{
		entry_offset = 0;
		available_entries = 0;
		last_available_btn = -1;
		pagination_total_count = 0;
		pagination_viewport_capacity = 0;
		pagination_hidden_selected_found = false;
		pagination_current_list_type = -1;
		pagination_cursor_restore_pending = false;
		pagination_scroll_direction = 0;

		if (btnListUp_Ptr)
		{
			injector::WriteMemory<BYTE>(btnListUp_Ptr + 0x54, false);
			injector::WriteMemory<BYTE>(btnListUp_Ptr + 0x55, false);
		}
		if (btnListDown_Ptr)
		{
			injector::WriteMemory<BYTE>(btnListDown_Ptr + 0x54, false);
			injector::WriteMemory<BYTE>(btnListDown_Ptr + 0x55, false);
		}
		return;
	}

	available_entries = injector::ReadMemory<int>(0x795DBC);
	if (available_entries < 0)
		available_entries = 0;
	if (available_entries > 13)
		available_entries = 13;

	if (pagination_root_mode)
	{
		// Root categories are not emitted by the generic article enumerator.
		// TuneGroups supplies the combined native/custom count; in Career Shop
		// the native buy/sell action is counted as the final logical item.
		pagination_total_count = TuneGroups_RootPaginationCount();
		pagination_viewport_capacity = TuneGroups_RootViewportCapacity();
		pagination_skip_remaining = 0;
		pagination_active = pagination_total_count > 0;
	}

	// Latch the true capacity from the first page only. In particular,
	// wheels-defaults may expose 12 rows in this game path even though the
	// shared backing array supports 13. A fixed 13-row assumption reduces its
	// scroll range; measuring every page would instead create empty tail pages.
	if (pagination_active && entry_offset == 0 &&
		pagination_viewport_capacity == 0 && available_entries > 0)
	{
		pagination_viewport_capacity = available_entries;
	}

	if (pagination_root_mode)
		RestoreRootGroupCursorAfterRebuild();
	else
		RestorePaginationCursorAfterRebuild();
	last_available_btn = GetLastAvailableButton();
	cursel = injector::ReadMemory<int>(0x795DC0);

	const int maxOffset = PaginationMaxOffset();
	// The list has a fixed 13-row viewport. Do not expose arrow controls for
	// 13 or fewer source entries, even on special lists whose measured native
	// row capacity is temporarily 12. The mode byte is an additional gate,
	// never a replacement for the actual overflow test.
	const bool hasMoreThanThirteenEntries = pagination_total_count > 13;
	const bool showPagination = pagination_active &&
		hasMoreThanThirteenEntries && maxOffset > 0;
	const bool showListArrowControls = listArrowModeEnabled && showPagination;

	if (!showPagination)
	{
		if (btnListUp_Ptr)
		{
			injector::WriteMemory<BYTE>(btnListUp_Ptr + 0x54, false);
			injector::WriteMemory<BYTE>(btnListUp_Ptr + 0x55, false);
		}
		if (btnListDown_Ptr)
		{
			injector::WriteMemory<BYTE>(btnListDown_Ptr + 0x54, false);
			injector::WriteMemory<BYTE>(btnListDown_Ptr + 0x55, false);
		}
		return;
	}

	bool canScrollUp = false;
	bool canScrollDown = false;
	const int first_available_btn = GetFirstAvailableButton();
	canScrollUp = (entry_offset > 0 &&
		(first_available_btn < 0 || cursel <= first_available_btn));
	canScrollDown = (entry_offset < maxOffset &&
		(last_available_btn < 0 || cursel >= last_available_btn));

	if (btnListUp_Ptr)
	{
		// The mode byte gates visibility, but does not override the need for
		// an actual additional page.
		injector::WriteMemory<BYTE>(btnListUp_Ptr + 0x55, showListArrowControls);
		injector::WriteMemory<BYTE>(btnListUp_Ptr + 0x54, canScrollUp);
	}
	if (btnListDown_Ptr)
	{
		injector::WriteMemory<BYTE>(btnListDown_Ptr + 0x55, showListArrowControls);
		injector::WriteMemory<BYTE>(btnListDown_Ptr + 0x54, canScrollDown);
	}
}

void __declspec(naked) a_EntriesList_MainFunc()
{
	__asm
	{
		call EntriesList_MainFunc
		cmp dword ptr ds:[0x7CD0E0], 0
		push 0x537D8C
		retn
	}
}

void XEntriesList()
{
	page_name.reserve(128);
	pagination_page_name.reserve(128);
	// Preserve the existing page path during arrow-button pagination, so the
	// garage Back/navigation controls are not refreshed as on a category change.
	injector::MakeJMP(0x5308ED, a_BeginPaginationPageBuild);
	// sub_530880 contains 17 distinct indirect setter callsites for
	// lblGarageMainSubCap. Intercept each call directly; the previous
	// per-widget shadow interface did not suppress the real call paths.
	injector::MakeJMP(0x005317D6, a_PaginationSubtitleSetter_005317D6);
	injector::MakeJMP(0x00531E2D, a_PaginationSubtitleSetter_00531E2D);
	injector::MakeJMP(0x00531ED4, a_PaginationSubtitleSetter_00531ED4);
	injector::MakeJMP(0x00531F89, a_PaginationSubtitleSetter_00531F89);
	injector::MakeJMP(0x00532033, a_PaginationSubtitleSetter_00532033);
	injector::MakeJMP(0x005320DD, a_PaginationSubtitleSetter_005320DD);
	injector::MakeJMP(0x0053218A, a_PaginationSubtitleSetter_0053218A);
	injector::MakeJMP(0x00532239, a_PaginationSubtitleSetter_00532239);
	injector::MakeJMP(0x005322EE, a_PaginationSubtitleSetter_005322EE);
	injector::MakeJMP(0x0053239A, a_PaginationSubtitleSetter_0053239A);
	injector::MakeJMP(0x00532441, a_PaginationSubtitleSetter_00532441);
	injector::MakeJMP(0x005324EB, a_PaginationSubtitleSetter_005324EB);
	injector::MakeJMP(0x00532716, a_PaginationSubtitleSetter_00532716);
	injector::MakeJMP(0x00532A3F, a_PaginationSubtitleSetter_00532A3F);
	injector::MakeJMP(0x00532BA2, a_PaginationSubtitleSetter_00532BA2);
	injector::MakeJMP(0x00532C68, a_PaginationSubtitleSetter_00532C68);
	injector::MakeJMP(0x00532CD8, a_PaginationSubtitleSetter_00532CD8);
	// Keep the separately confirmed Back-button refresh hook.
	injector::MakeJMP(0x52EDD2, a_PaginationBackButtonRefresh);
    // Recover only at the native no-visible-selection exit of the __stock__
    // path. The clicked row and sentinel are checked from native state there.
    injector::MakeJMP(0x534433, a_TuneGroups_StockNoVisibleSelectionFallback);
    injector::MakeJMP(0x534338, a_TuneGroups_StockInstalledPartSource);
	// Intercept the start of the original stock-wheel reservation condition.
	// Type 5 (wheel=default) bypasses the artificial row-13 reservation;
	// every other list type keeps the original comparison and stock lookup.
	injector::MakeJMP(0x5303FF, a_WheelDefaultStockReservation);

	// Hooks inside the common list enumerator used by tuning parts and wheels.
	// The auxiliary row is intercepted before construction, not after writing.
	injector::MakeJMP(0x52FEEF, a_AuxiliaryEntryPagination);
	injector::MakeJMP(0x530463, a_EntriesList);
	injector::MakeJMP(0x530659, a_EntriesListCountContinue);
	// Restore the final directional focus after the native enumerator has
	// finished constructing its rows and selected markers.
	injector::MakeJMP(0x5306D0, a_PaginationListBuildComplete);
	// Keep the saved row focus during pagination rebuilds rather than letting
	// the game's disabled-row fallback force cursor zero.
	injector::MakeJMP(0x530834, a_PaginationCursorFallback);
	// Suppress only the original row-zero installed-item fallback when the
	// matching tuning part was found in a skipped (off-screen) entry.
	injector::MakeJMP(0x530843, a_PaginationSelectedMarkerFallback);
	// Root categories use a distinct top-first fallback after sub_52EC40.
	// Restore the directional cursor before sub_52EC40 renders the selected row.
	injector::MakeJMP(0x530E3E, a_RootPaginationCursorBeforeRender);
	injector::MakeJMP(0x53767C, a_BtnUpDownElemsDeclr);
	injector::MakeJMP(0x5308FA, a_PageCheck);
	injector::MakeJMP(0x52FE27, a_PageCheck2);
	injector::MakeJMP(0x537D85, a_EntriesList_MainFunc);
}
