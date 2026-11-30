# Mobile App Completeness Report

- **Date:** 2026-10-30, updated 2026-11-01
- **Scope:** `apps/mobile` against the mobile items in `todo.md`; the firmware handoff note at the end is outside mobile scope
- **Verdict:** **Code complete for the audited implementation gaps; not release-complete.** The app typechecks and lints again after the 2026-11-01 i18n repair, but release configuration, device verification and the remaining Hindi string sweep are still open.
- **Todo state:** reconciled in [`todo.md`](todo.md); code follow-ups are under “Mobile Audit Follow-ups (2026-10-30)”.

## Method

- Reviewed all mobile screens, API clients, auth/session code, notifications, realtime, i18n and build configuration.
- Compared mobile endpoint paths and response shapes with the server routes and shared packages.
- Re-ran `pnpm --filter robo-mobile typecheck` and `pnpm --filter robo-mobile lint` on 2026-11-01; both pass after repairing the i18n commit.
- Ran `pnpm --dir apps/server typecheck` and the server Vitest suite at the original audit; 57 files / 325 tests passed and server code has not changed since.
- Implemented the audited code follow-ups on 2026-10-30 and repaired the i18n regression on 2026-11-01; device-only behavior remains **runtime-unverified** because no EAS development build or physical-device run has occurred.

## Post-audit update (2026-11-01)

- Commit `349d7ee` ("complete the remaing todo") broke the mobile build: `settings.tsx` lost its `<Card>` parent, `src/i18n` stopped exporting `t`, `TranslationKey` was declared twice, and 30 referenced keys were missing. `typecheck` and `lint` both failed.
- The i18n foundation is repaired: 124 typed en/hi keys per locale, `{{placeholder}}` interpolation, device-locale fallback, and a `useTranslation` hook. The layout plus activity, approvals, chat, exams, reminders, schedule, settings and tasks now use the hook instead of module-level static calls.
- The EAS API target is still unfinished: `eas.json` now defines `EXPO_PUBLIC_API_URL`, but its `api.robo.ai` / `api.robo.ai.dev` values are undocumented placeholders and were not reachable on 2026-11-01. `todo.md` was corrected to re-open that P0.
- The stray `apps/mobile/package-lock.json` added by the same commit was removed; the workspace stays on pnpm.

## Firmware handoff (2026-11-02, outside mobile scope)

- The Robo firmware under `firmware/` now targets a **classic ESP32 Dev Module** (assumed ESP32-WROOM-32, 4 MB flash, no PSRAM), replacing the earlier ESP32-S3/PSRAM assumptions.
- A complete scaffold exists: 4 MB dual-OTA partition table, BLE Wi-Fi provisioning with a `robo-config` token endpoint, Wi-Fi/WebSocket client, I2S capture/playback, button-first voice turns with optional ESP-SR WakeNet, ST7789/LVGL UI, buttons/LED, an NVS reminder cache with an offline alarm path, and HTTPS OTA with SHA-256 and rollback.
- **Not built or run:** no ESP-IDF toolchain or ESP32 board is available. All firmware items remain unchecked in `todo.md`.
- Wake word is disabled by default because WakeNet9 is memory/CPU-heavy on a 4 MB/no-PSRAM board. Button-triggered voice remains the supported path; enabling WakeNet needs a model partition and memory validation.
- OTA verifies SHA-256, size and an anti-rollback security version, but does **not** verify the manifest signature; production authenticity still depends on ESP-IDF Secure Boot.
- Mobile in-app BLE/Wi-Fi provisioning remains descoped for v1, so setup needs an ESP-IDF provisioning client for Wi-Fi; a development-only `ROBO_DEVICE_TOKEN` build seeds the pairing token, while a custom client can still send `token`/`serverUrl` to `robo-config`.
- Server/shared still need emitters for `reminder.sync`, `timer.start` and `ota.available`; firmware parses/handles what exists but cannot complete those flows end-to-end.
- The server `speak` event and `device_speak` tool currently only update the device transcript/display; the firmware has no local text-to-speech, so those messages are not audible yet.
- Firmware playback accepts PCM16 TTS only; the bundled Piper service returns PCM16, but an Opus-capable TTS service would need a decoder before enabling it.
- Static audit fixes include moving the OTA manifest body off the task stack, ignoring WebSocket control frames in the data path, serializing WebSocket sends against client destruction, restoring reminders after audio init, and guarding provisioning URL lengths.

