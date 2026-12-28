#pragma once

// Pure model of the root category order. The native single-player jump table
// contains eleven entries; Career Shop adds Weapons as native entry 11.
// A custom group with listIndex N is emitted immediately before native entry N.
namespace TuneGroupsRootSequence
{
    static const int kSinglePlayerNativeCount = 11;
    static const int kCareerShopNativeCount = 12;
    static const int kWeaponsNativeIndex = 11;
    static const int kWheelsNativeIndex = 3;
    static const int kRootViewportCapacity = 13;
    static const int kShopActionRowCount = 1;
    // ArticleType is a byte. Keep 0xFF reserved as a sentinel and allocate
    // custom identities from 0x10 through 0xFE (239 distinct groups).
    static const int kMaximumCustomGroups = 0xFE - 0x10 + 1;
    static const int kInvalidDispatchToken = -1;

    // Native root order recovered from the game's category dispatch map.
    // Keep this table aligned with the ArticleType/listIndex contract.
    static const char* const kNativeCategoryNames[kSinglePlayerNativeCount] =
    {
        "performance", "crashpower", "armor", "wheels", "suspension",
        "fbumper", "rbumper", "sidekit", "hood", "rearwing", "paint"
    };
    static const char* const kCareerShopWeaponsName = "weapons";

    // The Garage-only 0x795D1C flag is set for the regular customization UI,
    // but Career Shop (game mode 2) uses the same list widgets without setting
    // that byte. Keep the exact native flag requirement for every other mode.
    inline bool IsArrowVisibilityModeEnabled(int gameMode, unsigned char garageArrowFlag)
    {
        return gameMode == 2 || garageArrowFlag == 1;
    }

    inline int NativeCategoryCount(bool careerShop)
    {
        return careerShop ? kCareerShopNativeCount : kSinglePlayerNativeCount;
    }

    inline int TotalCategoryCount(int customGroupCount, bool careerShop)
    {
        if (customGroupCount < 0)
            customGroupCount = 0;
        return NativeCategoryCount(careerShop) + customGroupCount;
    }

    // Returns the number of category handlers to execute on this page.
    // The shop-action row, when present, is appended by the original game after
    // this category loop and therefore consumes a separate row in the viewport.
    inline int VisibleCategoryCount(int totalCategoryCount, int logicalOffset,
                                    int categoryCapacity)
    {
        if (totalCategoryCount < 0)
            totalCategoryCount = 0;
        if (logicalOffset < 0)
            logicalOffset = 0;
        if (categoryCapacity < 0)
            categoryCapacity = 0;

        const int remaining = totalCategoryCount - logicalOffset;
        if (remaining <= 0)
            return 0;
        return remaining < categoryCapacity ? remaining : categoryCapacity;
    }

    inline int MaxScrollOffset(int totalItemCount, int viewportCapacity)
    {
        const int result = totalItemCount - viewportCapacity;
        return result > 0 ? result : 0;
    }

    // Use all thirteen rows on every page except the final page containing
    // the native buy/sell action. Only that final page reserves one row for
    // the action appended by the original game after the category loop.
    inline int CategoryCapacityForPage(int totalCategoryCount, int logicalOffset,
                                       bool actionAvailable)
    {
        if (logicalOffset < 0)
            logicalOffset = 0;

        if (!actionAvailable)
            return kRootViewportCapacity;

        const int finalPageOffset = MaxScrollOffset(
            totalCategoryCount + kShopActionRowCount, kRootViewportCapacity);
        return logicalOffset >= finalPageOffset
            ? kRootViewportCapacity - kShopActionRowCount
            : kRootViewportCapacity;
    }

    // The GUI owns thirteen row-button widgets, but the final widgets can
    // retain stale enabled state when the current native list contains fewer
    // than thirteen rows (Career Shop reserves a row for its deferred action).
    // Arrow navigation must inspect only buttons backed by current list rows.
    inline int VisibleButtonCount(int actualRowCount)
    {
        if (actualRowCount <= 0)
            return 0;
        return actualRowCount < 13 ? actualRowCount : 13;
    }

