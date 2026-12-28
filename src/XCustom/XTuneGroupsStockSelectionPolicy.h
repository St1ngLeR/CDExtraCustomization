#pragma once

namespace TuneGroupsStockSelectionPolicy
{
    constexpr bool ShouldRecoverAtNativeNoSelection(
        unsigned int clickedRow,
        bool activePaginatedTuningPage,
        bool stockSentinel,
        bool hasHiddenInstalledArticle,
        unsigned char garageMode)
    {
        return clickedRow == 0 && activePaginatedTuningPage && stockSentinel &&
            hasHiddenInstalledArticle && (garageMode == 0 || garageMode == 1);
    }
}
