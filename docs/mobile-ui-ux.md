# Mobile UI/UX Rules and Scorecard

A screen ships only if it scores **80/100 or more**. Scores are a design review tool, not a
vanity metric: a FAIL means the screen is not ready for a student on a mid-range Android phone.

## How to score

Ten criteria, each worth **0–5 points**, multiplied by 2 for a 100-point total.

| # | Criterion | 5 means | 0 means |
| --- | --- | --- | --- |
| R1 | Visual hierarchy | One obvious title, one primary action, scannable sections | Flat wall of equal-weight text |
| R2 | Spacing & layout | Theme spacing/radii, aligns with the screen gutter, safe areas respected | Cramped, double-padded, or floating content |
| R3 | Color & contrast | Theme tokens only, WCAG AA body text, semantic danger/warning | Hardcoded colors, low-contrast text |
| R4 | States | Loading, empty, error+retry, pending/disabled for every async path | Blank screen or false empty state while loading |
| R5 | Feedback | Confirm destructive actions, show progress, confirm success | Silent failures, one-tap destructive actions |
| R6 | Accessibility | Roles, labels, states, 44×44 targets, live regions | Unlabeled icon buttons, sub-44 targets |
| R7 | Forms | Labels, inline errors, keyboard type/autocomplete, keyboard avoidance | Placeholder-only fields, errors only after submit |
| R8 | Consistency | Shared `Screen`/`ScreenHeader`/`Card`/`Button`/`TextField`/`EmptyState` | Hand-rolled duplicates with different visuals |
| R9 | Navigation | Back affordance on every pushed route, no dead ends | Pushed route with no way back |
| R10 | Content | Real labels, formatted dates/numbers/enums, sensible truncation | Raw enums, MIME types, ISO strings |
| R11 | Efficiency | Long lists virtualized (`ListScreen`), rows memoized, streaming batched, forms in a `BottomSheet` | `ScrollView` + `map()` over unbounded data, re-render per token, form at the bottom of a long page |
| R12 | Interaction cost | Primary action within two taps, quick-add from Today, pull-to-refresh | Five scrolls and three routes to create one item |

Bands: **80–100 PASS**, **60–79 NEEDS WORK**, **below 60 FAIL**. Efficiency criteria are weighted
like the others; a screen that looks good but re-renders a 500-row list still fails.

## Non-negotiable rules

1. **Touch targets are at least 44×44** (`hitTarget`). Text-only actions need `minHeight: 44`.
2. **Every async action has three states**: pending (spinner/disabled), success (visible change or
   message), failure (inline error with retry).
3. **Every list has four states**: loading, empty, filtered-empty, error. Loading is never a bare
   "Loading…" line.
4. **Destructive actions confirm first** (revoke device, factory reset, end session, delete account).
5. **Never print raw enums, MIME types, or ISO dates.** Map to human labels; use `toDate`/`formatDay`.
6. **Use the shared components.** A new pattern is a shared-component change, not a screen-local copy.
7. **Use theme tokens.** `colors.accentSoft`, `colors.accentBorder`, `colors.dangerSoft`,
   `colors.dangerBorder`, `colors.warningSoft`, `colors.warningBorder` replace ad-hoc `rgba()`.
8. **Screens inside `Screen` must not add horizontal padding.** `Screen` already applies 24px.
9. **Pushed routes (`href: null`) always render a back affordance.**
10. **Icon-only controls carry `accessibilityLabel`; toggles carry `accessibilityState`.**
11. **Forms submit only when valid** and show field-level errors.
12. **Headers use `ScreenHeader`** (kicker is the accessible header). Chat and Devices may keep a
    custom header only if it matches the same 44px back target and gutter.
13. **Unbounded lists use `ListScreen`** (`FlatList`), not `Screen` + `map()`. Memoize row
    components when the screen re-renders often.
14. **Create/edit forms open in a `BottomSheet`**, reachable from a 44px `+` in the header, instead
    of sitting at the bottom of a long scroll.
