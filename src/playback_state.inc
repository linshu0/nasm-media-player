;  playback state contract.
;
; The three independent facts are:
;   g_play_intent       - the user/command currently wants playback;
;   g_bass_stream       - a live BASS stream handle exists;
;   g_bass_active_state - the last reconciled BASS channel activity.
;
; g_playing remains as a compatibility projection.  It is one only while
; playback is intended, the backend and stream are usable, and the last
; reconciled backend state is ACTIVE_PLAYING.  Every consumer reads it through
; playback_state_read; Timer uses playback_state_reconcile before acting.

PLAYBACK_INTENT_STOP        equ 0
PLAYBACK_INTENT_PLAY        equ 1

PLAYBACK_ACTIVE_UNAVAILABLE equ 0
PLAYBACK_ACTIVE_STOPPED     equ 1
PLAYBACK_ACTIVE_PLAYING     equ 2
PLAYBACK_ACTIVE_STALLED     equ 3
PLAYBACK_ACTIVE_PAUSED      equ 4
PLAYBACK_ACTIVE_UNKNOWN     equ 5

section .bss
g_play_intent       resd 1
g_bass_active_state resd 1
; Compatibility fields remain at their existing addresses/names.
g_bass_ok           resd 1
g_bass_stream       resd 1

section .text

; Recompute the legacy projection from the three facts.  This routine changes
; only EAX so read-only UI/SMTC callers keep their live volatile registers.
playback_state_sync_compat:
    xor eax, eax
    cmp dword [rel g_play_intent], PLAYBACK_INTENT_PLAY
    jne .store
    cmp dword [rel g_bass_ok], 0
    je .store
    cmp dword [rel g_bass_stream], 0
    je .store
    cmp dword [rel g_bass_active_state], PLAYBACK_ACTIVE_PLAYING
    jne .store
    inc eax
.store:
    mov [rel g_playing], eax
    ret

; Single compatibility reader.  It also repairs the projection if a snapshot
; restored compatible facts through a different legacy path.
playback_state_read:
    jmp playback_state_sync_compat

playback_state_intent:
    mov eax, [rel g_play_intent]
    ret

; ecx=0/1.  A pause request hides the playing projection immediately while the
; backend may still report PLAYING during a fade-out; the query later records
; PAUSED.  A play request is only an intent until a real stream is active.
playback_state_set_intent:
    xor eax, eax
    test ecx, ecx
    setnz al
    mov [rel g_play_intent], eax
    jmp playback_state_sync_compat

; ecx=backend usable.  Loss of the shared backend is terminal for the current
; intent; callers still free any non-zero stream through bass_release_stream.
playback_state_set_backend:
    xor eax, eax
    test ecx, ecx
    setnz al
    mov [rel g_bass_ok], eax
    test eax, eax
    jnz playback_state_sync_compat
    mov dword [rel g_play_intent], PLAYBACK_INTENT_STOP
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_UNAVAILABLE
    jmp playback_state_sync_compat

; ecx=BASS stream handle, zero when released.  A new stream exists but is
; stopped until ChannelPlay succeeds.  Releasing it cannot manufacture a
; playing projection and deliberately preserves command intent for track
; replacement; terminal callers clear intent before releasing.
playback_state_set_stream:
    mov [rel g_bass_stream], ecx
    test ecx, ecx
    jz .released
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_STOPPED
    jmp playback_state_sync_compat
.released:
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_UNAVAILABLE
    jmp playback_state_sync_compat

; Called only after BASS_ChannelPlay succeeded.  It validates the other two
; facts and records the one successful start transition used by history.
playback_state_mark_playing:
    cmp dword [rel g_bass_ok], 0
    je .failed
    cmp dword [rel g_bass_stream], 0
    je .failed
    mov dword [rel g_play_intent], PLAYBACK_INTENT_PLAY
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_PLAYING
    call playback_state_sync_compat
    mov eax, 1
    ret
.failed:
    mov dword [rel g_play_intent], PLAYBACK_INTENT_STOP
    cmp dword [rel g_bass_stream], 0
    je .no_stream
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_STOPPED
    jmp .clear
.no_stream:
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_UNAVAILABLE
.clear:
    call playback_state_sync_compat
    xor eax, eax
    ret

; Translate BASS_ChannelIsActive without collapsing failure, pause, stall and
; asynchronous stop into the compatibility boolean.  A terminal STOPPED result
; clears intent; UNKNOWN keeps intent only so Timer can retry reconciliation.
playback_state_reconcile:
    sub rsp, 0x28
    call playback_state_sync_compat
    cmp dword [rel g_bass_ok], 0
    je .unavailable
    cmp dword [rel g_bass_stream], 0
    je .no_stream
    mov rax, [rel g_pBASS_ChannelIsActive]
    test rax, rax
    jz .unknown
    mov ecx, [rel g_bass_stream]
    call rax
    test eax, eax
    jz .stopped
    cmp eax, 1
    je .playing
    cmp eax, 2
    je .stalled
    cmp eax, 3
    je .paused
    jmp .unknown

.playing:
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_PLAYING
    jmp .finish
.stalled:
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_STALLED
    jmp .finish
.paused:
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_PAUSED
    jmp .finish
.stopped:
    mov dword [rel g_play_intent], PLAYBACK_INTENT_STOP
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_STOPPED
    jmp .finish
.unknown:
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_UNKNOWN
    jmp .finish
.no_stream:
    mov dword [rel g_play_intent], PLAYBACK_INTENT_STOP
.unavailable:
    mov dword [rel g_play_intent], PLAYBACK_INTENT_STOP
    mov dword [rel g_bass_active_state], PLAYBACK_ACTIVE_UNAVAILABLE
.finish:
    call playback_state_sync_compat
    mov eax, [rel g_bass_active_state]
    add rsp, 0x28
    ret

; Timer scheduling uses this instead of guessing from g_playing.  UNKNOWN,
; STALLED and an intent-backed PAUSED state need a later reconcile; they never
; expose a false playing projection.
playback_state_needs_reconcile:
    call playback_state_sync_compat
    cmp dword [rel g_play_intent], PLAYBACK_INTENT_PLAY
    jne .no
    cmp dword [rel g_bass_ok], 0
    je .no
    cmp dword [rel g_bass_stream], 0
    je .no
    cmp dword [rel g_bass_active_state], PLAYBACK_ACTIVE_PLAYING
    je .no
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

; Transaction restore path for  .  ecx=intent, edx=active,
; r8d=stream.  BASS itself is untouched while rolling back memory state.
playback_state_restore:
    mov [rel g_play_intent], ecx
    mov [rel g_bass_active_state], edx
    mov [rel g_bass_stream], r8d
    jmp playback_state_sync_compat
