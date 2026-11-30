# Server + App Completion Plan (No Production)

- **Date:** 2026-11-01
- **Scope:** `apps/server`, `packages/shared`, `apps/mobile`, local services and development builds.
- **Estimate:** 27–38 developer-days. One developer: 6–8 weeks. Two developers: ~4 weeks.
- **Rule:** no production infrastructure, deployment, store, legal, beta or firmware work in this plan. Production-domain placeholders in `eas.json` stay untouched.

## Assumptions

- PostgreSQL, Redis, Qdrant, MinIO, Ollama, STT and TTS run locally through `scripts/services/` or the operator's native installs.
- Development provider keys exist for Gemini, Groq and OpenRouter. These are local/dev secrets, not production credentials.
- The mobile app targets the local server through a LAN `EXPO_PUBLIC_API_URL`, not the placeholder `api.robo.ai` hosts.
- An EAS development build and a physical Android device are available. Push verification uses development FCM credentials only.
- Existing server tests (57 files / 325 tests) remain the baseline.

## Out of Scope

- VPS, DNS, TLS, secret manager, production deployment.
- Production EAS/FCM credentials, store listing, Play Console, legal review, pricing, alpha/beta programs.
- Hardware procurement, firmware, wake word, device audio, OTA, LVGL, enclosure, sensors. A classic-ESP32 firmware scaffold now exists under `firmware/`; its build/device verification is tracked separately in `todo.md` R1.5/R2.4 and is not part of this plan.
- Voice confirmation on the device and barge-in (firmware implementation exists but is unbuilt/unverified).
- All R6 advanced items.

## Phase 1 — Development Loop and Mobile Verification (5–7 days)

- [ ] Start local services and verify server health, database migrations and AI provider calls.
- [ ] Point the mobile dev environment at the LAN API URL.
- [ ] Build and install an EAS development client on Android.
- [ ] Verify auth: sign-in, refresh, logout, session restore.
- [ ] Verify chat: SSE streaming, stop/error/timeout, history restore, tappable citations, confirmation cards.
- [ ] Verify Home: next class across days, draft and active exam countdown, inline task completion.
- [ ] Verify Schedule: create, edit, save/cancel, per-day Skip, Undo, delete.
- [ ] Verify exams: generate plan, approve, recalculate, reload, `?examId=` deep link.
- [ ] Verify push registration, foreground/background/killed delivery, cold-start routing and sign-out revocation using dev FCM.
- [ ] Verify contacts picker, camera capture, WebSocket reconnect and Android 16 edge-to-edge behavior.
- [ ] Run the existing Maestro smoke and sign-in flows.
- [ ] Add Maestro flows for schedule edit/undo, exam-plan reload, chat history and citations.
- [ ] Fix any runtime defects found; update `todo.md` only after the check is demonstrated.

**Closes:** APP-20, APP-04, APP-03, APP-06, APP-07, APP-23, X.2 Maestro, and the mobile-audit development-build/Maestro items.

**Exit:** all code-complete mobile items are verified on a development build; no production URL is required.

## Phase 2 — i18n and RTL Readiness (3–4 days)

- [ ] Inventory the remaining hardcoded strings across screens, alerts and validation messages.
- [ ] Move them into the en/hi dictionaries, keeping en/hi key parity.
- [ ] Localize dates, times and numbers for both locales.
- [ ] Finish start/end-aware layout styles.
- [ ] Run a forced-RTL development-build smoke test.
- [ ] Keep AI-generated reply text in its conversational language; do not translate stored content.

**Closes:** APP-28 and the mobile-audit i18n/RTL item.

**Exit:** English/Hindi switching updates the whole UI; no static string is left untranslated; the forced-RTL smoke test passes.

## Phase 3 — Server Tests and Hardening (10–14 days)

