# Add New Torrent Dialog — Option B (Compact Tabbed Redesign)

**Date:** 2026-12-27
**Selected Approach:** Option B — Compact single-column tabbed dialog (`Settings` / `Files`), approved via interactive mockup (`add_torrent_dialog_mockups.html`).

## Intent & Goals

- Eliminate nested `QGroupBox` borders, visual clutter from rarely-used options, and the low-value hash/metadata wall in `AddNewTorrentDialog`.
- Keep all upstream `.ui` files (`src/gui/addnewtorrentdialog.ui`) and `.ts` translation files completely untouched so future upstream qBittorrent merges stay conflict-free.
- Remove legacy noisy file icons in `TorrentContentModel` under Modern Theme, keeping only a monochrome Lucide folder icon for directories.

## Approaches Considered

- **Option A:** Two-column split (330px settings + file tree) with collapsible Advanced & Details.
- **Option B (Selected):** Compact single-column (`~580px`) with top tab bar (`Torrent options` / `Content (N)`), summary card for Size + Free Space, essential fields visible, Advanced & Details collapsed by default, and a single-row footer.
- **Option C:** Horizontal top settings bar + full-width file tree below.

## Key Design Decisions

1. **Zero `.ui` edits**: Re-parent existing widgets from `m_ui` into a Modern Theme `QStackedWidget` + tab strip inside `AddNewTorrentDialog::setupModernLayout()`.
2. **Summary card**: Show selected torrent size and free disk space once at the top of the Settings tab (`QFrame#modernAddSummaryCard`), hiding the redundant `labelSize`/`labelSizeData` row in Details.
3. **Collapsible sections**: `Advanced` and `Torrent information` start collapsed behind flat hairline `QToolButton[modernCollapsibleHeader="true"]` headers with `chevron-down`/`chevron-up` icons.
4. **TMM consistency**: `TMMChanged()` enables/disables `savePath`, `groupBoxDownloadPath`, and `checkBoxRememberLastSavePath` directly when Modern Theme reparents them out of `groupBoxSavePath`.
5. **Monochrome file tree**: `TorrentContentModel::data(Qt::DecorationRole)` returns tinted `folder.svg` for folders and empty `QVariant` for files when Modern Theme is active.
6. **Separate modern dialog geometry**: Store Modern Theme dialog size under `AddNewTorrentDialog/ModernDialogSize` (default `580x560`) so existing wide two-column geometry does not bloat the compact layout.
