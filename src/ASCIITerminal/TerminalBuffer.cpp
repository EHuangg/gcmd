#include "TerminalBuffer.h"

#include <algorithm>
#include <utility>

namespace ascii_term {

namespace {

constexpr int kTabWidth = 8;

}  // namespace

TerminalBuffer::TerminalBuffer(int columns, int rows)
    : columns_(std::max(columns, 1)),
      rows_(std::max(rows, 1)),
      cells_(static_cast<std::size_t>(std::max(columns, 1) * std::max(rows, 1)), BlankCell()) {}

GridDimensions TerminalBuffer::Size() const {
    std::scoped_lock lock(mutex_);
    return GridDimensions{static_cast<short>(columns_), static_cast<short>(rows_)};
}

void TerminalBuffer::Resize(int columns, int rows) {
    std::scoped_lock lock(mutex_);

    const int newColumns = std::max(columns, 1);
    const int newRows = std::max(rows, 1);

    std::vector<Cell> resized(static_cast<std::size_t>(newColumns * newRows), BlankCell());

    const int copyColumns = std::min(columns_, newColumns);
    const int copyRows = std::min(rows_, newRows);

    for (int row = 0; row < copyRows; ++row) {
        for (int column = 0; column < copyColumns; ++column) {
            resized[static_cast<std::size_t>(row * newColumns + column)] =
                cells_[static_cast<std::size_t>(row * columns_ + column)];
        }
    }

    columns_ = newColumns;
    rows_ = newRows;
    cells_ = std::move(resized);
    ClampCursorUnlocked();
}

void TerminalBuffer::PutCodePoint(char32_t codePoint) {
    std::scoped_lock lock(mutex_);

    if (codePoint == U'\0') {
        return;
    }

    if (cursor_.column >= columns_) {
        cursor_.column = 0;
        ++cursor_.row;
        if (cursor_.row >= rows_) {
            ScrollUpUnlocked();
            cursor_.row = rows_ - 1;
        }
    }

    CellAtUnlocked(cursor_.column, cursor_.row) = Cell{codePoint, currentAttributes_.foreground, currentAttributes_.background};
    ++cursor_.column;

    if (cursor_.column >= columns_) {
        cursor_.column = 0;
        ++cursor_.row;
        if (cursor_.row >= rows_) {
            ScrollUpUnlocked();
            cursor_.row = rows_ - 1;
        }
    }
}

void TerminalBuffer::CarriageReturn() {
    std::scoped_lock lock(mutex_);
    cursor_.column = 0;
}

void TerminalBuffer::LineFeed() {
    std::scoped_lock lock(mutex_);
    ++cursor_.row;
    if (cursor_.row >= rows_) {
        ScrollUpUnlocked();
        cursor_.row = rows_ - 1;
    }
}

void TerminalBuffer::Backspace() {
    std::scoped_lock lock(mutex_);
    if (cursor_.column > 0) {
        --cursor_.column;
    }
}

void TerminalBuffer::Tab() {
    std::scoped_lock lock(mutex_);
    const int nextStop = ((cursor_.column / kTabWidth) + 1) * kTabWidth;
    cursor_.column = std::min(nextStop, columns_ - 1);
}

void TerminalBuffer::MoveCursorAbsolute(int column, int row) {
    std::scoped_lock lock(mutex_);
    cursor_.column = column;
    cursor_.row = row;
    ClampCursorUnlocked();
}

void TerminalBuffer::MoveCursorRelative(int columnDelta, int rowDelta) {
    std::scoped_lock lock(mutex_);
    cursor_.column += columnDelta;
    cursor_.row += rowDelta;
    ClampCursorUnlocked();
}

void TerminalBuffer::SaveCursor() {
    std::scoped_lock lock(mutex_);
    savedCursor_ = cursor_;
}

void TerminalBuffer::RestoreCursor() {
    std::scoped_lock lock(mutex_);
    cursor_ = savedCursor_;
    ClampCursorUnlocked();
}

void TerminalBuffer::SetCursorVisible(bool visible) {
    std::scoped_lock lock(mutex_);
    cursor_.visible = visible;
}

void TerminalBuffer::ResetAttributes() {
    std::scoped_lock lock(mutex_);
    currentAttributes_ = TextAttributes{};
}

void TerminalBuffer::SetForeground(Color color) {
    std::scoped_lock lock(mutex_);
    currentAttributes_.foreground = color;
}

void TerminalBuffer::SetBackground(Color color) {
    std::scoped_lock lock(mutex_);
    currentAttributes_.background = color;
}

void TerminalBuffer::EraseDisplay(int mode) {
    std::scoped_lock lock(mutex_);

    switch (mode) {
    case 1:
        for (int row = 0; row <= cursor_.row; ++row) {
            const int endColumn = (row == cursor_.row) ? cursor_.column : columns_;
            for (int column = 0; column < endColumn; ++column) {
                CellAtUnlocked(column, row) = BlankCell();
            }
        }
        break;
    case 2:
        std::fill(cells_.begin(), cells_.end(), BlankCell());
        cursor_.column = 0;
        cursor_.row = 0;
        break;
    case 0:
    default:
        for (int row = cursor_.row; row < rows_; ++row) {
            const int startColumn = (row == cursor_.row) ? cursor_.column : 0;
            for (int column = startColumn; column < columns_; ++column) {
                CellAtUnlocked(column, row) = BlankCell();
            }
        }
        break;
    }
}

void TerminalBuffer::EraseLine(int mode) {
    std::scoped_lock lock(mutex_);

    switch (mode) {
    case 1:
        for (int column = 0; column <= cursor_.column && column < columns_; ++column) {
            CellAtUnlocked(column, cursor_.row) = BlankCell();
        }
        break;
    case 2:
        ClearLineUnlocked(cursor_.row);
        break;
    case 0:
    default:
        for (int column = cursor_.column; column < columns_; ++column) {
            CellAtUnlocked(column, cursor_.row) = BlankCell();
        }
        break;
    }
}

void TerminalBuffer::DeleteCharacters(int count) {
    std::scoped_lock lock(mutex_);
    const int clampedCount = std::clamp(count, 0, columns_ - cursor_.column);

    for (int column = cursor_.column; column < columns_ - clampedCount; ++column) {
        CellAtUnlocked(column, cursor_.row) = CellAtUnlocked(column + clampedCount, cursor_.row);
    }

    for (int column = columns_ - clampedCount; column < columns_; ++column) {
        CellAtUnlocked(column, cursor_.row) = BlankCell();
    }
}

void TerminalBuffer::EraseCharacters(int count) {
    std::scoped_lock lock(mutex_);
    const int endColumn = std::min(columns_, cursor_.column + std::max(count, 0));
    for (int column = cursor_.column; column < endColumn; ++column) {
        CellAtUnlocked(column, cursor_.row) = BlankCell();
    }
}

void TerminalBuffer::InsertBlankCharacters(int count) {
    std::scoped_lock lock(mutex_);
    const int clampedCount = std::clamp(count, 0, columns_ - cursor_.column);

    for (int column = columns_ - 1; column >= cursor_.column + clampedCount; --column) {
        CellAtUnlocked(column, cursor_.row) = CellAtUnlocked(column - clampedCount, cursor_.row);
    }

    for (int column = cursor_.column; column < cursor_.column + clampedCount; ++column) {
        CellAtUnlocked(column, cursor_.row) = BlankCell();
    }
}

TerminalSnapshot TerminalBuffer::Snapshot() const {
    std::scoped_lock lock(mutex_);
    return TerminalSnapshot{
        columns_,
        rows_,
        cells_,
        cursor_,
    };
}

Cell TerminalBuffer::BlankCell() const {
    return Cell{U' ', currentAttributes_.foreground, currentAttributes_.background};
}

Cell& TerminalBuffer::CellAtUnlocked(int column, int row) {
    return cells_[static_cast<std::size_t>(row * columns_ + column)];
}

const Cell& TerminalBuffer::CellAtUnlocked(int column, int row) const {
    return cells_[static_cast<std::size_t>(row * columns_ + column)];
}

void TerminalBuffer::ClearLineUnlocked(int row) {
    for (int column = 0; column < columns_; ++column) {
        CellAtUnlocked(column, row) = BlankCell();
    }
}

void TerminalBuffer::ScrollUpUnlocked(int lineCount) {
    const int lines = std::clamp(lineCount, 1, rows_);
    const int preservedRows = rows_ - lines;

    for (int row = 0; row < preservedRows; ++row) {
        for (int column = 0; column < columns_; ++column) {
            CellAtUnlocked(column, row) = CellAtUnlocked(column, row + lines);
        }
    }

    for (int row = preservedRows; row < rows_; ++row) {
        ClearLineUnlocked(row);
    }
}

void TerminalBuffer::ClampCursorUnlocked() {
    cursor_.column = std::clamp(cursor_.column, 0, std::max(columns_ - 1, 0));
    cursor_.row = std::clamp(cursor_.row, 0, std::max(rows_ - 1, 0));
}

}  // namespace ascii_term
