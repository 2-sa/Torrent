# Options Dialog — Option B (Top 4-Category + Sub-Tabs + Search)

**Date:** 2026-12-27
**Selected Approach:** Option B — 4 top primary categories + sub-tab pill strip + live search, approved via interactive mockup (`options_dialog_mockups.html`).

## Intent & Goals

- Replace the cramped vertical sidebar in `OptionsDialog` with a clean top 4-category navigation bar + sub-tab strip + live search input so content gets full dialog width.
- Eliminate nested `QGroupBox` borders and `QScrollArea` outer frames across all 9 settings pages.
- Keep `src/gui/optionsdialog.ui` and all `.ts` translation files 100% untouched for conflict-free upstream merges.

## Structure

- **Primary Categories (Row 1 + Search)**:
  1. App (`TAB_UI`, `TAB_DOWNLOADS`)
  2. Network (`TAB_SPEED`, `TAB_CONNECTION`, `TAB_BITTORRENT`)
  3. Tools (`TAB_SEARCH`, `TAB_RSS`)
  4. System (`TAB_WEBUI`, `TAB_ADVANCED` — respecting `DISABLE_WEBUI`)
- **Sub-Tabs (Row 2)**: Pill buttons dynamically synchronized with `m_ui->tabSelection` so programmatic calls (`showConnectionTab`, `showSpeedWidgetSetting`, `showRSSTab`, `m_storeLastViewedPage`) stay 100% in sync.
- **Live Search**: Filters top-level `QGroupBox` sections across pages by matching titles and child widget labels, automatically jumping to the first matching page if the current page has no matches.
- **Zero Nested Borders**: Inner `QGroupBox`es inside outer `QGroupBox`es are tagged with `modernNestedGroup="true"` (borderless flat style), and all `QScrollArea`s use `QFrame::NoFrame`.