    // Select the edge row after a root-page rebuild. A downward page move
    // must start at the lowest enabled row, searching upward when the last
    // row is disabled. An upward move mirrors that rule from the top edge.
    // This is separate from button-widget state: the native root builder's
    // availability byte is stored at row +0x00 before sub_52EC40 renders it.
    inline int FindDirectionalAvailableRow(const unsigned char* availability,
                                           int actualRowCount, int direction)
    {
        if (!availability || actualRowCount <= 0)
            return -1;
        if (actualRowCount > kRootViewportCapacity)
            actualRowCount = kRootViewportCapacity;

        if (direction > 0)
        {
            for (int i = actualRowCount - 1; i >= 0; --i)
                if (availability[i] != 0)
                    return i;
        }
        else
        {
            for (int i = 0; i < actualRowCount; ++i)
                if (availability[i] != 0)
                    return i;
        }
        return -1;
    }

    // The returned dispatch token is:
    //   >= 0  native jump-table index (0..10, plus 11=Weapons in the shop)
    //   <= -2 custom group index encoded as -groupIndex-2
    //   -1    invalid logical index
    // customGroupByNativeIndex has eleven entries; each is a group-vector index
    // or -1 when there is no custom group at that native insertion point.
    inline int ResolveDispatchToken(const int* customGroupByNativeIndex,
                                    int logicalIndex, bool careerShop)
    {
        if (!customGroupByNativeIndex || logicalIndex < 0)
            return kInvalidDispatchToken;

        int sequenceIndex = 0;
        for (int nativeIndex = 0; nativeIndex < kSinglePlayerNativeCount; ++nativeIndex)
        {
            const int customGroupIndex = customGroupByNativeIndex[nativeIndex];
            if (customGroupIndex >= 0)
            {
                if (sequenceIndex == logicalIndex)
                    return -(customGroupIndex + 2);
                ++sequenceIndex;
            }

            if (sequenceIndex == logicalIndex)
                return nativeIndex;
            ++sequenceIndex;
        }

        if (careerShop && sequenceIndex == logicalIndex)
            return kWeaponsNativeIndex;

        return kInvalidDispatchToken;
    }

    inline bool DecodeCustomGroupToken(int token, int& groupIndex)
    {
        if (token >= -1)
            return false;
        groupIndex = -token - 2;
        return groupIndex >= 0;
    }

    inline bool ShouldShowShopAction(int logicalOffset, int totalCategoryCount,
                                     bool actionAvailable)
    {
        if (!actionAvailable || logicalOffset < 0)
            return false;

        // The action is the final logical item after the categories. It is
        // inside this thirteen-item window only once the viewport reaches the
        // final page. Do not mistake a full 13-category first page for it.
        const int finalPageOffset = MaxScrollOffset(
            totalCategoryCount + kShopActionRowCount, kRootViewportCapacity);
        return logicalOffset >= finalPageOffset;
    }

    // The native buy/sell row is not a dispatch-table category. It is built
    // after the category loop and must be emitted only at the logical end.
    // Outside the interleaved Career Shop root, callers must preserve vanilla.
    inline bool ShouldBuildNativeShopAction(bool interleaveActive, bool careerShop,
                                            bool rootPage, int logicalOffset,
                                            int totalCategoryCount,
                                            bool actionAvailable)
    {
        if (!interleaveActive || !careerShop || !rootPage)
            return true;
        return ShouldShowShopAction(logicalOffset, totalCategoryCount,
                                    actionAvailable);
    }
}

