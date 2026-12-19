#!/usr/bin/env python3
"""F-21 isolation checks for the single window-timer scheduler.

These checks combine source ownership assertions with a small nominal-time
model.  The model counts callbacks and dispatched work only; it is not a CPU,
power, or wall-clock measurement.
"""

from dataclasses import dataclass, replace
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parent.parent


def read_source(relative):
    return (ROOT / relative).read_text(encoding="utf-8")


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def static_checks():
    main = read_source("src/mediaplayer.asm")
    fade = read_source("src/audiofade.inc")

    require(main.count("call [__imp_SetTimer]") == 1,
            "SetTimer must have exactly one call site")
    require("__imp_SetTimer" not in fade,
            "audiofade must request scheduling through the owner")
    require("__imp_KillTimer" not in fade,
            "audiofade must not own a timer")
    require("fade_start_timer:" not in fade and "fade_kill_timer:" not in fade,
            "legacy fade timer helpers remain")

    set_pos = main.index("call [__imp_SetTimer]")
    sync_pos = main.index("timer_sync:")
    shutdown_pos = main.index("timer_shutdown:")
    tick_pos = main.index("on_timer_tick:")
    require(sync_pos < set_pos < shutdown_pos < tick_pos,
            "SetTimer call is outside the owner functions")

    kill_text = main
    while "__imp_KillTimer" in kill_text:
        kill_text = kill_text.split("__imp_KillTimer", 1)[1]
    require(main.count("call [__imp_KillTimer]") == 3,
            "unexpected extra timer creator/destroyer")
    require(main.index("timer_sync:") < set_pos < main.index("timer_shutdown:"),
            "SetTimer ownership moved")
    all_kill_positions = []
    cursor = 0
    marker = "call [__imp_KillTimer]"
    while True:
        pos = main.find(marker, cursor)
        if pos < 0:
            break
        all_kill_positions.append(pos)
        cursor = pos + len(marker)
    require(all(sync_pos < pos < tick_pos for pos in all_kill_positions),
            "KillTimer call is outside timer_sync/timer_shutdown")

    wnd_timer = main[main.index(".timer:"):main.index(".settingchange:", main.index(".timer:"))]
    require("cmp r14d, 1" in wnd_timer and "call on_timer_tick" in wnd_timer,
            "WM_TIMER does not dispatch through the single ID")
    require("on_fade_timer" not in wnd_timer and "mov edx, 2" not in wnd_timer,
            "legacy fade timer dispatch remains")

    destroy = main[main.index(".destroy:"):main.index(".ret:", main.index(".destroy:"))]
    require("call timer_shutdown" in destroy and "__imp_KillTimer" not in destroy,
            "window destruction does not use the owner shutdown")
    ret = main[main.index(".ret:", main.index(".destroy:")):]
    require(ret.startswith(".ret:\n    ;") and "call timer_sync" in ret[:350],
            "message boundary does not recompute scheduling")
    require("mov rbx, rax" in ret[:350] and "mov rax, rbx" in ret[:350],
            "message scheduling overwrites the WndProc return value")

    desired = main[main.index("timer_desired_interval:"):main.index("timer_sync:")]
    for value, purpose in ((20, "fade"), (200, "work"), (1000, "desktop lyrics")):
        require(f"mov eax, {value}" in desired,
                f"missing {purpose} interval {value}")
    require("g_timer_shutdown" in desired and "g_hwnd" in desired,
            "shutdown/window guard missing")
    require("call timer_smtc_pending" in desired,
            "SMTC state is not event-driven from state mismatch")

    owner = main[main.index("timer_smtc_pending:"):main.index("on_timer:",
                                                     main.index("timer_smtc_pending:"))]
    owner_code = "\n".join(line.split(";", 1)[0] for line in owner.splitlines())
    for reg in ("rbx", "rbp", "rsi", "rdi", "r12", "r13", "r14", "r15"):
        require(re.search(rf"\b{reg}\b", owner_code) is None,
                f"scheduler clobbers Win64 nonvolatile register {reg}")
    require("sub rsp, 0x38" in main[main.index("timer_sync:"):main.index("timer_shutdown:")],
            "timer_sync misses the Win64 shadow-space/alignment allocation")

    body = main[main.index("on_timer:"):main.index("invalidate_window:", main.index("on_timer:"))]
    require(body.index("call timer_smtc_pending") < body.index("call smtc_tick"),
            "SMTC is called without a pending-state guard")
    require(fade.count("call timer_sync") >= 5,
            "fade state transitions do not wake the owner")
    entry = main[main.index("call smtc_init"):main.index(".message_loop:")]
    require("call timer_sync" in entry and "__imp_SetTimer" not in entry,
            "Entry still installs an unconditional timer")


