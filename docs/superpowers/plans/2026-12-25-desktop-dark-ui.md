# qBittorrent Desktop Modern Dark UI Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement the approved Discord × SwiftShot modern dark desktop UI in `2-sa/Torrent` (`src/gui/`) using Qt 6 Widgets, including a built-in dark/light theme engine, 9 monochrome Lucide SVG icons, restructured `MainWindow` shell (navigation rail, compact `☰` header, collapsible side details inspector, `Ctrl+K` command palette), modernized transfer list rows/progress bars, and updated Preferences and StatusBar.

**Architecture:** Introduce a focused `ModernTheme` helper (`src/gui/moderntheme.h/.cpp`) integrated into `UIThemeManager` so built-in Modern Dark applies `Fusion` + `QPalette` + structured `QSS` automatically unless a user selects System or a custom `.qbtheme`. Refactor `MainWindow` to compose a `52px` navigation rail, a horizontal 3-pane workspace (`FilterSidebar | MainCanvas | SideInspector`), a compact `48px` header bar, and a `CommandPaletteDialog` (`Ctrl+K`), while preserving every existing `QAction`, signal/slot, and `PropertiesWidget` tab.

**Tech Stack:** C++20, Qt 6.10.3 (`Widgets`, `Svg`, `Test`), CMake + Ninja + `ccache`, CTest (`QT_QPA_PLATFORM=offscreen`).

**Spec:** `docs/superpowers/specs/2026-12-25-desktop-dark-ui-design.md`

## Global Constraints

- Target Desktop Qt 6 Widgets (`src/gui/`) only; do not modify `src/webui/`.
- Do not modify Qt `.ts` translation files (`AGENTS.md`).
- Strictly 9 monochrome `1.5px` Lucide SVG icons in `src/icons/modern/` (`transfers`, `search`, `rss`, `log`, `settings`, `menu`, `plus`, `inspector`, `close`).
- No stock-ticker sparklines, gradient area charts, or duplicate top speed strips.
- Preserve custom `.qbtheme` loading and System theme fallback.
- Every task must compile cleanly with Ninja and pass `QT_QPA_PLATFORM=offscreen ctest`.

## Review Focus

- Custom `.qbtheme` enabled in Preferences must bypass `ModernTheme` QSS/palette without conflict.
- Invalid or unknown accent IDs stored in settings must gracefully fall back to `blurple` (`#5865F2`).
- `ProgressBarPainter` in `Qt::RightToLeft` layout must fill from the right edge cleanly without clipping percentage text.
- Toggling the Side Details Inspector or Filter Sidebar must persist state and keep the Transfer List non-collapsible (`setCollapsible(..., false)`).
- Pressing `Alt` or clicking `☰` must still grant access to every classic menu (`File`, `Edit`, `View`, `Tools`, `Plugins`, `Help`).

### Task 1: Add 9 Monochrome Lucide SVG Icons & QRC Resource

**Files:**

- Create: `src/icons/modern/transfers.svg`, `search.svg`, `rss.svg`, `log.svg`, `settings.svg`, `menu.svg`, `plus.svg`, `inspector.svg`, `close.svg`
- Create: `src/icons/modern/modern_icons.qrc`
- Modify: `src/gui/CMakeLists.txt` (register `../icons/modern/modern_icons.qrc`)

**Interfaces:**

- Produces: QRC paths `:/icons/modern/{transfers,search,rss,log,settings,menu,plus,inspector,close}.svg`

**Steps:**

- [ ] **Step 1:** Create the 9 official `1.5px` stroke monochrome SVG files in `src/icons/modern/` and `src/icons/modern/modern_icons.qrc` with prefix `/icons/modern`.
- [ ] **Step 2:** Add `../icons/modern/modern_icons.qrc` to `qbt_gui` in `src/gui/CMakeLists.txt`.
- [ ] **Step 3:** Build `qbt_gui` (`cmake --build build --target qbt_gui`) and verify clean compilation.
- [ ] **Step 4:** Commit icon resources.

### Task 2: Built-in ModernTheme Engine + UIThemeManager Integration + Unit Tests

**Files:**

- Create: `src/gui/moderntheme.h`
- Create: `src/gui/moderntheme.cpp`
- Modify: `src/gui/uithememanager.h`
- Modify: `src/gui/uithememanager.cpp`
- Modify: `src/gui/CMakeLists.txt`
- Create: `test/testmoderntheme.cpp`
- Modify: `test/CMakeLists.txt` (add GUI test target when `GUI` is enabled)

**Interfaces:**