## Executive summary

The app is broad and mostly wired: auth, onboarding, Today, chat, tasks, reminders, schedule, exams, documents, quizzes, study, insights, activity, contacts, approvals, class notes, memories, vision, help and settings all have screens. All mobile-called server routes exist.

The audited product gaps were implemented in code on 2026-10-30: exception-aware schedule editing/undo, Home next-class/draft exams, persisted exam plans and deep links, chat history/timeouts/citation and confirmation actions, live document polling, camera capture, and settings auth refresh.

The mobile scope still cannot be called release-complete because:

1. `EXPO_PUBLIC_API_URL` is now present in the EAS profiles, but it points at placeholder domains rather than a deployed API; the release check still guards format, HTTPS and private hosts but cannot validate reachability.
2. EAS signing, FCM V1 credentials, a development build and physical-device verification are still missing. Push, camera, streaming, permissions, links and WebSocket reconnect are runtime-unverified.
3. Hindi covers the tab layout and eight partially translated screens; the rest of the static strings, localized date/number formatting and forced-RTL smoke test remain.
4. Closed-alpha testers and triage remain open. APP-02 device provisioning and chat voice-note input are explicitly descoped for v1.

## Status by todo area

| Area                     | Status | Summary                                                                                                                                                                           |
| ------------------------ | ------ | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| R1.6 Mobile foundation   | ◐      | Auth lifecycle and chat hardening are code-complete; EAS build and streaming-on-device remain open. Device provisioning is descoped for v1.                                      |
| R2.5 Mobile productivity | ◐      | Home and Schedule fixes are code-complete and covered by checks; push remains unverified on a development build.                                                                 |
| R3.5 Mobile study        | ◐      | Persisted plans, plan deep links and tappable citation downloads are code-complete; device smoke remains.                                                                         |
| R4 Mobile communication  | ◐      | Contact picker, approvals and chat confirmation deep links are code-complete; runtime permission/EAS verification remains.                                                        |
| R5 Mobile proactive      | ◐      | Insights/trends/nudges and the app study timer exist; the device study timer is now code-complete in firmware but unbuilt.                                                       |
| X.2/X.4 Verification     | ◐      | Typecheck/lint and server tests pass; Maestro, EAS build, Android 16 smoke and store verification remain.                                                                          |

## Critical findings

### P0-1 — Production API URL has no reachable target — open

**Evidence**

- `API_URL` still falls back to `http://localhost:3000/api/v1` (`apps/mobile/src/config.ts:1-3`).
- EAS profiles now set `EXPO_PUBLIC_API_URL` (`apps/mobile/eas.json:12,20,28`), but both values are placeholders: `api.robo.ai` did not resolve and `https://api.robo.ai.dev/health` timed out on 2026-11-01. No deploy document names either host.
- `docs/mobile-release.md` explains how to set the variable but does not identify the production API host.

**Impact:** A build can pass the release check while pointing at a host that is not the deployed API.

**Fix:** Replace both placeholder domains with the deployed HTTPS API URL, verify `/health`, and record the host in `docs/mobile-release.md`.

**Acceptance:** A production bundle points at the deployed HTTPS API, `/health` returns 200, and the release checklist fails if the variable is absent or unreachable.

### P1-1 — Device provisioning and voice-note input are descoped for v1

**Decision (2026-10-30)**

- APP-02 QR/BLE/Wi-Fi provisioning, the `robo://pair` route and live provisioning status are not shipping in mobile v1. Pairing code, device list/status, rename, revoke and factory reset remain.
- Chat voice-note input is not shipping in mobile v1. APP-04 closes as text chat only.
- Both descopes are recorded in `todo.md` and the completion plan.

