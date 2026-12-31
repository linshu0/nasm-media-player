# Developer architecture map

This is the external map of how the NASM modules call each other. The source
remains the source of truth; this document highlights **entry points, call
order, ownership and invariants** that are hard to see from one small `.inc`
file. Keep it short and update it when a cross-module boundary changes.

## Startup and UI message flow

`src/mediaplayer.asm: Entry` is the single process entry.

```text
Entry
  -> ensure_single_instance
  -> identity_runtime_init -> settings_load -> history_stats_integration_init
  -> load_fonts -> theme_apply -> gdiplus_init -> register_class/create_main_window
  -> media_hotkeys_init -> ShowWindow
  -> load_library -> batch_favorites_load -> metadata_load -> lyrics_load
  -> rebuild_view/layout_update/cover_dispose/invalidate_window -> UpdateWindow
  -> file_state_scan_request (reset generation + PostMessageW self-message)
  -> playlists_load -> history_load_file -> search_history_load
  -> settings_restore_playback
  -> PostMessageW(WM_APP_IDENTITY_FLUSH) (derived sidecar flush; sync fallback if post fails)
  -> sleep_timer_reset -> timer_sync
  -> GetMessageW/TranslateMessage/DispatchMessageW loop
```

`mediaplayer.asm: WndProc` dispatches by message:

```text
WM_COMMAND -> handle_menu_command (features.inc)
              -> command handlers -> library/playlist/queue/search/settings helpers
WM_PAINT   -> draw UI helpers -> draw_list_row -> view arrays + file state
WM_APP_FILE_STATE_SCAN -> file_state_scan_step (8 slots)
                          -> PostMessageW next slice, or rebuild_view/invalidate_window
WM_APP_IDENTITY_FLUSH  -> metadata/lyrics/settings_identity_flush (one-shot; same set as WM_DESTROY)
WM_TIMER   -> on_timer_tick (single Timer owner) + on_timer work
WM_HOTKEY  -> media_execute (features.inc)
WM_APPCOMMAND -> record command; media_execute only for 11..14 when global hotkeys are not owned
WM_KEYDOWN -> search/edit controls first, then main-window keyboard shortcuts
```

Startup first paints the cached library, then queues the scan. Startup, F5 and
the check-files menu therefore share one incremental entry. Resets advance the
file-state generation so queued slices from an older request are discarded;
completion rebuilds and invalidates. `file_state_scan_tracks` remains the
synchronous compatibility entry for windowless probes and callers that must
finish immediately.

All UI state, view arrays and model writes are on the UI thread. There is no
worker thread. Functions ending in `_raw` usually mutate memory only; the named
public wrapper is responsible for saving/rollback and redraw.

## Main subsystems

### Library, views and file state

- `library.inc`: `load_library`, `rebuild_view`, sorting/filtering and library
  persistence. A slot is `g_view_order[index]` or a track slot; **track ID is
  stable, slot number is not an identity**.
- `search.inc`: query/edit state, `filter_view_by_search`, search history.
  `search_norm.inc` is a pure bounded text-normalisation helper used by both
  query and candidate fields; it does no I/O.
- `file_state.inc`: explicit `UNKNOWN/AVAILABLE/MISSING/UNAVAILABLE` and
  `PERMISSION_DENIED` per slot.
  Production callers are startup scan, F5, Relink success and playback
  open-failure refresh. `PERMISSION_DENIED` is a separate state;
  `UNAVAILABLE` covers remaining share/device/directory failures. State is not
  persisted.
- `virtual_view.inc` / `virtual_view_prod.inc`: pure scroll/index arithmetic,
  then production adapters for hit testing, wheel, clamp and ensure-visible.

### Playback and failure recovery

```text
playback_state.inc: intent / stream fact / reconciled BASS active -> g_playing projection
command/track_selected/timer -> bass_start_current* (extras.inc)
  -> bass_start_current_cycle
       -> bass_open_play_stream -> BASS_ChannelPlay
       -> success: state mark -> feat07 mark_success -> history_stats begin -> queue/history -> fade in
       -> per-track failure: bass_playback_fail -> note_failure -> choose_next
       -> shared backend absent: bass_playback_fail -> abort_backend_unavailable
                                  -> stopped (no candidate walk)
```