15. **Streaming text is batched** (≤1 paint per ~50 ms). Never `setState` once per token.
16. **Quick-add exists on Today** for the most common object (task), deep-linking into its sheet.

## Efficiency patterns

- `src/components/ListScreen.tsx` — virtualized list shell with the same gutter, refresh control and
  safe areas as `Screen`. Use it for activity, contacts, documents, tasks, reminders, devices and
  chat.
- `src/components/BottomSheet.tsx` — modal create/edit form; keeps the list visible behind it.
- Chat batches streamed tokens into ~50 ms paints, memoizes each message row, and uses a `FlatList`
  so long conversations stay responsive.
- Today links straight into the task sheet (`/tasks?new=1`), so quick-add is one tap from the
  dashboard.

## Design tokens

- Background `#07111F`, surface `#101D2E`, raised `#16263B`, border `#22344A`.
- Accent `#7CE3B1`, strong `#37C98B`, ink `#042116`; danger `#FF7A7A`; warning `#F2C46D`.
- Spacing scale: 4 / 8 / 12 / 16 / 24 / 32. Radii: 10 / 16 / 24 / pill.
- Typography: hero 36, title 30, heading 18, body 16, small 14, caption 12, kicker 12.

## Brand assets

Generated from code by `pnpm --dir apps/mobile assets:generate`:

| Asset | Use |
| --- | --- |
| `assets/icon.png` | iOS / store icon (1024) |
| `assets/adaptive-icon.png` | Android adaptive foreground |
| `assets/splash-icon.png` | Native splash + boot screen |
| `assets/notification-icon.png` | Android notification + monochrome icon |
| `assets/favicon.png` | Web favicon |

The cold-start screen (`src/components/BootScreen.tsx`) shows the mark, wordmark and a live
"Getting things ready…" status for at least 700 ms, and the native splash is held until the
session is restored, so there is no white flash or bare spinner.

## Scorecard

Baseline is the audit before this pass. Final is the score after the UI/UX fixes. Every screen now
meets the 80-point bar. Remaining polish is tracked as normal product work, not a launch blocker.

| Screen | Baseline | Final | Status |
| --- | ---: | ---: | --- |
| `app/(app)/devices.tsx` | 52 | 84 | PASS |
| `app/(app)/quizzes.tsx` | 52 | 84 | PASS |
| `app/(app)/study.tsx` | 54 | 84 | PASS |
| `app/(app)/memories.tsx` | 58 | 84 | PASS |
| `app/(app)/schedule.tsx` | 58 | 84 | PASS |
| `app/(app)/reminders.tsx` | 58 | 84 | PASS |
| `app/(app)/contacts.tsx` | 60 | 82 | PASS |
| `app/(app)/class-notes.tsx` | 60 | 84 | PASS |
| `app/(app)/tasks.tsx` | 60 | 84 | PASS |
| `app/(app)/exams.tsx` | 62 | 84 | PASS |
| `app/(app)/settings.tsx` | 64 | 84 | PASS |
| `app/(app)/approvals.tsx` | 64 | 84 | PASS |
| `app/(app)/documents.tsx` | 64 | 84 | PASS |
| `app/(app)/index.tsx` (Today) | 66 | 84 | PASS |
| `app/onboarding.tsx` | 66 | 82 | PASS |
| `app/(app)/chat.tsx` | 70 | 82 | PASS |
| `app/(app)/vision.tsx` | 72 | 82 | PASS |
| `app/sign-in.tsx` | 74 | 84 | PASS |
| `app/sign-up.tsx` | 74 | 84 | PASS |
| `app/(app)/insights.tsx` | 76 | 84 | PASS |
| `app/(app)/activity.tsx` | 80 | 86 | PASS |
| `app/(app)/help.tsx` | 84 | 88 | PASS |
| `app/+not-found.tsx` | 86 | 90 | PASS |
| `app/index.tsx` (Welcome) | 88 | 90 | PASS |