- Produces:
  - `struct ModernTheme::AccentSpec { QString id; QString name; QColor base; QColor hover; QColor foreground; }`
  - `QList<ModernTheme::AccentSpec> ModernTheme::accents()`
  - `ModernTheme::AccentSpec ModernTheme::accentById(const QString &id)`
  - `QPalette ModernTheme::buildPalette(bool dark, const AccentSpec &accent)`
  - `QString ModernTheme::buildStyleSheet(bool dark, const AccentSpec &accent, bool compactRows)`
  - `QIcon ModernTheme::tintedIcon(const QString &name, const QColor &color, int sizePx = 16, bool mirrorHorizontally = false)`
  - `UIThemeManager::isModernThemeEnabled() const`, `setModernThemeEnabled(bool)`
  - `UIThemeManager::modernAccentId() const`, `setModernAccentId(const QString &)`
  - `UIThemeManager::isCompactRowDensity() const`, `setCompactRowDensity(bool)`
  - `UIThemeManager::reapplyModernTheme()`

**Steps:**

- [ ] **Step 1:** Write failing unit test `test/testmoderntheme.cpp` covering:
  - `accents()` returns 5 presets and `accentById("unknown")` falls back to `blurple` (`#5865F2`).
  - `buildPalette(true, ...)` produces dark `#1A1B20` base and `#F4F4F5` text; `buildPalette(false, ...)` produces light `#FFFFFF` base.
  - `buildStyleSheet(...)` substitutes all placeholders (`%ACCENT%`, `%PLANE0%`, etc.) leaving zero `%` tokens.
  - `tintedIcon(...)` loads all 9 `:/icons/modern/*.svg` icons and produces non-null pixmaps.
- [ ] **Step 2:** Wire `testmoderntheme.cpp` in `test/CMakeLists.txt` under `if (GUI)` and confirm build fails before implementation.
- [ ] **Step 3:** Implement `src/gui/moderntheme.h` and `src/gui/moderntheme.cpp` with the 4-plane palette (`#0E0F12`, `#141519`, `#1A1B20`, `#22242C`, `#252733`), light mode variant, complete QSS for `QMainWindow`, `QToolBar`, `QTreeView`, `QTableView`, `QHeaderView`, `QSplitter`, `QScrollBar`, `QTabBar`, `QPushButton`, `QLineEdit`, `QComboBox`, `QMenu`, `QDialog`, `QStatusBar`, `QCheckBox`, and Windows DWM dark titlebar helper.
- [ ] **Step 4:** Integrate `ModernTheme` into `UIThemeManager` (apply `Fusion` + palette + QSS on startup when `!m_useCustomTheme && isModernThemeEnabled()`, emit `themeChanged()`, and support live accent/density/dark-light updates).
- [ ] **Step 5:** Run `cmake --build build && QT_QPA_PLATFORM=offscreen ctest --test-dir build -R testmoderntheme --output-on-failure` and verify PASS.
- [ ] **Step 6:** Commit `ModernTheme` engine and tests.

### Task 3: Transfer List Delegate & Modern Slim Rounded ProgressBarPainter

**Files:**

- Modify: `src/gui/progressbarpainter.h`
- Modify: `src/gui/progressbarpainter.cpp`
- Modify: `src/gui/transferlistdelegate.cpp`
- Modify: `src/gui/transferlistwidget.cpp`
- Modify: `test/testmoderntheme.cpp` (add `ProgressBarPainter` offscreen LTR & RTL paint tests)

**Interfaces:**

- Consumes: `UIThemeManager::isModernThemeEnabled()`, `UIThemeManager::modernAccentId()`, `UIThemeManager::isCompactRowDensity()`
- Produces: Modern custom-painted pill progress track (`5px` tall) + right-aligned tabular percentage text + smart state fill color (accent for downloading/checking, `#555D7E` for seeding, `#3D414D` for completed/stopped, `#EF4444` for error), plus comfortable (`42px`) / compact (`30px`) row height in `TransferListDelegate::sizeHint`.

**Steps:**

- [ ] **Step 1:** Add offscreen `QImage` paint test for `ProgressBarPainter` in `test/testmoderntheme.cpp` (both LTR and RTL, progress `0`, `50`, `100`).
- [ ] **Step 2:** Update `ProgressBarPainter::paint` to render the modern slim rounded progress bar when `ModernTheme` is active (falling back to native style when disabled or custom `.qbtheme` is loaded), handling `Qt::RightToLeft` cleanly.
- [ ] **Step 3:** Update `TransferListDelegate::sizeHint` and `TransferListDelegate::paint` for smart state colors and comfortable/compact row heights.
- [ ] **Step 4:** Configure `TransferListWidget` (`setAlternatingRowColors(false)`, `setShowGrid(false)`, `setIndentation(0)`, clean header alignment).
- [ ] **Step 5:** Build and run `QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`.
- [ ] **Step 6:** Commit transfer list modernization.

### Task 4: Restructure MainWindow Shell (Nav Rail, Compact Menu Header, Side Details Inspector, Ctrl+K Command Palette)

**Files:**

- Create: `src/gui/commandpalettedialog.h`
- Create: `src/gui/commandpalettedialog.cpp`
- Modify: `src/gui/mainwindow.h`
- Modify: `src/gui/mainwindow.cpp`
- Modify: `src/gui/properties/propertieswidget.cpp`
- Modify: `src/gui/properties/proptabbar.cpp`
- Modify: `src/gui/CMakeLists.txt`

