# Force Bond / OdysseyMP decisions

## Shared conversations — 2 November 2026

The host leads conversations and selects replies. The guest watches the
replicated conversation and its results. Keep the existing shared-dialogue
and shared-scene model; independent per-player conversations are not planned.
Keep the busy-object guards and host-authoritative execution of all dialogue
conditions, scripts, journal changes and world consequences.

This decision supersedes the independent-conversation proposal in the Step 3
evaluation report. The report remains a historical record of that evaluation.

## Force Bond integration — 3 November 2026

- Keep the engine's party defeat/recovery model. Do not port the injected
  runtime's click-to-revive experiment.
- Keep native engine player presentation, portraits and names.
- Steam is the intended player-facing connection/invitation route. Direct
  local socket connections remain a developer test route, not the public UX.
- Use native engine HUD rendering and input for chat and voice indicators.
  Do not load the legacy injected kotor_overlay.dll into this engine.
- Restore a host-only, opt-in F7 administration menu without test-partner or
  companion spawners.
- Reuse the Force Bond launcher and Discord application identity. Neither
  launcher/Steam migration nor proximity voice is complete yet.

Engine capacity in the current code: story defaults to 2 clients plus host;
free mode defaults to 7 clients plus host. This is a configured limit, not a
claim of tested 3/8-player campaign compatibility. Force Bond still targets
two players initially.

## Two selectable campaign modes — 3 November 2026

The user approved exposing both profiles rather than choosing one globally:

- Story: up to 3 including host, host companions/stand-ins, shared inventory.
- Story+: up to 8 including host, own guest characters and personal inventory.

Story+ maps to the existing internal `free` profile. Keep `free` on the wire
and in existing saves. Public UI uses Story+. The host owns the world and
shared conversation choices in both modes. These limits replace the earlier
two-player product target above; only two-process validation exists so far.
Lobby metadata and Discord capacity must follow the actual host profile;
a guest's saved launcher preference must not override a joined host's mode.