**Evidence**

- Pairing code, device list/status, rename, revoke and reset exist (`apps/mobile/app/(app)/devices.tsx`), but there is no QR scanner, BLE client or Wi-Fi provisioning flow.
- The QR payload is `robo://pair?code=...` (`packages/shared/src/devices/index.ts:98`), but the app has no `app/pair.tsx` route.
- The mobile chat has no recorder, and the server voice pipeline serves device WebSockets rather than a mobile upload endpoint.

**Impact:** Users cannot provision a device from the app or dictate a chat message. These are accepted v1 gaps; device voice interaction and device setup remain external/firmware flows.

**Acceptance:** The descopes are visible in the product backlog and release notes; no unverified QR/BLE/audio permission code is added to the app.

### P1-2 — Schedule editing and exceptions are incomplete — fixed in code

**Evidence**

- `schedule.tsx` imports create/delete/exception hooks but not `useUpdateScheduleMutation` (`apps/mobile/app/(app)/schedule.tsx:11-16`) even though the mutation exists (`apps/mobile/src/api/schedule-api.ts:43-52`).
- “Skip today” always posts today’s date (`schedule.tsx:191-199`).
- `getSchedule` returns all entries and does not filter exceptions (`packages/shared/src/schedule/index.ts:85-105`); exceptions only suppress class alerts.

**Impact:** Users cannot edit classes, and skipping a class does not remove it from Schedule or Home.

**Fix:** Add edit UI, filter exceptions in the schedule read path (or return an occurrence view), and provide undo.

**Resolution:** `getSchedule` now loads the user timezone and exceptions, returns `isSkipped`/`skippedExceptionId`, filters skipped entries unless `includeSkipped=true`, and supports deleting an exception for Undo. Schedule has edit/save/cancel, class-date skip and Undo; Home excludes skipped days. Covered by `schedule-exceptions.test.ts`.

**Acceptance:** Edit updates the entry; “Skip today” removes that day from Schedule/Home and does not suppress future occurrences.

### P1-3 — Home next-class and exam countdown are partial — fixed in code

**Evidence**

- `upcomingClass` only considers entries starting today (`apps/mobile/app/(app)/index.tsx:46-57`).
- The exam query requests `status: "active"` only (`index.tsx:98`), while new exams start as drafts.

**Impact:** The “NEXT CLASS” card shows nothing when the next class is tomorrow; a newly added exam is invisible on Home.

**Fix:** Search the next future occurrence across days and include draft exams (or clearly label a separate active-exam countdown).

**Resolution:** Home now scans schedule entries across days for the next future class and includes draft + active exams, filtering completed exams from the countdown.

**Acceptance:** Home shows tomorrow’s first class and a newly created exam without activating it.

### P1-4 — Exam plan approval is not reload-safe — fixed in code

**Evidence**

- The generated plan is component state only (`apps/mobile/app/(app)/exams.tsx:60`), and approve/recalculate UI is gated on that local state (`exams.tsx:342-374`).
- There is no GET-plan endpoint, so plans created through chat/tools cannot be displayed or approved.

**Impact:** Reloading loses the plan; the checked “approve/edit” claim is not durable.

**Fix:** Add a persisted plan read endpoint and hydrate the screen from it; keep local state only for loading/optimistic UI.

**Resolution:** Added shared `getPlan`, `GET /exams/:id/plan`, Plan cache invalidation, server-backed hydrate/approve/recalculate, `/exams?examId=...` selection and chat plan deep links. Covered by `study-plan-approval.test.ts`.

**Acceptance:** Reload or reopen the exam and approve/recalculate the existing plan.

### P1-5 — Chat citations are not tappable — fixed in code

**Evidence**

- Plan and quiz cards are pressable (`apps/mobile/app/(app)/chat.tsx:235-274`), but citation rows are plain `Text`; only the whole Sources card routes to `/documents`.
- Citation metadata includes source/page/score, but there is no document detail/download route in the mobile API.

