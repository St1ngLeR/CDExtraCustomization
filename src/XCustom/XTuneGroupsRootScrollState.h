#pragma once

// Keeps the top-level category viewport independent from the article-list
// offset used by a selected tuning group. The snapshot is restored only when
// returning to the root list for the same car and menu mode.
namespace TuneGroupsRootScrollState
{
    struct Snapshot
    {
        bool valid;
        int offset;
        int carIndex;
        int gameMode;
        int selectedLogicalIndex;

        Snapshot()
            : valid(false), offset(0), carIndex(-1), gameMode(-1),
              selectedLogicalIndex(-1)
        {
        }
    };

    inline int ResolvePageTransition(Snapshot& snapshot,
                                     bool pageIdentityChanged,
                                     bool paginationRebuild,
                                     bool previousWasRoot,
                                     bool nextIsRoot,
                                     int currentOffset,
                                     int currentCarIndex,
                                     int currentGameMode,
                                     int currentSelectedRow = -1)
    {
        // A pagination-arrow rebuild never changes page identity and must
        // retain the active page's offset. A real page transition resets the
        // child list while optionally saving/restoring the separate root one.
        if (paginationRebuild)
            return 0;
        if (!pageIdentityChanged)
        {
            if (nextIsRoot)
                snapshot.valid = false;
            return 0;
        }

        if (previousWasRoot && !nextIsRoot)
        {
            snapshot.valid = true;
            snapshot.offset = currentOffset > 0 ? currentOffset : 0;
            snapshot.carIndex = currentCarIndex;
            snapshot.gameMode = currentGameMode;
            snapshot.selectedLogicalIndex = currentSelectedRow >= 0
                ? snapshot.offset + currentSelectedRow : -1;
            return 0;
        }

        if (!previousWasRoot && nextIsRoot)
        {
            const bool sameContext = snapshot.valid &&
                snapshot.carIndex == currentCarIndex &&
                snapshot.gameMode == currentGameMode;
            const int restoredOffset = sameContext && snapshot.offset > 0
                ? snapshot.offset : 0;
            snapshot.valid = false;
            return restoredOffset;
        }

        return 0;
    }

    // Translate the saved logical root item into the row inside the restored
    // viewport. Prefer the exact group row; only fall back to the nearest
    // selectable row if the current root sequence has changed since leaving.
    inline int ResolveVisibleCursorRow(int selectedLogicalIndex,
                                       int pageOffset,
                                       const unsigned char* availability,
                                       int rowCount)
    {
        if (!availability || rowCount <= 0)
            return -1;
        if (rowCount > 13)
            rowCount = 13;

        int desiredRow = selectedLogicalIndex - pageOffset;
        if (desiredRow >= 0 && desiredRow < rowCount && availability[desiredRow] != 0)
            return desiredRow;

        if (desiredRow < 0)
            desiredRow = 0;
        if (desiredRow >= rowCount)
            desiredRow = rowCount - 1;

        for (int distance = 1; distance < rowCount; ++distance)
        {
            const int above = desiredRow - distance;
            if (above >= 0 && availability[above] != 0)
                return above;

            const int below = desiredRow + distance;
            if (below < rowCount && availability[below] != 0)
                return below;
        }
        return -1;
    }
}