- `playback_state.inc` is the sole writer of playback intent, stream existence,
  backend activity and the legacy `g_playing` projection. `playback_state_read`
  is the common reader; Timer reconciles through `playback_state_reconcile`.
  [PLAYBACK_STATE.md](PLAYBACK_STATE.md) records the full contract and residual
  hardware boundaries.
- `extras.inc` owns real BASS calls, stream lifetime, error-code translation and
  player-bar feedback.
- `playback_guard_skip.inc` is a leaf decision module. It owns candidate snapshots,
  visited bits, bounded selection, per-track error counters and status text; it
  must not call BASS, write history, touch the filesystem or create windows.
- `playback_guard_integration.inc` prepares candidate order from the current
  view/queue, records the manual/automatic feedback kind and applies the chosen
  slot. `bass_start_current_cycle` is the sole retry loop.
- `audiofade.inc`, `effects.inc` implement fades/speed/EQ and are driven by
  playback state or timer work. A failure path clears stream/fade state before
  returning to stopped.
- `smtc.inc` handles system media controls; `desktollyrics.inc` is optional UI
  display work. Both must yield to the single Timer owner and UI thread.

### Time-driven work

`mediaplayer.asm` owns the only `SetTimer/KillTimer` calls and `timer_sync`.
Requested work (fade, playback save, SMTC, desktop lyrics, sleep deadline)
determines the next interval. `sleep_timer.inc` is a pure absolute-deadline
state machine; `sleep_timer_integration.inc` bridges real clock/stop/cancel.
Do not add a second timer or high-frequency polling in feature modules.

### Identity, relink and persistence

- `track_identity*.inc` owns the stable-ID v1 book, checksums, generation and
  monotonic `next_id`; deleted IDs become tombstones and are never reused.
- `queue_identity`, `ordered_identity`, `playlist_identity`, `settings_identity`,
  `metadata_identity`, `lyrics_identity` bind their legacy DAT bytes to stable
  IDs. Each loader validates the whole header/checksum/count and falls back to
  old slot order on mismatch. Sidecars are not a replacement for the old DAT.
- `relink.inc`: `track_relink` validates a missing/unavailable slot, new file,
  conflicts and BASS-open probe; then `identity_runtime_relink_prepare` stages
  the identity book, `relink_write_library` writes the old library format, and
  commit/restore completes or compensates. A normal write failure rolls back;
  a forced kill between independent files is a documented non-atomic window.
- `library_clear.inc` owns the rollbackable whole-library clear transaction;
  `track_identity_runtime.inc` exposes explicit clear prepare/commit/restore.
  Commit, compensation, retry state and crash residuals are specified in
  [`ARCH02_TRANSACTION.md`](ARCH02_TRANSACTION.md).
- The "real path" used to open a file and the "identity comparison path" used
  for lookup/hash must not be conflated. File operations and saved library
  paths should preserve the selected spelling/case.
- `batch_undo.inc` is the pure recent-batch undo model; `batch.inc` owns the
  five batch actions, outcome counts, snapshot rollback and persistence.
  Main-file commit is authoritative; identity-sidecar failure is reported as a
  partial/warning state rather than silently claiming full success.

### Imports, M3U and playlists

- `folder.inc`, `extras.inc` and `library.inc` perform synchronous import.
  `import_task.inc` is the pure counters/cancel state; `import_progress_ui.inc`
  paints it and checks Esc at clean file boundaries. Cancellation never aborts
  an in-flight decode/save; committed files stay, unstarted files do not commit.
- `playlist_import.inc` implements playlist-scoped import. When the current
  view is a user playlist, the `CMD_OPEN` / `CMD_IMPORT_FOLDER` handlers (and
  drag/drop) set `g_import_target_playlist`; files then go through
  `playlist_import_batch_path` / `playlist_import_single_path`: library hits
  are referenced via `playlist_import_add_to_target` (scan-before-capacity so
  already-present tracks are not reported as full), new files are silently
  imported and appended. `finish_playlist_import` saves, rebuilds the same
  playlist view without switching view or starting playback, and shows one
  playlist summary. Other views keep the original library import unchanged.