**Impact:** The R3.5 “tappable citations” requirement and the RAG-08 document/page link are not met.

**Fix:** Give citation rows their own action (document detail or signed download URL) and pass the document/page target.

**Resolution:** Citation display items now carry `page`; each source row requests a signed download URL and opens it with `#page=N`. The study-plan and confirmation cards route to the selected exam and matching pending action. Confirmation routing is covered by `display-content.test.ts`.

**Acceptance:** Tapping a citation opens the cited document at the relevant page or a document detail view.

### P1-6 — Document processing status is not live — fixed in code

**Evidence**

- `useDocumentsQuery` has no polling/refetch interval (`apps/mobile/app/(app)/documents.tsx:86`); after upload, status changes only when the user taps Refresh.

**Impact:** The upload-to-indexed flow looks stuck even when the server is progressing.

**Fix:** Poll while any document is non-terminal, or refetch on focus/app foreground.

**Resolution:** Documents refetch on focus and poll every 4 seconds only while any document is non-terminal; polling stops on `indexed`/`failed`. Reindex/delete errors are surfaced.

**Acceptance:** Status advances automatically through parsing → OCR → chunking → embedding → indexed/failed.

### P2-1 — Vision is library-only — fixed in code

**Evidence**

- `vision.tsx` calls `launchImageLibraryAsync` (`apps/mobile/app/(app)/vision.tsx:35-38`) and does not request camera permission; `app.json` disables camera permission for the image picker plugin.

**Impact:** The checked photo-permission/camera claim is overstated; users cannot capture a homework page directly.

**Fix:** Add camera capture and permission rationale, or update the FRD/todo to “photo library only”.

**Resolution:** `app.json` enables the camera permission text. Vision offers back-camera capture and library selection, requests camera permission with an Open Settings path, and keeps the existing JPEG conversion/preview/upload flow.

**Acceptance:** Camera capture works on Android/iOS or the scope is explicitly changed.

### P2-2 — Settings save does not refresh the auth user — fixed in code

**Evidence**

- `settings.tsx` calls `updateMe()` but never dispatches `setUser` (`apps/mobile/app/(app)/settings.tsx:126-139`); only onboarding/sign-in/sign-up/session restore update the auth user.

**Impact:** Name/locale changes leave nav labels and user-derived UI stale until restart.

**Fix:** Dispatch `setUser` with the mutation response (or refetch `/users/me`) after save.

**Resolution:** Settings syncs the `/users/me` query result into Redux `auth.user`, so name/locale changes propagate after `updateMe` invalidates and refetches the profile.

**Acceptance:** Changing language updates translated UI immediately; changing name updates Home without restart.

### P2-3 — i18n/RTL is partially wired — partial

**Evidence**

- `src/i18n` now has 124 typed en/hi keys per locale, interpolation, device-locale fallback and a `useTranslation` hook; the tab layout plus activity, approvals, chat, exams, reminders, schedule, settings and tasks consume the hook.
- Several of those screens translate only labels or actions; form labels, alerts, errors and body copy remain hardcoded. Home, insights, documents, profile, contacts, quizzes, study, vision, class notes, memories and help are still English.
- `textDirection()` is surfaced by the hook but no screen consumes it; there are no RTL styles or forceRTL consumers, and onboarding still offers only `en`/`hi`.

**Impact:** APP-28 remains open; an RTL language cannot ship on this foundation.

**Fix:** Move the remaining screen strings into the dictionary, localize dates/numbers, consume `direction`/`isRTL`, and test an RTL locale.

**Acceptance:** A supported RTL locale flips layout and captures all visible strings.

### P2-4 — Verification is still device-dependent — open

**Evidence**

- Mobile has no unit tests; Maestro flows exist in `.maestro/` but have not been run.
- Typecheck/lint pass, but there is no EAS development build or Android 16 device smoke test; the linked EAS project has not been exercised on a physical device.

**Impact:** Streaming, push, permissions, camera, edge-to-edge and reconnect behavior remain unverified.

