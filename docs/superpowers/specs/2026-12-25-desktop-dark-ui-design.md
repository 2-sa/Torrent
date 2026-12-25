# qBittorrent Desktop Modern Dark UI Redesign

**Date:** 2026-12-25
**Target:** `2-sa/Torrent` Desktop Qt 6 Widgets GUI (`src/gui/`)
**Visual Reference:** Approved interactive preview (`qbittorrent_discord_ui_preview.html`), Discord desktop dark hierarchy, and `2-sa/swiftshot` flat dark design language.

## 1. Intent & Why

qBittorrent's desktop interface is functionally strong but visually dated: dense legacy toolbars, heavy bottom properties panel, default OS/Primer styling, icon-grid Preferences tiles, and unrefined dark mode surfaces. The goal is to modernize the Qt 6 desktop client into a calm, sharp, high-craft dark workspace that feels native, fast, and uncluttered in both Arabic (`RTL`) and English (`LTR`), without sacrificing any existing BitTorrent functionality or breaking custom `.qbtheme` compatibility.

## 2. Goals, Non-Goals, and Anti-Goals

### Goals

- **Built-in Modern Dark default:** 4-plane matte obsidian/charcoal surface hierarchy (`#0E0F12`, `#141519`, `#1A1B20`, `#22242C`, selection `#252733`) with selectable accent color (default Blurple `#5865F2`, plus Indigo `#6366F1`, Steel `#3B82F6`, Emerald `#10B981`, Mono `#D4D4D8`), plus a clean System / Custom `.qbtheme` fallback in Preferences.
- **Restructured MainWindow shell:**
  - Slim `52px` navigation rail (`Transfers`, `Search`, `RSS`, `Log`, `Preferences`) on the leading edge.
  - Collapsible, resizable filter sidebar (`#141519`) with typographic collapsible sections.
  - Clean `48px` top header bar inside the main canvas (`#1A1B20`) with a compact `☰` menu button housing the classic menus (`File`, `Edit`, `View`, `Tools`, `Plugins`, `Help`; also revealable via `Alt`), title + count, live search field with `Ctrl+K` command palette trigger, primary `+ Add` button, and Inspector toggle button.
  - **Collapsible, resizable side Details Inspector** on the trailing edge (right in LTR, left in RTL — opposite the filter sidebar) replacing the legacy bottom horizontal split, with option to toggle visibility (`Ctrl+I`).
  - Quiet `28px` typographic status bar at the bottom (`#0E0F12`).
- **Comfortable Transfer List rows & slim rounded progress bars:** `TransferListDelegate` and `ProgressBarPainter` updated for modern dark pill-shaped `5px` progress tracks, smart state-based bar fills (accent for active downloading/checking, muted slate `#555D7E` for seeding, calm `#3D414D` for completed/stopped, `#EF4444` for error), subtle row hover/selection highlight with leading `2px` accent edge, and comfortable/compact density support.
- **Modernized Preferences (`OptionsDialog`):** Replace the dated `IconMode` tile grid with a clean vertical text navigation list (`ListMode`) and add built-in Modern Dark / System theme, Accent swatch selector, Row Density, and Side Inspector preferences.
- **First-class Arabic (`RTL`) and English (`LTR`) support:** Proper layout mirroring, logical margins/paddings, BiDi-safe numeric/path displays, and directional mirroring only where semantically appropriate.

### Non-Goals

- WebUI (`src/webui/`) redesign (deferred to a separate effort).
- Rewriting the desktop GUI in Qt Quick / QML.
- Editing Qt `.ts` translation files (per `AGENTS.md` policy).

### Anti-Goals

- No icon spam, no Phosphor duotone clutter, no colored icon boxes in transfer rows.
- No stock-ticker sparklines, gradient area charts, or duplicate top telemetry strips.
- No regressions to existing qBittorrent actions, keyboard shortcuts, custom `.qbtheme` loading, or CTest suite.

## 3. Approaches Considered

1. **QSS Theme-Only (`.qbtheme`):** Low risk, but cannot move the bottom `PropertiesWidget` to a collapsible side drawer, cannot introduce the `52px` navigation rail or compact `☰` header, and cannot replace `OptionsDialog`'s `IconMode` tile grid.
2. **Full Qt Quick / QML Rewrite:** Maximum visual flexibility, but requires rewriting dozens of complex Qt Widgets views, models, delegates, and dialogs — unacceptable maintenance and regression risk.
3. **Structural + Visual Redesign inside Qt 6 Widgets (Selected):** Keeps all battle-tested models, proxies, dialogs, and libtorrent integration intact while introducing a clean built-in modern theme engine (`ModernTheme`), a 9-icon monochrome SVG set, a restructured `MainWindow` shell (rail + compact header + horizontal 3-pane splitter with side `PropertiesWidget` + `Ctrl+K` command palette), modern `ProgressBarPainter`/`TransferListDelegate`, and a `ListMode` `OptionsDialog`.

