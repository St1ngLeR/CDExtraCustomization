#pragma once

// The native custom-article builder uses a6 solely to append the garage
// __stock__ setup row. That policy is based on the menu mode, not on whether
// the subtitle widget happened to change its text during this page transition.
namespace TuneGroupsStockPolicy
{
    constexpr unsigned char ShouldAppendStockSetupRow(unsigned char garageMode)
    {
        // Modes 0 and 1 are garage customization flows. Career Shop (2) must
        // not receive the non-Article __stock__ sentinel.
        return (garageMode == 0 || garageMode == 1) ? 1 : 0;
    }
}