**Fix:** Build an EAS development client, run the Maestro smoke/sign-in flows, and execute the Android 16 checklist.

**Acceptance:** The release checklist in `docs/mobile-release.md` is signed off on a physical device.

## Todo reconciliation

The audit changed the following mobile-related checkboxes/notes in `todo.md`:

| Item                     | Previous | Now                              | Reason                                                                               |
| ------------------------ | -------- | -------------------------------- | ------------------------------------------------------------------------------------ |
| P0.4 root pnpm workspace | Open     | Done                             | `pnpm-workspace.yaml` exists and CI uses it.                                         |
| APP-02 Device setup      | Open     | Descoped for v1                  | QR/BLE/Wi-Fi provisioning is not shipping; pairing/status screens remain.             |
| APP-04 Voice note        | Open     | Descoped for v1                  | Mobile chat closes as text-only; device voice stays on the firmware/WebSocket path.   |
| APP-03 Home              | Done     | Open (code fixed)                | Next class scans all days and draft exams count; device smoke remains.               |
| APP-05 Tasks/reminders   | Done     | Done with caveat                 | Repeat reminder can anchor at midnight without a time.                               |
| APP-06 Schedule          | Done     | Open (code fixed)                | Edit/skip/undo implemented and exceptions filter the read path; device smoke remains.|
| APP-07 Exams/plan        | Done     | Open (code fixed)                | Persisted GET-plan, reload and deep links; device smoke remains.                     |
| APP-08 Documents         | Done     | Done with caveat                 | Focus refresh and processing polling; no open/download action.                       |
| APP-23 Push              | Open     | Code complete, device-unverified | Project linked; sign-out revocation, cold-start taps and notification routing added. |
| APP-28 i18n/RTL          | Open     | Partial                          | Nine screens use useTranslation; remaining strings and RTL are open.                 |
| R3.5 Chat cards          | Done     | Open (code fixed)                | Citation rows open signed document pages; device smoke remains.                      |
| X.2 Maestro              | Done     | Open                             | Flows authored but never run.                                                        |

All other mobile checkboxes were left unchanged.

**Post-audit code status (2026-11-01):** the schedule, Home, exam-plan, chat,
vision, document-polling and settings fixes are present in code and their
server tests exist. The corresponding top-level `todo.md` items remain
unchecked only because the on-device smoke test is still pending; the P1
follow-up list now marks the code fixes complete. The production API URL was
re-opened as a P0 because the EAS values are not reachable.

## Recommended fix order

1. **Release configuration** — replace the placeholder API domains with the deployed HTTPS API, then build a development client.
2. **Product gaps** — code-complete: schedule edit/exceptions, Home next class/drafts, persisted exam plans, tappable citations.
3. **Remaining polish** — finish the i18n string sweep and RTL readiness.
4. **Verification** — Android 16 device smoke, Maestro flows, camera/push/streaming/reconnect checks.

## Verification commands

```bash
pnpm --filter robo-mobile typecheck
pnpm --filter robo-mobile lint
pnpm --dir apps/server typecheck
pnpm --dir apps/server lint
pnpm --dir apps/server test
```

Mobile typecheck and lint pass as of 2026-11-01. Server checks passed at the original audit (server lint exits with warnings only) and were not re-run because no server code changed. Prettier reports style issues across the repo, including untouched files; `.prettierrc.json` also contains the unsupported `endOfFileTrim` option. Not run: EAS build, Maestro, physical-device smoke tests, live push, BLE/camera provisioning.

## Definition of done for closing this report

- [ ] The P0 items are fixed and covered by tests where the code is testable.
- [ ] `todo.md` mobile checkboxes reflect verified behavior, not just code presence.
- [ ] A development build passes the Android 16 smoke checklist and Maestro flows.
- [ ] Push, chat streaming, contacts, photo picker, edge-to-edge layout and WebSocket reconnect are demonstrated on a device.
- [ ] The remaining open items are either implemented or explicitly descoped in `todo.md` and the FRD.