- `m3u_core.inc` is pure in-memory parse/serialize with bounded sizes/UTF-16
  validation. `m3u_playlist.inc` resolves relative paths against the M3U file,
  maps entries to existing library slots only, rejects missing/unknown/over-
  capacity items as a whole and atomically commits playlist changes.
  The File menu's selected-playlist wrappers set `g_ctx_playlist` from the
  current `VIEW_USER_BASE` view before calling the same dialog/commit path;
  the sidebar right-click path and current user-playlist track context menu
  set the same context before calling those dialogs.
- `playlists.inc`, `queue_identity.inc`, `ordered_identity.inc` own user
  playlist/queue/order data and their saves. Do not duplicate their save/rollback
  in a UI handler; call the owning helper.

### Statistics, settings and hotkeys

- `history_stats.inc` is a pure fixed-frame statistics model;
  `history_stats_store.inc` persists `history_stats_v1.dat`;
  `history_stats_integration.inc` hooks playback session begin/finish/ticks.
  Only real successful playback may create a history/stat entry.
- `stats_ui.inc` is the menu-facing consumer: "View -> Playback statistics"
  reads `history_stats_store_snapshot` (64-byte read-only summary plus UTC
  clock), resolves the most-played stable ID through the identity runtime and
  renders a MessageBox summary. "Clear playback statistics" refuses while
  playing, confirms, then calls `history_stats_store_clear` and reports
  success/failure; "Check file state" reuses the same scan as F5. The Help
  menu's offline backup explanation only points to the CLI/README and never
  runs restore inside the live process.
- `settings.inc` owns the settings page and writes; `settings_identity.inc`
  is its stable-ID sidecar.
- `hotkey_config.inc` is pure config validation/encoding;
  `hotkey_runtime.inc` owns Win32 registration, capture keys and atomic
  `hotkeys.dat` save/rollback. `mediaplayer.asm` maps `WM_HOTKEY` IDs to
  `media_execute`; action order is `[previous, play/pause, next, stop]`.
  Default VK order is Prev `0xB1`, Toggle `0xB3`, Next `0xB0`, Stop `0xB2`.
  When the complete global-hotkey set is registered, `WM_APPCOMMAND` values
  11–14 are still counted for diagnostics but are ignored by media dispatch;
  they are not executed a second time. When registration is not owned by this
  instance, the same values fall back to `media_execute`.
- `assoc.inc` owns the optional "default music player" registration: it writes
  ProgId / Applications / Capabilities / RegisteredApplications and per-format
  OpenWithProgids under HKCU, then opens the system Default Apps settings page
  for the app label (Windows 11 UCPD blocks direct `UserChoice` writes);
  disabling removes only this app's entries.
- Icon resources are `101` (light: white tile / black note) and `102` (dark:
  dark tile / white note). `register_class` and `tray_init` choose the resource
  from `g_theme_dark`; `theme_refresh_icons` (called at the end of
  `theme_apply`) pushes `WM_SETICON` to the window and refreshes the tray icon
  with `NIM_MODIFY` when the theme setting or system theme changes.

## Windows x64 calling contract

- Non-volatile registers `RBX, RBP, RDI, RSI, R12-R15` must be restored before
  return. `RAX, RCX, RDX, R8-R11` are volatile and cannot be assumed across a
  call. This is especially important for values stored temporarily in `EDX`.
- Save registers whose callee-save ownership is changed at function entry and
  pop in reverse order on **every** return path. Keep `RSP` 16-byte aligned
  before calls and reserve 32-byte shadow space for Windows APIs.
- Check 64-bit quantities with a 64-bit API (`GetFileSizeEx`), not the low half
  of a legacy return value. Validate exact read counts before parse/commit.
- The asm modules are hand-written: comments must state contract/ownership,
  not narrate each instruction. Add an entry comment when a function:
  changes non-volatile registers, accepts pointer/length/capacity pairs,
  has side effects (file/UI/timer/BASS), or can return partial success.

## Change guide

1. Locate the owning module by the table above before editing a caller.
2. Trace the call chain from WndProc/timer through pure helper to OS boundary.
3. Keep pure decision modules leaf-only (no Windows/BASS/file/UI calls).
4. Put state snapshots and rollback beside the function that mutates and saves.
5. Test both normal and failure paths, including register/stack boundaries.
6. Update this document only when module responsibility or cross-module call
   boundaries change. It is an external annotation, not a duplicate of code.