## 4. Architecture & Design Tokens

### 4.1 Color System (ModernTheme)

| Token           | Dark (Default)           | Light (Optional)      | Usage                                                    |
| --------------- | ------------------------ | --------------------- | -------------------------------------------------------- |
| `Plane0`        | `#0E0F12`                | `#E9ECEF`             | Outer frame, nav rail, status bar, recessed inputs/wells |
| `Plane1`        | `#141519`                | `#F3F4F6`             | Filter sidebar, side details inspector, dialog headers   |
| `Plane2`        | `#1A1B20`                | `#FFFFFF`             | Main transfer canvas, table header, dialog body          |
| `Plane3`        | `#22242C`                | `#E5E7EB`             | Active filter pills, secondary buttons, hover controls   |
| `Selected`      | `#252733`                | `#ECEFFC`             | Selected transfer row / active card                      |
| `TextPrimary`   | `#F4F4F5`                | `#111827`             | Primary titles, active speeds                            |
| `TextSecondary` | `#A1A1AA`                | `#4B5563`             | Secondary controls, inactive tabs                        |
| `TextMeta`      | `#949BA4`                | `#525B66`             | Column headers, metadata, status bar                     |
| `Border`        | `rgba(255,255,255,0.07)` | `rgba(15,23,42,0.09)` | Hairline dividers                                        |
| `Accent`        | `#5865F2` (Blurple)      | `#5865F2`             | Primary CTA, active progress bar, focus ring, stripe     |

Accent presets: `blurple` (`#5865F2`), `indigo` (`#6366F1`), `steel` (`#3B82F6`), `emerald` (`#10B981`), `mono` (`#D4D4D8`).

### 4.2 Monochrome Icon Set (9 Lucide SVGs)

Bundled in `src/icons/modern/` via QRC (`:/icons/modern/<name>.svg`), `1.5px` stroke, monochrome `currentColor` tinted at runtime by `ModernTheme`:
`transfers`, `search`, `rss`, `log`, `settings`, `menu`, `plus`, `inspector`, `close`.

### 4.3 Settings Persistence (SettingValue)

- `Appearance/ModernThemeEnabled` (`bool`, default `true`) — bypassed automatically if `Preferences::useCustomUITheme()` is `true`.
- `Appearance/ModernAccent` (`QString`, default `"blurple"`).
- `Appearance/ModernRowDensity` (`QString`, default `"comfortable"`, values `"comfortable"` | `"compact"`).
- `GUI/MainWindow/SideInspectorVisible` (`bool`, default `true`).

### 4.4 Platform & Accessibility Details

- Uses Qt `Fusion` style when Modern Dark is active for consistent cross-platform rendering (Linux/Windows/macOS).
- On Windows (`Q_OS_WIN`), sets `DWMWA_USE_IMMERSIVE_DARK_MODE` on top-level windows when dark mode is active.
- Respects `QApplication::layoutDirection()` (`Qt::LeftToRight` / `Qt::RightToLeft`) automatically across all `QHBoxLayout`, `QSplitter`, and custom `QPainter` drawing.

## 5. Verification Plan

- Unit tests in `test/testmoderntheme.cpp` (linked against `qbt_gui` + `Qt::Test` + `Qt::Widgets`, run via `QT_QPA_PLATFORM=offscreen ctest`):
  - Palette generation & dark/light lightness invariants.
  - All 5 accent presets + invalid accent fallback to `blurple`.
  - QSS generation contains valid surface tokens, accent hex, and zero syntax placeholders.
  - All 9 monochrome SVG icons load cleanly from `:/icons/modern/*.svg` and render non-null pixmaps.
  - `ProgressBarPainter` renders without crashing under `offscreen` for downloading, seeding, completed, stopped, and errored states in both LTR and RTL.
- Full C++ build (`cmake --build build`) and full CTest suite (`QT_QPA_PLATFORM=offscreen cmake --build build --target check`).
- Headless launch smoke test (`QT_QPA_PLATFORM=offscreen build/qbittorrent -v`).