@dataclass(frozen=True)
class State:
    shutdown: bool = False
    has_window: bool = True
    fade_active: bool = False
    playing: bool = False
    queue_dirty: bool = False
    smtc_pending: bool = False
    desktop_enabled: bool = False
    desktop_window: bool = False


def desired(state):
    # Mirrors the branch conditions in timer_desired_interval, in priority order.
    if state.shutdown or not state.has_window:
        return 0
    if state.fade_active:
        return 20
    if state.playing or state.queue_dirty or state.smtc_pending:
        return 200
    if state.desktop_enabled and state.desktop_window:
        return 1000
    return 0


@dataclass
class Result:
    callbacks: int = 0
    regular: int = 0
    fade: int = 0
    progress: int = 0
    queue_saves: int = 0
    smtc_updates: int = 0


def simulate(initial, duration_ms, fade_steps=0):
    """Advance nominal timer deadlines after each SetTimer/KillTimer decision."""
    state = initial
    interval = desired(state)
    elapsed = 0
    now = 0
    remaining_fade = fade_steps
    result = Result()
    while interval and now + interval <= duration_ms:
        now += interval
        result.callbacks += 1
        elapsed += interval

        if state.fade_active:
            result.fade += 1
            remaining_fade -= 1
            if remaining_fade <= 0:
                state = replace(state, fade_active=False)

        if elapsed >= 200:
            elapsed = 0
            result.regular += 1
            if state.playing:
                result.progress += 1
            if state.queue_dirty:
                # The source counts five regular callbacks, then clears on success.
                if result.regular % 5 == 0:
                    result.queue_saves += 1
                    state = replace(state, queue_dirty=False)
            if state.smtc_pending:
                result.smtc_updates += 1
                state = replace(state, smtc_pending=False)

        next_interval = desired(state)
        if next_interval != interval:
            if next_interval == 0:
                elapsed = 0
            interval = next_interval
    return result


def policy_checks():
    cases = {
        "idle_60s": (State(), 60_000, 0, (0, 0, 0, 0, 0, 0)),
        "paused_60s": (State(), 60_000, 0, (0, 0, 0, 0, 0, 0)),
        "playing_60s": (State(playing=True), 60_000, 0, (300, 300, 0, 300, 0, 0)),
        "fade_1s_playing": (State(playing=True, fade_active=True), 1_000, 50,
                            (50, 5, 50, 5, 0, 0)),
        "queue_only_60s": (State(queue_dirty=True), 60_000, 0, (5, 5, 0, 0, 1, 0)),
        "smtc_change_60s": (State(smtc_pending=True), 60_000, 0, (1, 1, 0, 0, 0, 1)),
        "desktop_paused_60s": (State(desktop_enabled=True, desktop_window=True),
                               60_000, 0, (60, 60, 0, 0, 0, 0)),
    }
    results = {}
    for name, (state, duration, fade_steps, expected) in cases.items():
        got = simulate(state, duration, fade_steps)
        actual = (got.callbacks, got.regular, got.fade, got.progress,
                  got.queue_saves, got.smtc_updates)
        require(actual == expected, f"{name}: {actual} != {expected}")
        results[name] = got
    return results


def baseline_budget(ms, fade=False, progress=False):
    """Fixed 200 ms main timer plus an optional concurrent 20 ms fade timer."""
    main = ms // 200
    fade_cb = (ms // 20) if fade else 0
    return main + fade_cb, main, fade_cb, (main if progress else 0)


def main():
    static_checks()
    results = policy_checks()
    print("F-21 static ownership: PASS")
    print("F-21 nominal timer model (callbacks, regular, fade, progress, saves, smtc):")
    for name, result in results.items():
        print(f"  {name}: {result.callbacks}, {result.regular}, {result.fade}, "
              f"{result.progress}, {result.queue_saves}, {result.smtc_updates}")
    print("F-21 baseline -> optimized nominal timer callbacks:")
    rows = (
        ("idle 60s", (60_000, False, False), results["idle_60s"].callbacks),
        ("playing 60s", (60_000, False, True), results["playing_60s"].callbacks),
        ("1s fade while playing", (1_000, True, True),
         results["fade_1s_playing"].callbacks),
        ("queue-only 60s", (60_000, False, False), results["queue_only_60s"].callbacks),
        ("desktop paused 60s", (60_000, False, False),
         results["desktop_paused_60s"].callbacks),
    )
    for name, args, optimized in rows:
        baseline = baseline_budget(*args)[0]
        print(f"  {name}: {baseline} -> {optimized}")
    print("Nominal tick counts only; this is not a CPU or power measurement.")


if __name__ == "__main__":
    main()