- [ ] Audit route and module coverage against `apps/server/src/modules`.
- [ ] Add endpoint/integration tests for the uncovered modules:
  - [ ] auth login/register/refresh rotation
  - [ ] users, settings, quiet hours and consents
  - [ ] devices pairing, token hashing and revocation
  - [ ] subjects and topics
  - [ ] todos
  - [ ] schedule entries and exceptions
  - [ ] reminders, snooze, deliveries and retries
  - [ ] exams, plans and readiness
  - [ ] contacts and pending actions
  - [ ] study sessions
  - [ ] analytics summary and subject trends
  - [ ] nudges and quiet hours
  - [ ] class notes
  - [ ] memories
  - [ ] admin feedback and deletion requests
  - [ ] account export/delete
- [ ] Add shared Zod schema and OpenAPI contract tests where coverage is missing.
- [ ] Run `pnpm --dir apps/server verify:data-lifecycle --execute` against local PostgreSQL, Qdrant and S3.
- [ ] Run the k6 500-VU device-session load test against the local server and fix failures.
- [ ] Optionally add a local latency summary from the existing per-turn timing logs.
- [ ] Fix defects found by any of the above.

**Closes:** X.2 unit/integration tests, X.1 data export/deletion verification, X.2 load test, and optionally the latency dashboard.

**Exit:** every module has at least one owned route test; server typecheck, lint and the full suite pass; data lifecycle and load tests pass locally.

## Phase 4 — Remaining Server/App Features (7–10 days)

- [ ] Run the BGE-M3 vs multilingual-e5 benchmark on a larger bilingual corpus and record the chosen embedding model.
- [ ] Verify the Hindi STT/TTS path end-to-end through the local server and add fixtures.
- [ ] Keep the second-language wake-word portion open as firmware-blocked.
- [ ] Optional: timetable import from photo (OCR plus review) — 4 days.
- [ ] Optional: missed-call follow-up where Android call-log permission and policy allow — 2 days.

**Closes:** LLM-09 embedding benchmark; the server-side part of the second voice language. The wake-word remainder stays blocked.

**Exit:** embedding model is chosen with recorded evidence; Hindi voice input/output works through the server; optional features are either delivered or explicitly deferred.

## Phase 5 — Server/App Sign-off (2–3 days)

- [ ] Run the full server suite, mobile typecheck, mobile lint and Maestro flows.
- [ ] Re-run the Android 16 development-build checklist.
- [ ] Reconcile `todo.md`, `report.md` and this plan with verified behavior.
- [ ] Record every remaining open item as production-blocked, firmware-blocked, optional or descoped.
- [ ] Freeze the server/app scope.

**Exit:** no server/app code item remains open without an explicit external blocker; the remaining list is only production, firmware/hardware, beta/launch or optional work.

## Sequencing

Critical path: **Phase 1 → Phase 2 → Phase 5**. Phase 3 and Phase 4 can run in parallel with Phases 1–2 once the local services and test database are ready. Do not start the final Maestro/device pass until Phase 2 is complete.

## Estimate

| Phase | Days | Can run in parallel with |
| ----- | ---- | ------------------------ |
| 1 — Dev loop and mobile verification | 5–7 | Phase 3 |
| 2 — i18n and RTL | 3–4 | Phase 3, Phase 4 |
| 3 — Server tests and hardening | 10–14 | Phase 1, Phase 2, Phase 4 |
| 4 — Remaining features | 7–10 | Phase 2, Phase 3 |
| 5 — Sign-off | 2–3 | — |
| **Total** | **27–38** | |

## Definition of Done

- [ ] All non-production server/app checkboxes in `todo.md` are demonstrated and checked.
- [ ] Every remaining open item is labeled production-blocked, firmware-blocked, optional or descoped.
- [ ] Mobile typecheck and lint pass; server typecheck, lint and tests pass.
- [ ] Maestro flows and the Android 16 development-build checklist pass.
- [ ] No production URL, deployment, store, legal or firmware claim is made by this plan.
