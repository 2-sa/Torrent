# Add New Torrent Dialog (Option B) Implementation Plan

> **For agentic workers:** Executing inline per direct user instruction ("نفذ الخيار ب").

**Goal:** Implement the compact single-column tabbed Modern Theme layout (Option B) for `AddNewTorrentDialog` and clean monochrome folder-only icons in `TorrentContentModel`.

**Architecture:** All layout restructuring is performed in C++ behind `UIThemeManager::instance()->isModernThemeActive()` without editing `addnewtorrentdialog.ui` or `.ts` files. Existing `m_ui` widgets are reparented into a two-tab `QStackedWidget` (`Settings` / `Content`), with collapsible `Advanced` and `Details` sections and a single-row footer.

**Tech Stack:** C++20, Qt 6 Widgets, QSS (`moderntheme.cpp`), Lucide monochrome SVGs.

**Spec:** `docs/superpowers/specs/2026-12-27-add-torrent-dialog-option-b-design.md`

---

### Task 1: Monochrome Folder-Only Icons in `TorrentContentModel`
- Modify `src/gui/torrentcontentmodel.cpp` (`data()`, `Qt::DecorationRole`): when `UIThemeManager::instance()->isModernThemeActive()`, return `ModernTheme::tintedIcon(u"folder"_s, surfaces.textSecondary, 14)` for folders and `{}` for files.

### Task 2: Modern Theme QSS Styles for Option B
- Modify `src/gui/moderntheme.cpp`: add rules for `QFrame#modernAddSummaryCard`, `QToolButton[modernCollapsibleHeader="true"]`, `QGroupBox#modernInlineCheckGroup`, and `QPushButton#modernGhostBtn`.
- Update `test/testmoderntheme.cpp` to assert the new selectors are present in `buildStyleSheet()`.

### Task 3: Compact Tabbed Layout in `AddNewTorrentDialog`
- Modify `src/gui/addnewtorrentdialog.h` and `src/gui/addnewtorrentdialog.cpp`:
  - Add `setupModernLayout()`, `updateModernTabState()`, and `updateModernSummary(qlonglong torrentSize, const QString &freeSpace, int selectedFiles, int totalFiles)`.
  - Build top tab strip (`modernPropTabFrame` + `modernPropTab` buttons) switching `QStackedWidget` between Settings and Files.
  - Build Settings page with `modernAddSummaryCard`, `savePath`, 2-column `categoryComboBox` + `tagsLineEdit`/`tagsEditButton`, `startTorrentCheckBox`, and two collapsed-by-default sections (`Advanced` and `Torrent information`).
  - Reparent `m_ui->layoutWidget` as the Files page; ensure generous default `COL_NAME` width when no saved header state exists.
  - Consolidate footer into a single clean row (`checkBoxNeverShow`, metadata status, `buttonSave`, `buttonBox`).
  - Update `TMMChanged()`, `loadState()`, `saveState()`, and `updateDiskSpaceLabel()` to work seamlessly in both Modern and Classic modes.

### Task 4: Local Build, Unit Tests & Offscreen Visual Verification
- Run `cmake --build build -j"$(nproc)" && QT_QPA_PLATFORM=offscreen cmake --build build --target check` (expect 28/28 passed).
- Render offscreen RTL Dark & Light screenshots of the new compact tabbed dialog in `scratch/verify_ui/` and inspect them directly.
- Keep all changes local (no push / no GitHub Actions build unless user asks).