namespace TuneGroupsRootSequence
{
// ArticleType values used by the native root-category table. These are not
// the display/listIndex values: the EXE dispatch table uses a different order.
static const unsigned char kNativeCategoryArticleTypes[kSinglePlayerNativeCount] =
{
    0x0B, // performance
    0x0D, // crashpower
    0x0C, // armor
    0x05, // wheels
    0x0E, // suspension
    0x07, // fbumper
    0x08, // rbumper
    0x06, // sidekit
    0x09, // hood
    0x0A, // rearwing
    0x0F  // paint
};
static const unsigned char kWeaponsArticleType = 0x01;
static const int kMaximumDispatchItems = kCareerShopNativeCount + kMaximumCustomGroups;

// Unknown ArticleManager state fails open during initialization. Once a valid
// count is available, only zero raw per-car articles removes the category.
inline bool HasApplicableParts(bool countValid, int rawCount)
{
    return !countValid || rawCount > 0;
}

// The native Wheels root entry is a structural menu category: the selected
// car may not expose a matching wheel article through the generic root counter,
// but the Wheels category itself must remain visible for every car. Its inner
// wheel-style/page builder owns the car-specific contents and availability.
// All other native categories retain the raw per-car presence filter.
inline bool HasNativeCategoryApplicableParts(int nativeIndex,
                                              bool countValid,
                                              int rawCount)
{
    if (nativeIndex == kWheelsNativeIndex)
        return true;
    return HasApplicableParts(countValid, rawCount);
}

// Build the page's compact logical sequence after removing categories which
// have no articles applicable to the selected car. An article can still be in
// the sequence when it is not currently buyable/installable; availability is
// deliberately NOT consulted here. The native row builder then decides its
// enabled/disabled state using the original rules.
//
// customGroupByNativeIndex: group-vector index at each insertion point, or -1.
// customGroupHasParts: raw ArticleManager presence for each insertion point.
// nativeHasParts: raw ArticleManager presence for the eleven native entries;
//                 index 11 is Weapons and is consulted only in Career Shop.
// outputTokens: native indices >= 0, custom vector indices encoded as -idx-2.
inline int BuildVisibleDispatchSequence(const int* customGroupByNativeIndex,
                                        const unsigned char* customGroupHasParts,
                                        const unsigned char* nativeHasParts,
                                        bool careerShop,
                                        int* outputTokens,
                                        int outputCapacity)
{
    if (!customGroupByNativeIndex || !customGroupHasParts || !nativeHasParts ||
        !outputTokens || outputCapacity <= 0)
    {
        return 0;
    }

    int outputCount = 0;
    for (int nativeIndex = 0; nativeIndex < kSinglePlayerNativeCount; ++nativeIndex)
    {
        const int groupIndex = customGroupByNativeIndex[nativeIndex];
        if (groupIndex >= 0 && customGroupHasParts[nativeIndex] != 0)
        {
            if (outputCount >= outputCapacity)
                return outputCount;
            outputTokens[outputCount++] = -(groupIndex + 2);
        }

        if (nativeHasParts[nativeIndex] != 0)
        {
            if (outputCount >= outputCapacity)
                return outputCount;
            outputTokens[outputCount++] = nativeIndex;
        }
    }

    if (careerShop && nativeHasParts[kWeaponsNativeIndex] != 0)
    {
        if (outputCount >= outputCapacity)
            return outputCount;
        outputTokens[outputCount++] = kWeaponsNativeIndex;
    }

    return outputCount;
}

inline int ResolveVisibleDispatchToken(const int* sequenceTokens,
                                      int sequenceCount,
                                      int logicalIndex)
{
    if (!sequenceTokens || logicalIndex < 0 || logicalIndex >= sequenceCount)
        return kInvalidDispatchToken;
    return sequenceTokens[logicalIndex];
}

// Build a root sequence from every accepted custom group. listIndex is only
// the insertion position; multiple group-vector entries may share it. The
// caller supplies groups in deterministic (listIndex, ID) order, so equal
// indices remain adjacent and stable. Custom dispatch tokens still encode the
// group-vector index, never its listIndex or ArticleType.
inline int BuildVisibleDispatchSequence(const int* customGroupListIndices,
                                        const unsigned char* customGroupHasParts,
                                        int customGroupCount,
                                        const unsigned char* nativeHasParts,
                                        bool careerShop,
                                        int* outputTokens,
                                        int outputCapacity)
{
    if (!customGroupListIndices || !customGroupHasParts || !nativeHasParts ||
        !outputTokens || outputCapacity <= 0 || customGroupCount < 0)
        return 0;
    if (customGroupCount > kMaximumCustomGroups)
        customGroupCount = kMaximumCustomGroups;

    int outputCount = 0;
    int groupIndex = 0;
    for (int nativeIndex = 0; nativeIndex < kSinglePlayerNativeCount; ++nativeIndex)
    {
        while (groupIndex < customGroupCount &&
               customGroupListIndices[groupIndex] == nativeIndex)
        {
            if (customGroupHasParts[groupIndex] != 0)
            {
                if (outputCount >= outputCapacity)
                    return outputCount;
                outputTokens[outputCount++] = -(groupIndex + 2);
            }
            ++groupIndex;
        }

        if (nativeHasParts[nativeIndex] != 0)
        {
            if (outputCount >= outputCapacity)
                return outputCount;
            outputTokens[outputCount++] = nativeIndex;
        }
    }

    if (careerShop && nativeHasParts[kWeaponsNativeIndex] != 0)
    {
        if (outputCount >= outputCapacity)
            return outputCount;
        outputTokens[outputCount++] = kWeaponsNativeIndex;
    }
    return outputCount;
}

}
