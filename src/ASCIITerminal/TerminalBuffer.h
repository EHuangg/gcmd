#pragma once

#include <mutex>
#include <vector>

#include "TerminalTypes.h"

namespace ascii_term {

class TerminalBuffer {
public:
    TerminalBuffer(int columns, int rows);

    GridDimensions Size() const;
    void Resize(int columns, int rows);

    void PutCodePoint(char32_t codePoint);
    void CarriageReturn();
    void LineFeed();
    void Backspace();
    void Tab();

    void MoveCursorAbsolute(int column, int row);
    void MoveCursorRelative(int columnDelta, int rowDelta);
    void SaveCursor();
    void RestoreCursor();
    void SetCursorVisible(bool visible);

    void ResetAttributes();
    void SetForeground(Color color);
    void SetBackground(Color color);

    void EraseDisplay(int mode);
    void EraseLine(int mode);
    void DeleteCharacters(int count);
    void EraseCharacters(int count);
    void InsertBlankCharacters(int count);

    TerminalSnapshot Snapshot() const;

private:
    Cell BlankCell() const;
    Cell& CellAtUnlocked(int column, int row);
    const Cell& CellAtUnlocked(int column, int row) const;
    void ClearLineUnlocked(int row);
    void ScrollUpUnlocked(int lineCount = 1);
    void ClampCursorUnlocked();

    mutable std::mutex mutex_;
    int columns_ = 0;
    int rows_ = 0;
    std::vector<Cell> cells_;
    CursorState cursor_;
    CursorState savedCursor_;
    TextAttributes currentAttributes_;
};

}  // namespace ascii_term