**Interfaces:**

- Consumes: `ModernTheme::tintedIcon`, `UIThemeManager::themeChanged`
- Produces:
  - `CommandPaletteDialog` (`Ctrl+K`) searching registered `MainWindow` actions and live torrents.
  - `52px` left/start navigation rail switching `Transfers`, `Search`, `RSS`, `Log`, and opening `Preferences`.
  - `48px` compact header bar inside the main canvas with `☰` classic menu popup button, view title + torrent count, `LineEdit` filter + `Ctrl K` button, `+ Add` CTA button, and Inspector toggle button (`Ctrl+I`).
  - Horizontal 3-pane `QSplitter` (`FilterSidebar | MainCanvas | PropertiesWidget`) placing `PropertiesWidget` as a collapsible, resizable side drawer on the trailing edge (automatically mirrored in RTL).
  - Classic `QMenuBar` hidden by default when Modern Theme is active (still accessible via `☰` button and `Alt` key toggle).

**Steps:**

- [ ] **Step 1:** Implement `CommandPaletteDialog` (`src/gui/commandpalettedialog.h/.cpp`) with live filter input, keyboard `Up`/`Down`/`Enter`/`Esc`, action execution, and jump-to-torrent selection.
- [ ] **Step 2:** Refactor `MainWindow` constructor and layout in `src/gui/mainwindow.h/.cpp`:
  - Build `52px` `QFrame#navRail` with 9-icon monochrome buttons + active indicator.
  - Build `48px` `QFrame#modernHeader` with `☰` button (populating `menuFile`, `menuEdit`, `menuView`, `menuTools`, `menuHelp`), title/count label, search box, `+ Add` button, and Inspector toggle button.
  - Move `m_propertiesWidget` from vertical `hSplitter` into the trailing pane of horizontal `m_splitter` (collapsible side drawer, saved/restored in settings, toggled via `Ctrl+I` and header button).
  - Hide legacy `m_ui->toolBar` and `m_ui->menubar` cleanly when `ModernTheme` is active (keeping all actions active and reachable via `☰` and shortcuts).
  - Connect `UIThemeManager::themeChanged` to refresh tinted rail/header icons.
- [ ] **Step 3:** Adjust `PropertiesWidget` (`m_contentFilterLine` expanding width instead of fixed `300px` so it fits comfortably inside the `332px` side drawer) and `PropTabBar` styling for clean underline tabs.
- [ ] **Step 4:** Build and run full CTest suite (`QT_QPA_PLATFORM=offscreen cmake --build build --target check`).
- [ ] **Step 5:** Commit `MainWindow` shell & Command Palette.

### Task 5: Polish Preferences (OptionsDialog), StatusBar, and Live Theme Controls

**Files:**

- Modify: `src/gui/optionsdialog.h`
- Modify: `src/gui/optionsdialog.cpp`
- Modify: `src/gui/statusbar.cpp`

**Interfaces:**

- Consumes: `ModernTheme::accents()`, `UIThemeManager::setModernThemeEnabled`, `setModernAccentId`, `setCompactRowDensity`, `reapplyModernTheme`

**Steps:**

- [ ] **Step 1:** Switch `OptionsDialog`'s `tabSelection` from `QListView::IconMode` tile grid to a clean `QListView::ListMode` vertical sidebar (`184px` wide) when Modern Theme is active.
- [ ] **Step 2:** Add a clean **Modern Appearance** group inside Behavior → Interface settings in `OptionsDialog`:
  - Built-in Modern Theme toggle (`Modern Dark` vs `System / Classic`)
  - Accent color combo/swatches (`Blurple`, `Indigo`, `Steel`, `Emerald`, `Mono`)
  - Row density selector (`Comfortable` / `Compact`)
  - Apply immediately on Save/Apply via `UIThemeManager::reapplyModernTheme()`.
- [ ] **Step 3:** Style `StatusBar` (`28px` quiet typographic footer in `Plane0`) cleanly without cluttered borders.
- [ ] **Step 4:** Build and run full CTest suite (`QT_QPA_PLATFORM=offscreen cmake --build build --target check`).
- [ ] **Step 5:** Commit Preferences & StatusBar polish.

### Task 6: Final Verification, Offscreen Visual Smoke Test & Summary

- [ ] **Step 1:** Run full incremental build (`cmake --build build`).
- [ ] **Step 2:** Run full CTest suite (`QT_QPA_PLATFORM=offscreen cmake --build build --target check`) — verify 100% pass (all 26 original suites + `testmoderntheme`).
- [ ] **Step 3:** Run `QT_QPA_PLATFORM=offscreen build/qbittorrent -v` and verify clean startup.
- [ ] **Step 4:** Inspect `git status` and `git log --oneline master..HEAD` to confirm clean commits, zero untracked build/temp files, and zero `.ts` file modifications.
