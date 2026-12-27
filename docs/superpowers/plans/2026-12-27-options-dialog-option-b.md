# Options Dialog (Option B) Implementation Plan

> **For agentic workers:** Executing inline per direct user instruction ("نفذ ب").

**Goal:** Implement the top 4-category + sub-tab strip + live search Modern Theme layout (Option B) for `OptionsDialog` without editing `optionsdialog.ui` or `.ts` files.

**Architecture:** Hide `m_ui->tabSelection` under Modern Theme while keeping it as the canonical selection model; insert a two-row modern navigation header (`modernSettingsTopBar` + `modernSettingsSubBar`) and bordered footer around `m_ui->hsplitter`; tag nested `QGroupBox`es with `modernNestedGroup="true"` and remove `QScrollArea` frames.

**Spec:** `docs/superpowers/specs/2026-12-27-options-dialog-option-b-design.md`

---

### Task 1: Modern Theme QSS Rules for OptionsDialog Option B
- Modify `src/gui/moderntheme.cpp`: add rules for `QFrame#modernSettingsTopBar`, `QFrame#modernSettingsSubBar`, `QPushButton[modernSubTab="true"]`, `QPushButton[modernSubTab="true"][modernSubTabActive="true"]`, and `QGroupBox[modernNestedGroup="true"]`.
- Update `test/testmoderntheme.cpp` to assert the new selectors exist in `buildStyleSheet()`.

### Task 2: Implement Option B Navigation, Live Search & Flat Sections in `OptionsDialog`
- Modify `src/gui/optionsdialog.h` and `src/gui/optionsdialog.cpp`:
  - Add `setupModernLayout()`, `syncModernNavigation(int tabIndex)`, `selectModernCategory(int categoryIndex)`, and `filterModernSettings(const QString &query)`.
  - Hook `changePage()` to call `syncModernNavigation()`.
  - Skip `loadSplitterState()` and `m_storeHSplitterSize` writes when `m_modernLayoutActive` is true.
  - Strip `QScrollArea` frames and tag nested `QGroupBox`es with `modernNestedGroup="true"`.

### Task 3: Local Build & Unit Tests
- Run `cmake --build build -j"$(nproc)" && QT_QPA_PLATFORM=offscreen cmake --build build --target check && git diff --check` (expect 28/28 passed).
- Keep all changes local until user asks to push/build Windows.
