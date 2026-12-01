# How EfzExtendedPractice works

A tour of what the mod does inside the game, for curious users and modders.
Symbols are named as they appear in the source, with the file that owns them.
Raw memory offsets stay in the code, next to the constants that use them.

## The short version

The mod is a 32-bit DLL that EFZ Mod Manager loads into the game process.
At startup it identifies the exact game build (vanilla Memorial efz.exe or one
of the EfzRevival wrapper generations), then installs a small set of hooks:
one on the place where the game reads player input, one on the frame loop,
one on the final draw call, and a handful of byte patches that are tracked so
they can be undone. Everything else - the training menu, frame data, macros -
is ordinary C++ code running off those hooks. While an online
session is live, every feature that could desync the match is switched off.

## Repository map

| Path | What lives there |
| --- | --- |
| `src/dllmain.cpp` | Entry point: `DllMain`, `DelayedInitialization` |
| `src/core/` | Memory access (`memory.cpp`), logging (`logger.cpp`), global state (`globals.cpp`), key codes |
| `src/game/` | Training features: auto-actions, macros, savestates, frame data, dummy control, character quirks |
| `src/game/mission/` | Experimental mission/tutorial engine, data model, rendering, tutorial sessions; compiled out by default |
| `src/gui/` | ImGui menu, overlay rendering, frame bar, custom menu |
| `src/gui/custom_menu/` | The hand-drawn Revival-look menu (fonts, layout, screens) |
| `src/input/` | Input hooks, input buffer control, motion patterns, frame stepping |
| `src/runtime/` | Hook registry, patch ledger, practice-mode isolation runtime |
| `src/utils/` | Config, OST playback, netplay detection, update check, controllers, misc |
| `include/` | Headers mirroring the above; `include/compat/` holds cross-mod ABI |
| `tests/` | Plain C++ policy tests run under CTest |
| `assets/` | Shipped data: fonts, control icons, movedata tables, mission packs |
| `3rdparty/` | Bundled MinHook, Detours, Dear ImGui, nlohmann/json |
| `tools/` | `build-task.ps1`, the build wrapper used by the VS Code tasks |

## Startup

`DllMain` (`src/dllmain.cpp`) installs the crash handler and spawns
`DelayedInitialization` on its own thread. At process exit the detach path
only sets flags, because it runs under the loader lock and the other threads
are already gone; an explicit `FreeLibrary` also runs a best-effort teardown.
`DelayedInitialization` sets up logging and config, initializes MinHook,
installs the feature hooks in stages, and restores the Final Memory and
timer-freeze patch baselines.

Some of the staging exists for a reason you can't see from the code:

- The OST track observer installs early so the selector can identify music
  started by the game. It records logical track numbers without changing
  volume, playback arguments or fade state.
- Startup force-restores the Final Memory bypass and the timer freezes, because
  a previous injected session may have left them patched. The runtime decides
  afterwards whether to reapply them for local Practice.
- The XP build links the static CRT, where `DisableThreadLibraryCalls` is
  disallowed, so thread notifications simply stay on.
- Explicit `FreeLibrary` is not a real shutdown API. One would have to quiesce
  and join every worker first.

`src/utils/crash_handler.cpp` writes the report from a helper thread with its
own stack, so a stack overflow can still be reported. The minidump comes first,
before any symbol lookup that could stall. A helper thread can't start while
the faulting thread holds the loader lock, so in that case the report is written
inline after a short wait. A watchdog guarantees the process exits even if the
reporter stalls, and the default after reporting is to terminate rather than
chain to Windows Error Reporting, which avoids ghost processes. The vectored
handler also sees first-chance faults that safe-memory probes catch on purpose,
so it never latches the "handling a crash" flag. `EFZ_TM_CRASH_DETAILED_DUMP=1`
opts into heavier dump flags.

Hooks and patches that depend on the game's memory layout check the build
first, and not every hook is gated the same way.
`GetQualifiedMemorialImage` (`src/runtime/native_game_profile.cpp`) admits
the executable only on an exact PE-identity and hash match, and guards the
byte patches, framestep and the collision layout. The OST track observer checks
the playback entry bytes instead. `src/utils/network.cpp` detects which EfzRevival version (1.02e through
1.02j, including the two 1.02j build profiles in
`include/utils/efz_revival_profile.h`) is hosting the process. Per-version
addresses come from the accessors in `src/game/efzrevival_addrs.cpp`.

Version detection has its own traps. A Vanilla or Other result isn't final,
because `EfzRevival.dll` can load after this mod. The window title isn't enough
for 1.02j either: that build moved code, globals, vtable slots and Practice
fields, so its addresses are used only on an exact PE profile match. The two
1.02j packages are separate compilations that share one version and Practice
ABI. Accessors return 0 for an unsupported version so callers can skip the
feature, and they never guess: a wrong fast path can overlap unrelated code in
the split 1.02f builds.

The 1.02j build identity (`EfzRevival102jBuild`, `include/utils/efz_revival_profile.h`) sits below `EfzRevivalVersion` instead of
adding two version values, so persisted savestates identify both packages as J.

`GetQualifiedMemorialImage` gives the same answer for the life of the process. Native callbacks don't ask
again; they work from the context they captured when their hook was bound.

- The debug console is created by its own thread (`DeferredConsoleThreadProc`, `src/dllmain.cpp`), which waits up to 30 seconds
  for the EFZ window and then one more second. EFZ acquires its foreground-only input devices once, at window creation, so the
  console must not take focus before then.
- At process termination the detach path stops right after setting its flags. The other threads are gone by then and may have
  died holding a mutex, so nothing that takes a lock may run.
- The best-effort teardown on an explicit `FreeLibrary` stops buffer freezing before it restores P2 control.

Three more details of the crash handler: the report request handed to the helper thread is a static object, because the faulting thread may have no stack left to hold one, and the "handling a crash" flag admits a single request. The vectored handler leaves stack overflows to the top-level filter, since it runs on the faulting stack while the filter reports from a stack of its own. First-chance reports skip any fault raised while such a report is being written, and stop after three per process.

## How the game is modified

Two mechanisms, both reversible:

- **Function hooks.** MinHook detours on native game functions, managed by
  `PracticeHooks::Registry` (`src/runtime/hook_registry.cpp`) with preimage
  verification, admission control, and retirement receipts. A hook is only
  physically removed with a qualified receipt, which nothing issues yet. Until
  then a retired hook stays attached with admission closed. Its entry jumps
  directly to the original trampoline while existing callbacks may finish,
  and `MH_Uninitialize` drops it at unload.
- **Byte patches.** `PatchLedger` (`src/runtime/patch_ledger.cpp`) records
  the code bytes of the patches routed through it, with page protection
  handled and an owner on each patch. The Final Memory HP bypass
  (`src/game/final_memory_patch.cpp`) and the timer freezes
  (`src/game/timer_freeze_patch.cpp`) work this way; both are applied only
  inside practice contexts and restored afterward.

`MinHookUtils` (`include/utils/minhook_utils.h`) has two halves. The bool wrappers (`CreateHook`, `EnableHook`, `DisableHook`,
`RemoveHook`) never produce safe-continuation or chain-drain receipts. Physical retirement belongs to the lifecycle continuation,
which is why `DisableOwnedTargets` and `ReclaimDrainedTargets` take a `RetirementProof`.

Detours of the engine's `__thiscall` functions are declared `__fastcall` with an unused second parameter standing in for EDX, which gives the same register layout as the trampoline. `HookedPollPlayerInputState` in `src/input/input_hook.cpp` is one example.

### Native forwarding during netplay

Each MinHook entry goes through an indirect jump inside the training DLL.
Closing admission changes its destination to the original trampoline before
any C++ callback runs. The jump preserves the native stack, registers and
flags. The entry remains inside the DLL image so other mods can validate and
chain it.

This matters for throws: EFZ's native contact routine leaves part of its
contact table uninitialized, then reads it when placing effects. A C++ wrapper
can change those stack values even when it only forwards the original call.
Different effect positions can change particle bounce timing and shared RNG
consumption. The mod preserves the native call path instead of changing the
game's collision table or RNG.

Startup holds all entries on their native route until the initial netplay
state is resolved. Gameplay callbacks open only for an offline Practice
battle. Replay, VS and Arcade retain the native gameplay route. The title,
loading and OST track observer callbacks are explicit offline exceptions.
Leaving a Practice battle closes gameplay routing before
the next screen runs.

Netplay suspension overrides every entry, including those frontend
exceptions; reopening an individual feature cannot override it. Volume and
fade processing always belong to the game and Revival.

### Why the hook registry is so cautious

- A peer MinHook, such as the netplay battle log, shares the D3D9 EndScene entry
  and can restore the original bytes underneath our JMP. `Registry::Enable`
  re-installs when it finds exactly the bytes it originally hooked over. A
  foreign image layered over our live JMP is never rewritten; only admission
  reopens.
- Outstanding-call counts can't prove a native entry is unreachable or that
  foreign hook chains have drained, which is why a retirement proof is tied to
  one registry epoch and has to be issued outside every retiring callback.
- Callback depth uses only the fixed TEB TLS slots, because expansion indices
  aren't safe to read from a callback. A host can exhaust those slots before the
  mod loads. In that case callbacks are still admitted and retirement stays
  blocked, even if slots free up later.
- Every registry-owned object is allocated before the physical hook is created,
  and callback state exists before the ledger touches a byte, so a failure can't
  leave a live hook pointing at nothing.
- Inline instruction sites, such as the title-case JMP, sit in the same registry
  but go through their bound `PatchLedger`, never MinHook, including during
  cleanup.

The ledger follows the same ordering rule: a site is recorded and its page
references reserved before any protection or byte changes, so a failed
acquisition is still restorable. It coordinates our writers but doesn't stop
native execution, so callers must patch from a point that is already safe.
Destroying a ledger neither restores bytes nor releases pins. The native ledger
is a heap-owned singleton, which avoids lazy-init races under the XP build's
`/Zc:threadSafeInit-` and lets its records survive loader-lock teardown.

`SafeWriteMemory` (`src/core/memory.cpp`) skips `VirtualProtect` when a range is
already writable, because a protect/restore pair on a live data page races other
writers' restores and can leave the page executable.

- Each detour has a statically allocated `CallbackTicket`, which the lifecycle owner binds before the hook is
  enabled. A callback reads the ticket's state before it counts itself in, and only a provider's
  unreachability receipt covers that gap.
- `ReleaseRetiredSlot` clears a hook's call-site metadata (target, original pointer, created flag) only once
  the registry no longer lists that target. A requested group retirement, or the removal of another target
  in the same group, is not a reason to clear it.

- The callback depth slot is allocated once, when the registry is constructed and before any hook exists
  (`InitializeDepthTracking`, `src/runtime/hook_registry.cpp`). A second caller spins until that allocation finishes, and
  callback entry itself never waits on it.
- Registering the same hook again never rewrites an `original` slot that a live call could be reading. A missing slot is
  recovered only while the hook is still created-disabled, with admission closed and no callback outstanding; otherwise the
  call reports Pending. A callback ticket is likewise bound only before the first enable, so callbacks that already run never
  see their ticket change.
- `EFZ_TM_InstallFrontendV1` (`src/runtime/practice_frontend_install.cpp`) runs on the game's own thread. If enabling its sites
  fails partway, it closes admission and issues the retirement proof for them itself. That proof is valid because none of the
  new callbacks can have run while that thread was busy installing them.
- When it makes a patch page writable (`PatchLedger::MakeWritable`), the ledger accepts a page that a peer has left
  executable-writable instead of treating the changed protection as a failure. The callers have already verified the patch
  bytes at that point.

- The registry behind `MinHookUtils` (`OwnedHooks`, `src/utils/minhook_utils.cpp`) is a heap object that is never destroyed, because callbacks and foreign hook chains can still owe it execution at any point in the life of the process.
- A detour has one slot for its original. `CreateHook` refuses a detour that is already registered for a different target, so a second target can't replace that slot before the first one is reclaimed.

### Timer freezes

Infinite-timer features no-op one instruction of the engine's own tick instead
of writing a value every frame (`TimerFreeze`,
`src/game/timer_freeze_patch.cpp`). Every other side effect of that tick (curse
aura, freeze pulses, meter pin, HUD gauges) keeps running from unmodified code,
and restoring the bytes resumes the countdown.

- Akiko's curse timer and Mizuka's Final Memory timer turn a subtract-one into a
  subtract-zero. Each site is followed by an explicit compare that rewrites the
  unchanged value, so the substitution doesn't disturb flags.
- Akiko's time-slow ends from a hidden odometer cell, not from the three digits
  on screen. Freezing the ones digit means the higher digits never carry, so the
  wind-down never arms while the freeze pulses keep running.
- Writing Mizuka's timer directly doesn't work: writing 0 while her Final Memory
  runs sends it to -1 so it never ends, and a positive value with no Final Memory
  running never decrements.
- The sites live in character-specific handlers, so a patch is inert unless that
  character is in the match. Because the patch is code-level, the live request is
  P1 OR P2; per-side state only lets each menu clear its own toggle.
- Patch gates read the raw screen byte as well as the phase, because the debounced
  phase still reads Match just after a battle exit.

The Final Memory patch accepts only the exact expected instruction bytes from the
qualified image and changes only the immediate. It never adopts bytes that merely
look already bypassed, since those could belong to something else.

### Practice session leases and cleanup gates

- `Practice::WorkDomain` (`include/runtime/practice_session.h`) publishes one immutable mod context per
  Practice session, and a `WorkLease` keeps that context valid for a reader. A lease protects the context
  only; it is not an execution guard for a callback or a trampoline.
- `TryEnter` takes no allocation and no mutex, so it is safe on the active callback path. The domain has to
  outlive every caller, including callers whose acquisition was rejected.
- The domain's two atomics, the admission generation and the reader count, stay sequentially consistent.
  With anything weaker, retirement can miss a reader of the previous open generation. The reader count
  saturates instead of wrapping, because a wrapped zero would tell retirement that nobody is reading.
- `BattleGateBinding::beforeCleanup` (`include/runtime/practice_battle_gates.h`) runs under that gate's own
  execution guard, even after ordinary admission has closed. Only an `EFZ_TM_READY` result lets the game
  destroy the battle; any other result keeps the old branch.
- The title-case adapter (`FrontendCaseBinding`, `include/runtime/practice_frontend_case.h`) is an inline
  site, not a function hook. Its binding is published before the JMP is written and is retained until the
  native entry is unreachable and its callbacks have drained. `PrepareFrontendBoundaries` only allocates and
  binds; nothing is physically written without the provider's exclusion.

`TimerFreeze::ForceRestore` and `ForceRestoreFinalMemoryHPBypass` restore every owned site whatever is
currently requested, including during suspend, disable and shutdown. The requests themselves are kept, so the
next sync can reapply them.

The Final Memory sites compare HP at `[this+0x108]` against 3333, and the bypass raises that immediate to
10000. The sites are applied as a group (`include/game/final_memory_patch_owner.h`): if a later member fails,
on an allocation failure as well as a backend failure, the earlier members are rolled back, and a native
restoration that itself fails stays recorded in the ledger.

`ApplyFinalMemoryHPBypass` and `TimerFreeze::SyncForCurrentMode` evaluate their gates while holding their module's mutex. An
apply or sync that loses the lock to `ForceRestore` therefore sees the boundary that restore published, and doesn't patch again
behind it.

## Practice-only hook bodies

Hooks stay installed for the whole process, because they can't always be removed safely, but their gameplay bodies only run in a live Practice battle. `PracticeBattleHooksOpen` (`include/game/game_state.h`) is the shared check: it is open only while the polling flag is set and no netplay state is published, and it shuts at battle exit and before netplay starts. Everywhere else a hook calls the original and does nothing else. The battle update hook checks `IsPracticeContext` directly so it can still run the exit cleanup on the battle's last frame. The OST track observer also runs in offline menus; during netplay its entry gate forwards directly to native playback.

The battle update and battle hotkey hooks treat their byte signatures as advisory.
Under EfzRevival those prologues are already JMP-patched, so live bytes never match
retail and a hard signature gate would silently disable the hooks. MinHook's create
call is the real gate, and only an unreadable target is refused.

"Is it safe to do this now?" has more than one answer, and the code keeps them apart:

- `IsTrainingMenuContext` reads the raw screen byte rather than the debounced game
  phase. The phase query lags by up to three calls and isn't side-effect free, so
  polling it from the hotkey thread would disturb the frame monitor's hysteresis.
- Fighter liveness can't be a pointer test alone. The P1 object slot stays allocated
  from character-select confirm until battle cleanup zeroes it, so
  `ShouldFeaturesBeActive` reads true well outside a fight.
- World-scoped restores (CPU and AI flags, fighter fields, the Practice controller)
  may write only under `IsPracticeWorldLive`. Once the fighters are gone, the next
  owner of those objects re-initialises them itself.
- `GetCompletedBattleUpdateBatch` brackets the exact game-thread update, so a monitor
  tick can't observe half of one update.

On a battle's last frame the hook unwinds the menu and framestep pause while the
Practice controller still exists, and restores the Final Memory and timer patches
at once, because the frame monitor would only get to them after its phase debounce.

Hotkey routing keeps EFZ's own dispatcher running everywhere outside a Practice
battle. Inside one, it passes through except while the mod's UI is up, for the Esc
that closed it, and while Esc is the menu key or a Tutorial or Runner owns it.

`PracticeBattleHooksOpen` reads atomics only, so every hook can call it on every invocation.

While a mission demonstration plays, `HookedBattleHotkeys` swallows the hotkey pass and Esc cancels the demonstration. That Esc
also arms the Esc guard, so it doesn't reach EFZ once the demonstration has ended.

## The game-thread queue

Engine and Revival calls and code-patch writes must happen on the game thread.
`GameThread::Post` (`include/game/game_thread_queue.h`) runs a command inline
when it is already there, and otherwise queues it, coalesced by command and
argument. `HookedBattleUpdate` drains the queue at the start of each Practice
battle update. Leaving the battle calls `GameThread::Clear`, which empties the
queue and refuses new work until the next Practice battle, because queued work
belongs to that battle's fighters. The netplay branch of the hook returns
before the drain, so the queue is never reached online.

`Post` returns false outside Practice, when the battle hooks are missing, when the queue is full, and after a
`Clear` until the next `Drain`. A `Clear` that arrives while a batch is being drained stops that batch at its
next item.

`Drain` reads the Practice gate while holding the queue lock. A boundary publishes its state before it calls `Clear`, so a
`Drain` that loses the lock to `Clear` finds the gate shut and leaves admission closed.

## Lifecycle ownership

Each subsystem owns its phases and its cleanup. A queued action, an accepted
input and an action consumed by EFZ are distinct events. Timers measure
progress within a phase; generation and lease tokens identify the work that
may complete or release it.

`TriggerDelayState` (`include/game/auto_action.h`) separates waiting to
dispatch from waiting for a motion, normal input or staged recipe. It keeps
one consumer generation at a time. A failed consumer releases that generation
before retrying the same selected option. Choosing an option and consuming
game RNG remain in their original call paths.

Macro playback has separate priming and finish phases. Priming waits for the
first poll before draining the remaining input slices. Finishing waits for
the final poll and clear tick, neutralizes input, then guards the handoff.
Airtech attempts likewise distinguish neutral input, publication, held input
and release; their counters advance on engine ticks rather than monitor calls.

Mission recording separates command acknowledgement, neutral polls, input
leases and stopping at a macro boundary. Demonstrations distinguish input
playback, settling final contacts and holding the terminal frame before
restoring the baseline. A tutorial restore result remains pending until the
tutorial acknowledges it; closing or resetting the session retires the
handoff. These phases live in `include/game/mission/mission_engine_state.h`.

UI and render state are owned by `GuiLifecycle`
(`include/gui/lifecycle_state.h`). Binding capture waits for the opening key
to be released. Menu confirmation is a page of an open menu. The fallback
worker claims startup before launching its thread, and a late readiness
notification cannot undo a stop request. Missing game frames and an unavailable
render backend are separate fallback reasons. The shared reset gate preserves
pending reset work across backend unbinding.

Hotkey and controller polling share a worker lifecycle: stopped, starting,
running and stopping. A stop closes input admission while retaining the worker
claim until cleanup finishes. Allocation or thread-creation failure releases
the claim for retry. Controller polling can restart after the old worker has
released its device resources.

Practice worker faults remain terminal when a later stop request arrives.
Frame-step completion, savestate side reconciliation and tutorial preview
refresh each retain their own phases. Input leases, borrowed pointers, patch
ownership and queued cleanup requests can overlap; they remain independent
of these phases so partial cleanup cannot discard a remaining obligation.
Native game-state values, exported layouts and saved configuration formats
keep their existing representation.

## The input pipeline

`src/input/input_hook.cpp` detours the game's character-input, poll, and
entity-update functions. On top of that raw access sit three injection
paths:

- **Immediate writes.** `ImmediateInput`
  (`src/input/immediate_input.cpp`) writes direction/button bytes straight
  into the player struct for same-frame effects (jumps, one-shot inputs),
  with strict ownership rules: a write lease is held for the whole
  transaction, delayed values are never delivered by an out-of-date
  worker, and everything is refused while netplay owns the fighters.
- **Buffer freezes.** `src/input/input_freeze.cpp` builds a motion pattern
  from numpad notation (QCF, DP, dashes, ...) and
  `StartBufferFreezeWorker` (`src/input/input_buffer.cpp`) rewrites the
  game's real 180-entry input ring each tick until the move comes out.
  This is what makes buffered specials and dash timing engine-accurate.
- **Motion transactions.** A producer/consumer pair in `input_hook.cpp`
  that queues a notation, feeds it through the buffer on consecutive
  frames, and confirms execution by move ID - the path auto-actions and
  Final Memory commands use.

Frame stepping (`src/input/framestep.cpp`) pauses the engine through the
gamespeed byte and steps it a visual frame (or a subframe) at a time.

Per-player arrays in the input code (`s_slot`, `g_freezeSession`, `g_lastInjectedMask` and the rest) are indexed 1 for P1 and 2 for P2, with slot 0 unused. The engine's own poll takes 0 for P1 and 1 for P2, so `HookedPollPlayerInputState` adds one to its argument.

### Who owns an input

Every injected input has one owner at a time, and most of the input code exists
to keep it that way:

- Admission to a lane (immediate registers, motion queue, buffer freeze, poll
  override) fails rather than caching input behind another producer. A cached
  value would fire later, out of context, after the other owner let go.
- A failed admission leaves the competing owner alone. Macro playback and normal
  pulses validate and acquire before clearing any lane, so the check that finds
  another owner can't destroy that owner's input.
- Requests carry generation numbers. A cancel or cleanup only acts if its
  generation is still the active one, so delayed cleanup from an old request can't
  retire a successor.
- Two failures are kept apart. Busy means another owner holds the lane right now,
  and a delayed trigger retries without rerolling its row. Invalid means the
  request can never work, and the trigger retires.
- Lock order is controller mutex, then motion queue mutex, and netplay publication
  takes the same controller mutex. The motion-transaction mutex is recursive
  because `HookedPoll` re-enters it from inside the original
  `processCharacterInput` on the same thread.
- A control-role change on either side cancels authored commands before the flag
  becomes visible, because P1 is the dummy after Switch Players.
- A lost AI-flag restore can strand a fighter in human control, so a pending
  restore is stored and retried. It is discarded outside Practice rather than
  replayed, since netplay may own controller setup by then.

Netplay is a hard boundary for all of this. Before online ownership is published,
a synchronous drain (`DrainAutoActionNormalPulsesForOwnershipBoundary`) scrubs both
fighters' lanes; after it, bookkeeping is retired without touching memory. Detached
writers re-check after waking, because a worker can be asleep when netplay publishes
and even a neutral write from it would be unauthorized input.

- While a trigger normal owns the immediate registers (player +392..397) through EFZ's later character
  consumer, immediate and stance writers pause (`IsAutoActionNormalPulseOwningImmediateRegisters`).
- `TryAcquireImmediateInputWriteLease` serializes `ImmediateInput` against the AI transport, scoped motions
  and netplay publication. A writer that doesn't get the lease retries later without touching memory.
- `DrainAutoActionNormalPulsesForOwnershipBoundary` covers the motion transactions as well as both normal
  lanes, and its caller holds the offline-to-netplay barrier. It returns false only when cleanup of the same
  world is still unproven after its bounded retry.

A few more rules from the same code:

- The controller mutex comes first for every other lock too. `CancelAutoActionMotionTransactionIfGeneration` takes it before the per-player transaction mutex and compares the generation under both. `ImmediateInput::Start` takes it before its own lifecycle mutex, the order netplay publication uses, and re-checks the Practice context under both so nothing starts in the hand-off gap.
- `HookedProcessCharacterInput` holds the controller mutex for its whole pass. That serializes EFZ's producer with controller changes, raw writers, motion transactions and netplay publication. A pass that had to wait behind netplay publication re-checks after acquiring the mutex and goes straight to the original, bypassing every mod writer.
- `SetAIControlFlag` (`src/input/input_motion.cpp`) writes under the same mutex, because motion producers make either side human and restore it under that mutex, and a role write must not land between the two.
- `TryAcquireImmediateInputWriteLease` uses `try_lock` on the controller mutex and checks online mode again once it holds it, so no raw register write can cross from an offline pre-check into online play. A busy mutex refuses the lease.
- `CleanupMotionTxnLocked` releases ownership before it publishes the terminal outcome, because a caller that sees Accepted may resubmit immediately. When cleanup can't be proven, the transaction stays in `CleanupPending` rather than Idle; the matching hooks retry it and suppress the consumer until it succeeds.
- While the P1 startup neutral gate is up it beats every other producer: the hook writes neutral into P1's immediate registers before and after the native processor and does nothing else for that pass.
- `RemoveInputHook` force-releases the normal-pulse writer leases once all three detours are really gone, because no consumer detour is left to finish a pulse. While retirement is still pending it keeps the target addresses, originals and consumer state.

### How EFZ's own input path is used

- EFZ splits input into a producer and a consumer. `processCharacterInput` polls and
  recognizes commands, and the command is spent later inside `updateEntityState`
  through the character's vtable slot. A press handed to the poll isn't yet a move,
  so outcomes are published as Accepted only after the consumer starts it.
- `updateEntityState` returns before the consumer while a fighter's block or hit stop
  or either side's super flash runs, so a visit during a freeze isn't a consumer
  attempt, and a press has to wait for a real consumer tick.
- Trigger normals don't use the detached `ImmediateInput` timer. AI fighters keep
  their AI flag (which keeps their block direction) and get a raw pulse after AI
  generation; human and tutorial fighters use the native poll. Both hold the press
  through the matching consumer, then hold release-neutral through the next pass.
- EFZ's input history records directions plus button rising edges, not the held mask,
  so a held button disappears after its first poll. Synthesized history therefore
  derives from the captured held latch.
- Writing the buttons alone doesn't neutralize a normal. EFZ also keeps a held latch
  per button, specials consume the motion token while button edges remain, and leaving
  those edges set turns a rejected special into 5C. Cleanup clears the whole handoff.
  The motion token is 16 bits, so a one-byte write leaves a live high byte behind.
- A normal is credited only when the exact expected tier starts, because a surviving AI
  command token can start a special at the same consumer. A dash also needs the
  detector's double-tap token, or a restored AI's own dash would be credited to a delayed
  wake or RG transaction. A 22C is accepted only by the real IC actions.
- Command detectors look back different distances, some through 135 of the 180 history
  samples. Motion transactions therefore claim the whole ring, so a detected token can be
  attributed to this request and old commands can't fire again after cleanup.
- Normals out of Recoil Guard go by the live PAT row, not a move ID. RG is two rows under
  one move ID: an uncancellable first row, then the window with the cancel bit set.
  Across the retail `.pat` files move 168 is 20 + 20 frames (Sayuri 20 + 20 + 1 + 1) and
  169/170 are 22 + 20, with cancel tier 10.
- With side switching, EFZ can poll P1's physical binding for the P2 character. The
  fighter being processed decides who a poll belongs to, and the poll's own argument is
  only a fallback. Character select polls with no fighter context at all.
- The poll route uses explicit Win32 TLS, because implicit thread-local storage isn't
  allocated for `LoadLibrary`'d DLLs on XP.

- The consumer is slot 4 of the character's vtable.
- EFZ's input-history head is the slot the game writes next. A motion transaction places the pattern's prefix
  immediately behind the head, and the final sample of the pattern is supplied by EFZ's own poll at the head
  (`PlanRingPlacement`, `include/input/auto_action_motion_policy.h`; `include/input/motion_pattern.h`).
- Whether a ground normal can start out of Recoil Guard comes from the PAT row's cancel bit plus a rank
  comparison, not from a list of move IDs (`RecoilGuardCancelEligible`,
  `include/input/normal_input_policy.h`). The cast-wide rank anchors are 200/201/203 for neutral A/B/C and
  204/205/206 for down A/B/C. Where no cast-wide anchor exists (6X, 4X, 1X, 3X, and D or S), only the cancel
  bit is checked.
- Only a `processCharacterInput` pass for the target character may acknowledge a phase of a normal pulse
  (`PulseState`).
- The poll hook publishes each player's physical input mask and its poll serial as one 32-bit atomic word
  (`include/input/physical_poll_sample_policy.h`), so a reader never sees a mask paired with another poll's
  serial.

- The consumer call inside `updateEntityState` runs before the later per-character updates that can replace the move, which is why `HookedUpdateEntityState` judges a normal exactly there.
- A motion transaction's human pass (`TryRunMotionTransactionProducer`) puts the AI flag back immediately, before `updateEntityState` and collision run, and leaves the motion token and direction in place until the consumer. While the transaction waits for that consumer, later producer passes run with the real AI flag, so Practice keeps its block direction; afterwards the token captured from the human pass is written back and buttons and command state are held neutral.
- Air normals are admitted from the live PAT row as well, not from a list of move IDs (`CurrentPatAllowsAirNormal`). Moves 207, 208 and 209 are the A, B and C anchors a destination is ranked against.
- `IsActionable()` rejects all of Recoil Guard, cancel window included, because the move ID stays 168, 169 or 170 through both rows. `CurrentPatAllowsGroundCancelFromRecoilGuard` therefore reads the live row, and it does so for RG only.
- The TLS slot for the poll route is allocated once when the DLL loads and never freed.

### Immediate writes and buffer freezes

- Only motion queues and buffer freezes write the circular buffer directly. Writing
  normals or jumps there can misalign it and drop presses.
- The hook applies the desired mask before and after the original processor, because the
  original can overwrite the registers mid-frame and a short press would be lost.
- `ImmediateInput` inserts a neutral frame when changing or re-asserting a mask, so the
  engine sees a clean edge.
- The frozen index points one before the end of the pattern, so the terminating button
  stays resident for the game's recognizer.
- Starting a freeze waits for the worker's acknowledgement, because callers check the active
  flag immediately. A refused worker rolls back the pattern and the index lock.
- Ending a freeze neutralizes only the written region and a small tail, and only the owner's
  buffer. A full clear causes a frame hitch, and clearing both players erases the other
  side's inputs.
- The buffer is 180 bytes, not 0x180. A 0x180 length overruns adjacent fields, including the
  index.
- Dash patterns are written to the buffer in full at once, because frame-by-frame injection
  gets contaminated by neutral writes.
- Motion patterns are built in canonical forward/back and flipped once for facing in one
  place. Supplying already-flipped directions would flip them twice.

- The `GAME_INPUT_*` mask (`include/input/input_core.h`) is the game's own buffer byte encoding.
  `WritePlayerInputImmediate` translates it into the per-axis and per-button register values.
- `FreezeBufferWithPattern` takes bytes that are already encoded and writes them from buffer index 0.
- `g_bufferFreezeControlMutex` serializes lease ownership, freeze publication and stop/reset. The owner joins
  the worker, and a stale generation can neither write nor clean up a newer session.
- `QueueP2AutoActionPatternTransaction` is told which facing its encoded pattern represents
  (`patternFacingRight`), so the pattern can be mirrored after a cross-up.

- `WritePlayerInputImmediateAt` (`src/input/input_core.cpp`) writes the six register bytes (horizontal, vertical, A, B, C, D) as one raw copy under SEH. Fighter data is already writable, and the write must not change page protections.
- `ImmediateInput` accepts a timed or held mask only while its worker is running inside a Practice battle, because only a live worker can retire that mask. The submit path never restarts the worker, so nothing re-arms after the Practice boundary.
- In held mode the worker writes the mask again on every tick, because the game may clear the registers each frame.
- The worker takes a per-player write lease before each write and skips that player when it is refused. A trigger normal holds the same lease across its whole press and release, so a hook-owned AI normal survives until EFZ's character consumer runs later in the frame.
- `ImmediateInput::CancelWork` closes admission only when a Practice world is bound. `BindPracticeWorld` is the only thing that reopens it, so closing without a bound world would leave immediate input shut for good.
- `HookedProcessCharacterInput` never injects for a player whose buffer freeze is active. The original processor has to read the frozen buffer as it stands.
- The legacy queue and the manual override reach the hook in one of two modes. Buffered mode skips the original processor and writes both the immediate registers and the buffer; a forced bypass is always buffered. Immediate-only mode keeps the original processor and wraps it with the register writes described above.
- `StartBufferFreezeWorker` creates its thread suspended, publishes the owner and the active flag, and only then resumes it, because the worker checks ownership as soon as it runs.
- `StopBufferFreezing` advances the freeze generation before anything else, so a detached predecessor that wakes up later skips both its writes and its cleanup.
- `RetireBufferFreezeWorld` joins the workers while holding the freeze control mutex. That can't deadlock, because a scoped worker lets go of that mutex and of native memory before it drops its work lease.

### Frame stepping

On the vanilla and Revival-engine backends, a pause is gamespeed 0 plus the shared visual
NOPs. Writing gamespeed decides the toggle, so a refused write leaves the state untouched.
Steps run only inside the battle update, so without that hook a request is dropped rather
than left waiting. 1.02j toggles inline in its dispatcher, past the `TogglePause` hook, so
suppressing it takes more than hooking the toggle. Restoring game memory can bring back stale
pause metadata, so restore-side cleanup captures its input before the restore write.

`Framestep::OwnsPauseState` is true only while the mod's own framestep logic holds the pause, not while it
merely observes Revival's native pause flag. `Framestep::HoldsEnginePause` applies to the vanilla and
Revival-engine backends only: it means gamespeed 0 plus the shared visual NOPs, with Practice +0xB4 clear.

- `ClearActiveFramestepState` stops writing game memory once the Practice context is gone, but it still releases the code bytes it holds, because those are process-wide.
- `SnapshotPauseStateForMenu` records whether the game was paused before the menu opened. The menu publishes its visibility before it applies its own pause, so on the Revival backends the snapshot leaves out a pause the menu owns: that one is not the state to restore.
- Because 1.02j toggles inline, the mod filters Revival's pause and step keys in `ShouldSuppressRevivalHotkey`. It does so when the native framestep is configured off, and also for as long as the mod itself holds an engine pause, whatever the setting.
- On the engine backends the paused flag belongs to the game thread. `UpdateOverlayStatus` mirrors the live pause into it only on the Revival native-step backend; anywhere else a write from the status path could be stale and undo a cancel made at the Practice boundary.

## Auto-actions and macros

Auto-actions (`src/game/auto_action.cpp`) arm on triggers - after block,
after hitstun, on wakeup, after airtech, on RG - and fire an action through
the motion-transaction path, a macro slot, or an immediate jump. Delay
states and scoped input reservations keep two features from fighting over
the same player. The IC/FIC follow-up watcher
(`src/game/auto_action_charge.cpp`) is a small state machine that watches a
source attack land and then submits the 22C charge motion in the exact
window the engine accepts.

Macros (`src/game/macro_controller.cpp`) record both the raw button state
and the game's input buffer at 64 Hz. Playback
(`PrepareNextStreamTick` / `PublishPreparedStreamFrame`) republishes the
buffer one consumed frame at a time, so replays are frame-step aware and
facing-aware (directions flip with the character).

### Submitting an action

Submitting an auto-action doesn't mean it happened. Queueing only reserves a generation,
and EFZ's command consumer decides later, so a trigger holds its exact chosen option until
that generation reports accepted, failed or cancelled.

- A pending trigger is released early if the fighter is interrupted. Its own attack or dash
  state is expected, but hitstun, a throw, a launch, a freeze or fresh blockstun are not, and
  holding through them would fire a stale action on the next actionable frame. The check
  covers only clear "was hit" states, because After Airtech and On Wakeup legitimately span
  tech recovery.
- Existing delays are validated before the trigger monitor runs, and the monitor runs last. A
  delay ending on the tick a hit starts would otherwise queue a normal that fires much later.
- A submitted normal the engine never consumes can't hold a trigger forever. The wait is capped
  at 60 visual frames, longer than the slowest legitimate wait (the 42-frame RG state, or
  falling after an airtech), and it counts matching fighter passes rather than time.
- Auto-actions run once per internal tick from the input hook, and the frame monitor skips its
  copy. Because this is inside EFZ's input hook it never waits on a lock: if the state mutex is
  busy, that tick is skipped.
- Motion transactions make an AI-flagged fighter human for exactly one producer pass. That's why
  specials, supers, Final Memory and dashes use them on both sides: EFZ's AI branch never scans
  the input ring, so a legacy queued dash never comes out on a swapped P1 dummy.
- Cancelling has an order: retire the scoped motion, cancel the normal transaction, then restore
  controller flags. The restore helper defers while a normal is active, so the opposite order can
  strand P2 in human control.
- Dropping a delay's bookkeeping isn't enough. Without retiring its queued pulse, the pulse stays
  live and untracked and still presses later.
- Wake and macro state is indexed by player, because the dummy can be P1 after a swap. The forced-neutral
  release for a waking P1 sits at function level in `MonitorAutoActionsImpl`: inside the P1 trigger gate,
  which stops running after a swap, it would leave `g_manualInputOverride[1]` set on the fighter the
  player just took over.
- Random Pool picks at arm time. Bits and delays for a move the current character lacks stay
  stored, but that move is never rolled. New recipes append to the pool so saved bits never shift;
  indices 0 to 82 are a shipped positional format.

- `autoActionPlayer` is write-only outside the tutorial wake lease, because the target side is resolved again every tick
  (`ResolveAutoActionTargetPlayer`). The value 3 (Both) is never produced.
- The 32-bit pool masks in `DisplayData` (`afterBlockActionPoolMask` and its four siblings) are the old format, a bitmask over the
  old grouped menu motion indices 0 to 23. They are kept only to import older runtime state into the 128-bit pools.

- `SubmitAutoActionMotionTransaction` snapshots the fighter and its controller state at admission. The
  native-poll handoff is restored before collision runs, and Accepted is published only after that fighter's
  consumer starts the move.
- `DropPrearmWorkAtPracticeBoundary` clears mod state only. It returns false when the state lock is busy, and
  the boundary caller retries.

- `g_autoActionStateMutex` (`src/game/auto_action.cpp`) serializes the tick producer, the legacy frame producer and the cancel and reset
  entry points. It is recursive because the tick entry calls the public processing helpers, which take it again.
- `ApplyAutoAction` never sets the AI flag itself. Motion and pattern transactions make the target human for one producer pass, and a normal
  reads the live flag to choose between the native poll (`NativePoll`) and the write after AI generation (`AiPostWrite`).
- A pending normal is cancelled only while its pulse still reports Pending (`CancelPendingNormalPulseIfAny`), so a normal the engine has
  already accepted is never disturbed.
- Final Memory has no motion fallback. If another owner holds the lane, the trigger reports Busy and retries. An unknown command, a failed
  gate or an unavailable world reports Invalid and ends that trigger instance.
- The action-to-button mapping in `ApplyAutoAction` is an explicit `switch`, because the action ID ranges overlap and range arithmetic
  would pick the wrong button.
- Character IDs are cached once per Match phase and dropped when the match is left or the triggers are cleared
  (`InvalidateCachedCharacterIDs`).

#### Random Pool bit layout

Pool indices 0 to 82 come in groups of four strengths (A, B, C, D), decoded by `MapConcretePoolIndexToOption`:

| Index | Action |
| --- | --- |
| 0-19 | normals: 5, 2, j., 6, 4 |
| 20-43 | 236, 623, 214, 421, 412, 22 |
| 44-75 | 41236, 2141236, 236236, 214214, 641236, 463214, 4123641236, 6321463214 |
| 76 | Final Memory |
| 77-79 | jump, three variants |
| 80, 81, 82 | backdash, forward dash, block |

The older 24-bit pool mask has one bit per motion and no strength. When the 128-bit mask is empty, `TriggerPoolConfigForType` expands each
set bit to that motion's group at the trigger's own strength:

| Legacy bit | Motion | First pool index |
| --- | --- | --- |
| 0 | 5A-D | 0 |
| 1 | 2A-D | 4 |
| 2 | jA-D | 8 |
| 3 | 236A-D | 20 |
| 4 | 623A-D | 24 |
| 5 | 214A-D | 28 |
| 6 | 421A-D | 32 |
| 7 | 41236A-D | 44 |
| 8 | 2141236A-D | 48 |
| 9 | 236236A-D | 52 |
| 10 | 214214A-D | 56 |
| 11 | 641236A-D | 60 |
| 12 | 463214A-D | 64 |
| 13 | 412A-D | 36 |
| 14 | 22A-D | 40 |
| 15 | 4123641236A-D | 68 |
| 16 | 6321463214A-D | 72 |
| 22 | 6A-D | 12 |
| 23 | 4A-D | 16 |

Bits 17 to 21 are the single actions: jump (77 plus the variant), backdash (80), forward dash (81), block (82) and Final Memory (76).

`ConcretePoolIndexForLegacyMotion` (`src/gui/custom_menu/screens_defs.cpp`) maps a motion-and-strength choice onto these indices, `FormatActionPoolGroup` names a block from any of its bits, and the recipes appended later start at 83.

### Instant Charge and Flicker Instant Charge

IC and FIC both submit the engine's own 22C. The only difference is the evidence required: IC waits
for a connection, and FIC requires no connection unless the source is a catalogued fixed-window move
(`AutoActionChargePolicy`, `include/game/auto_action_charge_policy.h`).

- The watcher is passive when armed. It reserves a lane beside the primary input and can't submit
  22C until that exact primary generation is accepted and the source's gate is proven.
- The mod mirrors the engine's IC gate, including a detail that's easy to break: red RF accepts every
  action phase above 1, while only the light-blue branch excludes the counter phase. Applying that
  exclusion to both would reject a red IC the game accepts.
- The gate reads the action phase rather than a contact flag, because authored FIC scripts can set it
  without any collision.
- A missing contact hook fails closed. Projectiles have no parent-action data, so any same-owner entity
  contact can disqualify FIC, and uncatalogued sources stay conservative so FIC can't silently turn into
  a hit-confirm IC.
- Once the exact 22C is accepted, a later contact from a lingering projectile can't cancel it: EFZ
  consumes 22C in the character update, before that battle update's collision resolvers run.
- A follow-up belongs to one action instance. A rewind or a move change means a reset or transition
  happened, and a buffered 22C must not leak into a later action. Kano's random-magic supers are the
  catalogued exception, because they loop animation records six times before the FIC flag appears.
- A failing follow-up never demotes a frame-one wake reversal. The primary stays authoritative.

- `TickAutoActionChargeFollowups` runs once per internal battle update from the tick-integrated auto-action
  path. It is bounded and never sleeps.
- Contact evidence depends on the mode: IC needs the direct contact hook, FIC needs both the direct and the
  entity contact hook (`ContactEvidenceSufficient`).
- Kano's random-magic supers (moves 306 to 308) loop animation records 16 to 18 six times before records 20
  to 23 set the FIC flag. The step from record 18 back to 16 is part of one source action, not a new action
  with the same ID (`IsVerifiedKanoRandomMagicLoop`).

- Admitting the primary move and reserving its IC/FIC lane happen under one hold of `g_p2ControlMutex`, the publication barrier shared by
  every mod-owned input producer. No other input writer can slip in after the move is queued and before its lane is reserved.
- Lock order in `src/game/auto_action_charge.cpp` is `g_p2ControlMutex`, then the watcher's own `g_mutex`. Cancelling a motion transaction
  takes the controller barrier, so it never runs under `g_mutex`: `RetireSlotLocked` returns the pending 22C generation and the caller
  cancels it after dropping the lock. That generation is only ever the 22C, never the primary transaction.

### On Wakeup

Wake timing is per character. Each rising state lasts a fixed number of visual frames, and specials
buffer on the last rising ticks, so the reversal comes out on the first possible frame.

- The wake option is picked as soon as groundtech starts, independent of pre-arm and the Pre-buffer
  Wakeup toggle. Both wake paths use the same pick, so the buffered action can't diverge from the armed
  one.
- Wake macros time themselves backward from the first attack button in the recording, so the press lands
  in the buffer window before actionable. Ticks count only in the final rising state, because that's what
  the character table measures.
- A populated 0-frame macro row owns the whole wakeup. With Pre-buffer Wakeup on, it starts during the
  rising state; with it off, the normal On Wakeup trigger plays it on the first actionable frame. Its row's
  ordinary move never becomes a second producer. A delayed row can't pre-buffer at all.
- While a wake macro waits to start, the dummy is held neutral so AI inputs such as Down can't cause
  accidental transitions like crouching.
- Restoring AI control after a wake macro keeps the buffer and motion token, so a pre-buffered DP can still
  be recognized. The mod then watches for the buffered move and clears the leftover token, and it never does
  an unattributed whole-buffer clear.
- Pre-arm expiry uses engine ticks, so a pause, framestep or hitch during rising can't cancel a reversal.

- `s_wakeupTimings` (`src/game/auto_action.cpp`) lists how long each character stays in the rising state, move 96, in drawn frames. Multiply
  by 3 for logic steps. The per-player counters count logic steps spent in move 96, and a wake special is buffered on the last rising step
  before the fighter is actionable.
- The idle early-out in `MonitorAutoActionsImpl` (nothing pending, both move IDs unchanged) is never taken while P2 is in groundtech,
  because wake macro timing counts ticks there.
- The wake hold for an ordinary normal is issued on the tick the fighter leaves move 96. On both the P1 and the P2 path that check sits
  outside the `moveID == 96` block, because inside it the 96-to-0 transition can never be seen.
- A wake macro is the complete action. Its row's move doesn't reserve an IC/FIC lane ahead of playback either.
- The end of a wake macro clears the shared command token and the input ring, so `TryBeginWakeMacroCleanup` reserves that lane for the
  cleanup's whole lifetime. If another producer is active, the cleanup stays armed and retries on a later tick. If the reservation is lost
  partway, it stops without touching input and re-arms the completion signal so admission can be retried.

### On RG and dashes

On RG schedules the action for the end of that stance's stun. With a 0-frame delay, a special or Final Memory
is pre-armed at RG entry so its motion exists on the first actionable frame. Control isn't restored on RG exit,
because the buffered input must stay until the special begins; the Counter RG fast restore returns only the
control flags, so the buffered special survives.

Dash follow-ups fire on the first frame the dash move ID appears, judged from the move ID rather than the input
queue. There's no grounded 66X posture in the air, so air dashes deliver the matching j.X with a neutral direction.
Control is restored when the fighter leaves the whole dash state, not when the dash starts, so the follow-up isn't
cut off. A forward dash's follow-up setting belongs to Forward Dash only; reusing it for Backdash would inject a
normal nobody chose. Kaori's forward dash start often lasts one frame, so she is sampled every frame.

The P2 controller snapshot is tied to the battle objects it came from, so a failed restore stays pending until it
is verified or the world is proven replaced. Restoring a value into a replacement battle object is worse than
discarding a stale one.

- At delay expiry an On RG trigger decides from the outcome of its pre-armed generation, not from whether the queue admitted it. Failed or
  Cancelled gets one normal dispatch. Pending or Accepted must not be injected a second time.
- A dash follow-up counts as started once the move ID is 200 or higher, except in a dash state: Kaori's 250 is a dash start despite being
  above 200. Start and recovery IDs both count as dashing (`ProcessAutoControlRestore`).
- `RestoreP2ControlState` is the full restore for the legacy P2 owner and includes the whole-buffer cleanup that macro playback expects.
  Scoped transactions clean up at the native consumer and never depend on it. It defers while a normal pulse is active: dash follow-ups go
  through the already-human native route, and restoring AI or clearing the input registers at +392..397 before the pulse's neutral pass
  would cut the normal off. The restore monitor stays armed and retries afterward.

### Macro format and playback

The text format is `EFZMACRO 1` followed by space-separated tokens, one per 64 Hz tick: a numpad digit plus buttons
(`5`, `6A`, `2AB`, with `N` for neutral), an optional `xN` repeat (`5Ax50`), and an optional `{k: v1 v2 ...}` group
listing the k raw buffer writes of that tick. Without a group, playback writes the tick mask once. Directions are
stored P1-facing. A repeat count is capped on import, so pasted text can't exhaust memory.

- One 64 Hz tick spans three 192 Hz subframes, and each can show one distinct raw state. A tick with more than three
  raw writes can't be reproduced without losing motion samples, so it's rejected rather than played lossily.
- The serialized mask owns its whole tick. Monitor passes don't reliably interleave with EFZ's three polls, so letting
  a raw sample replace it would make something like {A, B, neutral} depend on scheduling.
- A pause is detected by phase, the Practice pause flag, or gamespeed 0, any one of them, because patch-based pauses and
  emergency freezes set only one. While frozen, recording and playback advance only on buffer movement or a step.
- The recorder takes directions from the buffer and buttons from both the buffer and the immediate registers, and
  synthesizes an entry on ticks where the engine wrote nothing, so playback reproduces per-tick cadence.
- Replay ends in a fixed order: the final byte stays until a poll consumes it, a neutral tick reaches the input history,
  a short guard window lets a detected command commit to a move ID, the motion token is neutralized, and only then does
  control return to the AI. KO and round transitions can stall the ring, so these waits are bounded.
- Side swaps are refused during record and playback, because the P2 poll override would drive the human's new side and
  stale CPU flags would be restored at the end.
- Recording behind a pause surface suspends the timeline and buffer cursor, then rebases the cursor on release, so menu
  input can't become clip input.

- Admitting a playback is not a gameplay subframe. Only the first third of tick zero's raw writes go in
  before the first poll (`WritesForSubframe`); they are never collapsed into one, even while a mission
  transition has the world frozen.
- `ToggleRecord` cycles Idle, PreRecord, Recording and back to Idle.
- `PlaySerializedForPlayer` never touches the eight user slots. With `exclusiveInput`, the caller has to gate
  its own frontend so that only an explicit cancel command is accepted.

- A token with buttons and no digit (`A`, `BC`) means a neutral direction. Older mission data uses that form.
- On a tick where the engine wrote nothing to the buffer, the recorder takes the immediate registers over the latest buffer
  value when they differ from the span being recorded. Stale buffer buttons would otherwise absorb a neutral delay.
- `MacroController::Tick` takes the shared controller mutex, so netplay publication can't interleave with a macro tick.
- `s_recordMutex` covers record ticks on the monitor thread against stop requests from the input thread, and a finalizing flag
  keeps the sealed stream stable while a recording closes.
- `AcquireP2MacroControlOwnership` refuses while any other owner holds a P2 lane, rather than cancelling that owner. It
  publishes a recording or playback state only once it owns the P2 controller and every lane, and it reads the lanes again
  afterwards to verify that asynchronous cancellations really finished. If that check fails, it restores P2 control only when
  this call acquired the flag, so it neither leaks a new flag nor releases an older owner's controller.
- P1 playback checks its own lanes and never touches P2's Practice-dummy state.
- Stopping while idle resets only the macro's own flags and banner. It isn't an ownership claim, so it never clears another
  producer's lane.
- `CancelPracticeWork` closes macro work only when a Practice world is bound, because only `BindPracticeWorld` reopens it.
- With a bound world, the controller remembers the fighter object it was admitted for and retires exactly that object. It
  never falls back to whichever player ran last.

- Exclusive playback owns both the poll and the immediate registers. The input hook zeroes its record of the last `ImmediateInput` mask for that player, so a stale desired value can never replace the macro byte.

## Frame data

`src/game/frame_monitor.cpp` runs the analysis loop at the game's internal
tick rate (192 steps per second, three per visual frame): pointer caches,
phase transitions, RG analysis, continuous recovery, and the paginated
stats overlay. Frame advantage
(`src/game/frame_advantage.cpp`) compares when the attacker recovers
against when the defender becomes actionable and publishes the +/- numbers
and block-gap strings the overlay shows; `GetCurrentInternalFrame` returns
the engine tick those numbers are measured in. Other subsystems keep their
own clocks, such as `frameCounter` in the monitor loop.

### How frame advantage is measured

- Timing uses an engine-tick clock advanced from the battle update, not wall time. It stops with the engine during a
  pause, framestep or hitch, so those never inflate a result.
- The result is defender-free tick minus attacker-actionable tick, so positive favours the attacker. It shows `.33` and
  `.66` fractions because three ticks make one visual frame.
- Superflash ticks are subtracted from gap and advantage, because a flash stops the other side's scripts. Fire, electric
  and frozen stun stop neither side, so they aren't subtracted, and a real game-speed freeze runs no ticks.
- A hit counts as connecting when the defender enters blockstun, hitstun, launch or a thrown state, with a fallback for
  transitions that fit no category: the defender going non-actionable just after the attack edge.
- IC superflash can look like a connect, so detection is off during IC moves. It checks move IDs rather than the game-speed
  freeze, because that read can return a stale zero on some Revival versions.
- If the attacker recommits before the defender is free, the earlier recovery is thrown away, so a string reports the
  advantage of its last move.
- A landing reads as actionable, but the defender isn't free until it ends. Air-blocked strings resolve when the landing finishes,
  into anything but a new stun (`FrameAdvantagePolicy::DefenderFreeEdge`).
- A result is held back 30 visual frames when the defender recovered through a tech, a fall or a landing, and shown at once
  otherwise. A new contact overrides any earlier display.
- Teleports and position resets cancel the exchange in progress, since the artificial state change would produce a
  meaningless number.

`OnEngineTick` is declared in `include/game/auto_action.h` and defined in `src/game/frame_advantage.cpp`. It
is called from P1's `processCharacterInput` once per engine tick, only ever reads game state, and does nothing
outside a Practice battle.

- `OnEngineTick` checks the netplay, feature and Practice-battle gates before it reads any game memory, and drops its tick
  state when one of them is shut.
- Fire, electric and frozen stun are move IDs 81 to 86.
- The stale game-speed read was seen on Revival 1.02e.
- Every new hit clears both sides' "calculated" flags, whichever side attacks. A stale flag would suppress the next result.
- `FormatFrameAdvantage` adds the minus sign itself when the whole-frame part is zero. Integer division drops it there, and
  minus one tick must still read `-0.33`.

### Recoil Guard analysis

The RG overlay shows `[FA1]/FA2` from the attacker's view. FA1 is the advantage when the defender can first cancel the RG into an
attack, FA2 when the defender is fully neutral again.

- The engine never freezes the RG defender. It sets the defender's +0x14C to 60, and that holds the attacker: its moves, scripts,
  physics, timers and projectiles skip every logic step while the opponent's +0x14C is above 0. The counter drops right after
  collision, so the attacker is held for 59 steps (19.66 frames). Air RG sets it again one step later: 60 steps.
- The defender keeps playing its RG move. The first row has no cancel bit: 20 frames standing, 22 crouching or in the air. Then it can
  cancel into normals, specials and supers; walking, dashing, jumping and guarding wait for the move to end 20 frames later. Sayuri's
  standing RG ends 22 frames later. An air RG that lands becomes 169 without restarting its timing.
- `OnEngineTick` records the step the defender is first seen in 168-170 (`GetRecoilGuardEdgeTick`). The attacker is free at the later
  of its own actionable edge and that step plus 59 (air 60). The defender's first cancel is that step plus 60 (crouch and air 66) and
  full neutral 60 or 66 steps later (Sayuri standing 66). Both numbers are the difference in steps, shown in frames.
- The RG window is +0x14E: a back tap after neutral sets it to 60 and RG needs 30 or more, so a tap is valid for 10 frames and the next
  tap counts after 10 more. It only counts down while the opponent has no hit stop.

The Counter RG assist turns on the dummy's autoblock and arms its RG while the human's window is open. The arming field is
per-fighter, so it targets the dummy by side: after a swap the dummy is P1. Leaving Match restores autoblock separately, because
the normal stop test no longer runs there.

- The Counter RG assist latches the human side when it activates.
- If the defender enters fresh blockstun, hitstun or a thrown state that isn't Recoil Guard before it becomes actionable, the
  RG exchange is dropped and the normal frame advantage tracker owns the result.
- When netplay parks the monitor during an assist, only the assist's own bookkeeping is cleared. The saved autoblock value is
  not written back, because the netplay world is never written.

### The monitor loop

The loop paces on an accumulating schedule to avoid drift: it sleeps most of the interval and spins only during Match, and if it
falls several frames behind it realigns instead of running a burst of catch-up frames. The high-resolution timer and raised priority
are held only during active intervals. With no owned Practice world, it reads no game pointers and advances no counters.

Other threads read owned copies of the monitor's data under a short mutex.
The same publication boundary protects complete trigger-option lists, so a
reader cannot pair a new count with old rows. Features follow game mode,
not window focus; focus only gates key monitoring.

On character select the engine toggles the active-player byte as players navigate, while the CPU flags stay authoritative, so the mod
never forces them mid-screen. It re-applies CPU flags on exit. Trigger clearing there waits for stable frames, because the phase can
read as character select falsely mid-match.

Leaving a match closes the menu on the phase edge, before session teardown, because pause ownership has to unwind against the battle
context it froze. Doppel tech and Sayuri's counter poll run outside the moved-ID gate, because they need per-frame windows inside
follow-up states.

Continuous Recovery stands down when the engine's own F4/F5 regen is active. EFZ's regen state is visible as two parameter words kept in
sync across both players: F5 cycles A between 1000 and 2000 and sets B to 3332, and F4 forces B to 9999 and steps A through 0..2000 by 5.
A also encodes the RF gauge: below 1000 is red with RF equal to A, 1000 is full blue, and 1001..2000 is blue with RF = 2000 - A. Detection
needs A actually stepping, because a static B of 9999 is common at max HP. A value the menu wrote itself never steps, so the mod remembers
the A it wrote and treats that exact pair as F4.

RF and IC colour have one owner per player at a time. Engine regen comes first: while it is active neither the RF freeze nor Continuous
Recovery writes RF or colour. A manual RF freeze comes next: Continuous Recovery leaves that player's RF and IC colour alone and can only
stop a freeze it started itself. The colour lock of a manual freeze is re-checked every tick and rewritten when it differs; a freeze started
by Continuous Recovery holds RF only.

- `IsValidGameMode` accepts Practice only. The `restrictToPracticeMode` setting is still read and saved, but it has no effect.
- The mission engine tick runs inside `TickMissionEngineGuarded`, which catches every exception, shows "Mission stopped" and
  unloads the runner. An uncaught C++ exception on the monitor thread would kill the game without even its `what()` text.
- On the phase edge out of Match the loop also clears all auto-action triggers, so delay fields and generations are retired
  before the battle objects disappear.
- Off Match the monitor calls `DropEngineTickState` itself. The battle loop has stopped there, so no gated engine tick will run
  and see the boundary.
- `MonitorAutoJump` is called whether or not auto-jump is enabled: it checks its own setting and cleans up when it has been
  switched off.
- `ForceEngineF5Full` (`src/core/memory.cpp`) fills HP and writes A = 1000 with B = 9999. A = 1000 is what the F5 detection
  looks for, and B = 9999 matches the engine's A == 2000 branch.

### Combo overlay

- After a reset the overlay ignores counters that were already running. A loaded state can hold them up for as long as it likes, so a new
  hit on top ends the wait as well as both sides going idle (`ComboBaseline::Tracker`).
- Joining a combo already in progress rebuilds the starting HP from the current HP plus the combo's damage, because that damage has already
  been taken.
- The session Max survives a state load, because reloading to drill a combo is one session.
- Between hits the resource columns only follow spends. Gains appear on the next hit, since meter and RF gains are hit-locked.

## The frame bar and move data

The frame bar shows two rows of cells near the bottom of the screen, P1 on top and P2 below, with the newest cell on the right. By default
each cell is one frame the game drew. CELL STEP can split each frame into its three logic steps instead.

### Sampling

- `src/gui/framebar.cpp` reads both player structs once per engine tick on the game thread, from `OnEngineTick`. The tick runs at the
  start of P1's input step, so what it reads is the state after the previous logic step, and the contact journal holds exactly that
  step's contacts.
- `HookedBattleUpdate` reads once more after each frame that ran a logic step (`FrameBar::FrameEnd`), so the frame's last step is
  recorded at once and the first tick of the next frame, which would read the same state, is skipped. The newest cell is therefore the
  frame on screen, also while framestepping.
- A cell is three logic steps of the fighters' own time, counted after shared hit stop is left out. Hit stop often lasts a number of
  logic steps that is not a multiple of three; folding by drawn frame would then split one move frame over two cells, and the cells would
  disagree with the move data.
- The reader only reads memory. Leaving Practice drops the bar through `DropEngineTickState`.

### What a cell says

`include/gui/framebar_model.h` holds the rules, free of game access, and `tests/framebar_model_tests.cpp` pins them.

| Kind | Colour | Source |
| --- | --- | --- |
| Free | dark grey | idle, walk or crouch IDs that `IsActionable` accepts |
| Startup, active, recovery | green, red, blue | attack frame data; active only when the engine's collision gate would let the boxes connect, or a projectile of this side can hit |
| Guard stun | yellow | guard IDs, block timers, Recoil Guard |
| Hit stun | orange | hit, launch, element stun and thrown IDs, or hit timers while the ID lags |
| Jump, landing | pink, grey-green | prejump, jumps, double jumps and falling; landing IDs |
| Busy | purple | anything else: dashes, techs, IC, unknown states |

- A cell made of several logic steps takes the most important kind among them: active, then stun, then startup or recovery, then busy,
  then jump or landing, then free.
- A side is frozen on a logic step when its own hit stop (+0x14A) or the opponent's super flash (+0x14C) held it on the previous sample,
  because both counters decrement after collision. A cell whose steps were all frozen is drawn at half brightness.
- Steps where both sides sat in the same hit stop, with no contact and no change of state, are left out. The next cell gets a thin
  white line. EFZ's super flash only freezes the victim, so it is not left out: the activator keeps playing, and a light blue line marks
  where the flash began.
- A cancel is a new command move or a jump starting while an attack was still running. It gets an amber line before its cell.
- Free means a new action could start: `IsActionable` on the ID, without landing states. Falling counts as free in the air, and so does
  the second row of a Recoil Guard, whose frame data carries the cancel bit (hit props `& 0x0008`).

- A throw writes 6 to +0x168 on both fighters, so the value alone doesn't say who is being thrown: only the
  side that is not attacking reads as thrown (`MoveTiming::ReadsAsThrown`).

#### How a logic step is classified

- `ClassifySample` (`src/gui/framebar.cpp`) tests in a fixed order: specific states first, then frame data and timers, which decide attack, block and Recoil Guard before any move ID is consulted.
- EFZ writes the block and hit timers independently of the animation ID, so they are preferred while the ID is mid-transition. The combo timer is not proof of stun: it can linger on an attacker who is already moving.
- For attacks, frame data is the source of truth. `IsAttackMove` only covers startup and recovery frames whose frame block has no active attack properties yet.
- The untech counter (+0x124) is set on hit from the attack data and the combo's damage scaling. The defender can air-tech once it drops below the move's hit-floor.
- `canBlockNow` and `canRGNow` in the tooltip mirror the engine's own block check and its `canPerformRecoilGuard` check against the opponent's current attack (`CanBlockThreatLikeEFZ`, `CanRecoilGuardThreatLikeEFZ`).
- `ReadProjectileActivity` walks a player's projectile ring the way the engine's `processProjectileCollision` does: entity `i` sits at +0x4D0 + 0x98 * `i`, and its frame data comes through the player's table at +0x164. Whether a slot is occupied is counted apart from its boxes, so inert setplay objects still show on the bar.

### Stretches

The bar shows the newest stretch of activity. Walking back from the newest step, it skips idle steps (both fighters free on the ground,
no projectile), then keeps going back until 20 idle frames in a row end the stretch. The bar ends one cell after the last busy one and keeps
the newest 80 cells. After 600 idle frames it clears. The ring holds 2,048 logic steps.

### Numbers

- **Run lengths:** a run of three or more cells of one kind shows its length inside: its logic steps that were not frozen, in frames. Free cells
  between two guard stun cells always show their length, however short: that is a hole in a block string.
- **Frame advantage:** after the newest contact (a trade counts too, read from P1), the first free step of each side, counted in logic steps without super flash steps. The
  number is from the attacker's view and is shown in frames with `.33` / `.66`. If the attacker was already free when its attack
  connected, as with a projectile, a second number in brackets counts from the start of that free run, up to 700 steps back. If only
  ground steps give a different answer, it follows a slash. Until the newest exchange is decided, the previous number stays.
- **Gap:** a side that leaves guard stun, stays free on the ground and goes back into guard stun shows `Gap` and the free frames, when that
  is newer than the last number.
- **Move data:** `MoveTiming::Tracker` (`include/game/move_timing_policy.h`) gives each fighter's last attack as startup / active /
  recovery. Startup counts up to and including the first active step, a command move ID starts a new record, and frozen steps do not count.
  Contact closes the engine's hit gate for the rest of the window, so later box frames still count as active and hit, block and whiff read
  alike. In frames, the three parts are cut at step boundaries (`Model::ToFrames`), so they add up to the move plus its first active frame.

`MoveTiming::Tracker` is fed once per unfrozen tick, plus any frozen tick that has contact. A command ID is
one that is entered by input. A change to any other ID is a phase of the same move and continues its record.

### Drawing

- The bar is drawn in 640x480 coordinates on the background draw list, so with sharp text it lands on the window like the rest of the
  overlay. Layout constants are in `framebar_model.h`.
- DETAIL: Full adds marker lines (white along the top: strike invulnerable, from hidden hurt boxes; yellow along the bottom: this side's
  projectile can hit, dim when one is only out). Compact leaves them out. Bars Only draws the cells alone, without numbers.
- Pointing at a cell shows the raw values of its newest logic step. The tooltip only appears with the menu closed.

## Hit boxes and hurt boxes

SHOW COLLISION OVERLAY controls the whole display while preserving the selected
layers and player filters. Its `collisionDisplayEnabled` setting defaults to on
for existing configurations. When hidden, the renderer skips rebuilding the box
list and reading the game state for it.

The box display (`src/game/collision_display.cpp`) follows the rules in
`include/game/collision_box_policy.h`, which match Revival's and the engine's:

- A character's hit box has a solid outline while its frame flag or attack
  state says it is active, and a dotted one otherwise.
- Hurt boxes are not drawn while a frame flag or the hit-immunity timer is set,
  because the engine will not hit them either.
- A solid box can still fail to connect. The engine's attacker gate also needs a
  clear contact latch and a running attack timer, and Revival's outline ignores
  the latch. `CharacterHitCanConnect` is that gate.
- A projectile's hit box needs its frame flag clear, life left, and the entry
  not destroyed.

Contact events are published from inside the game's collision resolvers, by comparing state before and after the original call, rather than
guessed from a later sample. That makes contact exact to the tick. For projectile contact, the state changes prove that some contact branch
committed but not which, because Guard Point, armor and guard break overlap.

The display replaces Revival's, and its hotkeys are consumed before Revival sees them. If the overlay can't render, Revival's display keeps its
keys, so the player is never left with neither. The Revival hit-box, hurt-box and frame-display toggle hooks themselves are disabled, because they
crash on every Revival version.

Each player's projectile ring has 64 slots and is read once per sample with no writes. A slot that can't be read keeps its prior state rather than
counting as a despawn, and even the ring's cursors can't rule out a spawn and despawn between two samples, so all alive flags are always scanned.

Nagamori's note-trigger rectangles aren't in frame data. The game calls a range-marking routine from per-move and per-projectile code, so the overlay
reproduces those ranges from a table. Her bow's trigger is continuous and sits over the projectile body, so it's drawn faintly with the real boxes
drawn again on top.

`CollisionDisplay::ProbeBattleCameraOffsets` returns the final render camera as the game's signed 32-bit
projection offsets. When it returns false there is no coherent on-screen battle, and callers must not derive
or write world positions.

Nagamori's range marks have a timing detail. The engine marks a range before it advances the tick counter of that frame (entry+0x04 on a
projectile, this+0x0C on the character), and the overlay samples after the update. A trigger frame is therefore accepted at tick 0 or 1:
tick 1 means it just fired, tick 0 is the state before the update or during a pause (`IsDiscreteNagamoriTriggerFrame`,
`IsFreshNagamoriCharacterTriggerTick`).

Her projectile triggers go by pattern (`NagamoriActivationForProjectile`): 0x195 marks 90 x 90 around itself on frame 14 tick 0, 0x1C6
marks 120 x 120 on frame 13 tick 0, the continuous note activators 0x19B and 0x19C mark a range of 30 on every update, and 0x1BF marks
320 x 320 around its owner on frame 25. The ranges her own moves fire are listed beside the code, each with its efz.exe address.

Camera offsets beyond 4096 pixels in either direction are rejected as a stale or wrong-object read, because the battle projection stays
within a few hundred pixels.

The contact resolvers' prologues are compared with the retail bytes only before a hook is created (`src/game/collision_hook.cpp`). Once
hooked, the prologue is the mod's own jump, so a later comparison would always fail.

The dotted outline matches Revival's `0xF0F0F0F0` line stipple: 4 pixels on, 4 off, in 640x480 units (`src/gui/overlay.cpp`).

## Engine facts worth knowing

These apply across the mod, and they're the things most likely to trip up new code.

- **The hit-state latch isn't a result enum.** Direct collision usually writes it, but scripts and entity resolvers write it too, and some FIC scripts
  force the "hit" value on a complete whiff. Grade contact from the resolver hooks, never from a raw value alone.
- **One timer does two jobs.** The same field is remaining freeze on a defender and remaining hit stop on an attacker. While both players have it above
  zero, gameplay timers don't advance. Superflash freeze is a separate counter, set only on the IC or super activator.
- **Frame data blocks are 200 bytes:** 5 hurt boxes, then 4 attack boxes, then attack properties such as damage, block rules, hit-reaction overrides,
  knockback and each side's hit stop.
- **Guard Gauge** depletes per subframe at neutral 0.075, grounded hitstun 0.2 and air hitstun 1.0, and blocked chip damage refills it by base damage / 30.
- **Dash move IDs:** 163 is the forward dash, 164 the backdash, and 165/166 the forward and backward airdash. Kaori's forward dash starts on 250.
- **Thrown states differ by character.** There's a primary window plus outliers, so "is being thrown" checks have to cover all of them.
- **Writing 99 to the motion token** cancels in-flight recognition. The command flags before the input ring toggle when a motion is recognized, and injected
  input has to clear them or stale move ID transitions fire afterwards.
- **Character files don't match character names.** "nagamori" is Mizuka, "mizuka" is the boss UNKNOWN, "mizukaB" is playable UNKNOWN, "nanase" is Rumi,
  "exnanase" is Doppel, "nayuki" is the sleepy variant and "nayukib" the awake one.
- **Per-character value slots are shared.** One engine slot means Ikumi's genocide timer, Akiko's bullet cycle, Mio's stance, Kano's magic, Sayuri's remembered
  move and others, depending on the character, so every access sits behind a character gate.

### Fighter fields

`include/core/constants.h` names the fighter fields the mod reads and keeps their widths and encodings. What the engine does with
the less obvious ones:

- **Air recovery** (`UNTECH_OFFSET`) is the cooldown that gates when a defender can air-tech.
- **Super flash** (`SUPERFLASH_FREEZE_OFFSET`, +0x14C) is set by IC and super scripts to 60, 90 or 120 logic steps. While it runs
  it pauses the flash counter (`PLAYER_SUPERFLASH_COUNTER_OFFSET`). The first logic step of the black background is not part of
  the freeze (`SUPERFLASH_BLACK_BG_OFFSET`).
- **Combo timer** (`PLAYER_COMBO_TIMER_OFFSET`) counts down from 180 frames after each hit. Reaching 0 resets the combo counter.
- **Lockouts** (`PLAYER_FRAME_LOCKOUT_OFFSET` through `PLAYER_STATE_COOLDOWN4_OFFSET`) each decrement while the opponent's hit stop
  is 0. `PLAYER_RG_COOLDOWN_OFFSET` is the 10 frames after a missed RG, and the hit handler checks `PLAYER_SPECIAL_STATE_OFFSET`
  to forbid RG.
- **Attack timer** (`PLAYER_ATTACK_TIMER_OFFSET`) is a countdown on the attacker, decremented once per resolved attack (RG, block,
  hit or throw). It times the engine's "attack ended" state.
- **Counter-hit flag** (`PLAYER_COUNTER_HIT_FLAG_OFFSET`) is set on the attacker when its attack hit a counter-hit eligible
  defender, and cleared at the start of every collision pass.
- **Knockback** (`PLAYER_HIT_XVEL_OFFSET`, `PLAYER_HIT_YVEL_OFFSET`) holds the velocities the most recent hit applied. They are set
  on the defender.
- **Air mobility counters** (`AIR_MOBILITY_COUNTER1_OFFSET`, `AIR_MOBILITY_COUNTER2_OFFSET`) reset on landing and go up with each
  air dash or double jump used. What they mean differs by character, so the mod shows the raw values rather than a universal limit.
- **Dash timer** (`DASH_TIMER_OFFSET`) counts dash frames. The full input cleanup clears it together with the command flags.

- **Facing is a signed byte.** +1 (0x01) faces right and -1 (0xFF) faces left. Call sites read it unsigned, so a check written for 0/1 rejects every ordinary
  left-facing state (`IsKnownFacingByte`, `include/game/mission/tutorial_layout_policy.h`).
- **An empty untech counter doesn't mean "can recover".** EFZ applies further recovery gates after the counter reaches zero, so a goal on `untech`
  (`include/game/mission/tutorial_state_policy.h`) is not a recovery test.

- **World Y is zero on the floor and negative above it.** `TrySetPlayerPosition` (`src/core/memory.cpp`) treats a target Y of
  -0.5 or more as grounded.

- **Blockstun move IDs share a range with movement.** Besides the named guard IDs, standing blockstun runs from 140 to 165, and the same range holds the ground and air dashes, the forward dash recovery and both airtechs. `IsBlockstun` (`src/utils/utilities.cpp`) excludes those by name.

## Practice control, savestates, character tools

- `src/game/practice_patch.cpp` enables P2 in practice mode and drives the
  dummy: auto-block, adaptive guard stance, random block
  (`random_block.cpp`) and random RG (`random_rg.cpp`).
- Savestates ride on EfzRevival's own snapshot system:
  `src/game/savestate_hook.cpp` hooks its save/load entry points and
  carries the mod's own state (side, macros, enforcements) across a
  rollback. Revival's load reports no status (the value it returns is left over
  from its own loop), so every load the hook forwards restores the mod state, counts and shows its
  notification; pause ownership is settled either way. The capture and restore backend in
  `src/game/custom_savestate.cpp` is not reached by the menus or hotkeys.
- Character hotswap (`src/game/character_hotswap.cpp`) reloads the match
  with different characters by driving the game's own character-select
  frontend and bootstrapping practice fighters inside the loading screen.
- Per-character quirks (Ikumi blood, Misuzu feathers, Doppel tech,
  Sayuri's remembered move, Neyuki jams, ...) live in
  `src/game/character_settings.cpp` and a few dedicated files, re-applied
  every tick by `TickCharacterEnforcements` so the game's own resets
  cannot undo them.
- Auto-airtech (`src/game/auto_airtech.cpp`) and auto-jump
  (`src/game/auto_jump.cpp`) work by input injection; no code bytes are patched.

### Dummy control

- Random RG and Always RG arm the dummy side, resolved through `SwitchPlayers`, so they follow a control swap. Revival's own Random RG flips a coin the same way.
- Random Block owns the auto-block flag for its whole enabled lifetime, or the native F7 watcher would mistake a coin-flip OFF for the user pressing F7. On disable
  it restores the authored window, never the last coin flip, and it never turns OFF mid-guard.
- Only the two custom auto-block modes override the flag; None and All leave native F7 authoritative.
- Adaptive stance chooses crouch against a grounded attacker and stand against an airborne one, with `GuardOverrides` for grounded overheads and low-hitting air moves.
  The engine re-derives stance from the dummy's neutral input each frame, so writes can repeat, and blockstun and the blocking move ID are preserved so a stance change
  can't cut guard.
- Writing P2's CPU or AI flag on one peer of an online match desyncs it, so control-flag code runs only in offline Practice. After a Revival side switch P2 can be the
  local human side, so nothing may force it back to AI.
- Auto-jump presents one visual frame of neutral after landing, so the engine sees a new UP press.
- Auto-airtech excludes air guard, because it fired spuriously while air-blocking.

- Always RG writes 0x3C (60) to the dummy's RG arm byte, player +334 in decimal (0x14E), on every tick of a
  Practice match. Random RG flips a coin each Practice frame and writes 0x3C (armed) or 0.

- Each auto-airtech attempt forces neutral for 3 logic steps, about one drawn frame, and then holds the direction and button for 6, about
  two (`kPreNeutralFrames` and `kInjectHoldFramesInitial` in `src/game/auto_airtech.cpp`).
- Auto-jump writes through the untimed `ImmediateInput` set path. Timed presses belong to other producers, so
  `IsAutoActionActiveForPlayer` (`src/game/auto_jump.cpp`) reads a running timed press as someone else's input.

- The practice monitor in `practice_patch.cpp` keeps P2's AI flag in line with the CPU flag, during Match only. The CPU flag
  itself belongs to UI actions and `SwitchPlayers`, and the monitor never toggles it.
- Native F7 has no hook. `MonitorDummyAutoBlock` reads the game's auto-block flag (+4936 in the game state) once per second
  and takes a change as the player pressing F7.
- Random Block's safety checks read the dummy's move ID, and the dummy is P1 after a control swap. The auto-block flag is one
  game-state field with no side. A coin-flip OFF is deferred while the dummy is guarding, in blockstun or otherwise not
  actionable.

### Savestates and Revival integration

- Loading a Revival state runs Revival's own unfreeze toggle, so a load has to clear the mod's framestep pause.
- 1.02j inlines save and load inside its hotkey dispatcher, so tracking brackets that call rather than adding a second hook at the same address.
- The hotkey gate never gates the Practice object netplay is about to delete. It blocks manual save and load during a mission run, because the runner owns Revival's single
  Practice checkpoint.
- The evaluator detour keeps EDX and returns the full EAX: 1.02j's MinGW body reads EDX and consumes a pointer-sized result, while older builds use `__thiscall` and read AL.

- The savestate hooks install lazily, from the game thread, once a Practice battle exists. A failed install
  is retried at most every 5 seconds (`SavestateHook::EnsureInstalled`).

- On 1.02h and 1.02i, `EFZ_RVA_PracticeTick` is the per-frame Practice update loop, which receives the Practice controller in ECX. The
  helper pair at 0x74F40 / 0x74FF0 is unreliable for capturing the controller on match entry.
- `EFZ_RVA_PracticeControllerPtr` returns 0 on every version. The globals at those RVAs are Revival's session pointers, the ones
  InGameNetplay uses, and not Practice objects.

#### What the capture backend restores

`src/game/custom_savestate.cpp` is not reached by the menus or hotkeys, but its restore rules say what a raw state image can carry:

- Pointer rehydration runs on every restore. Skipping it would corrupt stage, effect and bullet pointers. Rumi's exception is per field,
  in `RefreshRestoreTargetPlayerStatePointers`: her stance toggle swaps the animation table and the collision/move table pointers, so a
  restore within the same session keeps the captured pair and a restore from disk refreshes them from the live fighter.
- The sound ID tables keep the live bytes. DirectSound buffer IDs are integer handles handed out in session order, so the
  `VirtualQuery` pointer heuristic can't rebuild them.
- Each of the 64 entity slots caches its animation-table pointer at slot+8, and all of those are refreshed explicitly.
- Render surfaces are captured for diagnostics and never written back. Revival doesn't restore them either: sprites are re-derived from
  logic state, and a stale bitmap bleeds through.

- Revival's load initialisation restores the battle's gamespeed byte (+1400) before it runs that unfreeze toggle. Clearing the
  framestep pause at the start of a tracked load covers both the 1.02j inline path and Revival's own load key.
- 1.02j still has callable save and load bodies, which explicit commands use; only its hotkey dispatcher inlines them. The
  bracket is `BeginInlinePracticeHotkey` / `EndInlinePracticeHotkey`.
- That dispatcher reaches its save and load branches only on the battle screen, while the byte at +1084 of the title screen
  object (screen table entry 0) is 2 or 3 and the battle's exit state (+45) is not 2 (`InlineSaveLoadBranchReachable`). It runs
  its save branch before its load branch, so the bracket finishes a tracked save first.

### Switching players

A side switch (`src/utils/switch_players.cpp`) is the same on every build: swap EFZ's two live control maps, write the game-state flags, and mirror the side into Practice's display field.
Revival's own hotkey does the equivalent, flipping that field and swapping the same pair of maps. The swap is verified and restored from a saved baseline rather than toggled, so a repeated
request can't flip the human's controls.

That display field is a dword on every build. Revival's rollback session has its own local and remote sides and input buffers at higher offsets, but those aren't part of the Practice object,
which is 0x2B0 bytes (0x2B8 on 1.02i, 0x2F0 on 1.02j). On character select the mod leaves the field alone, because the active-player byte toggles there as players navigate and Practice may
be between lives.

`EFZ_SupportsNativePracticeSideSwitch` is false on 1.02j. It only gates the direct access to the display
field (+0x24) at match start and on character select. Each of the two live control maps is 16 bytes;
`SetVanillaSwapInputRouting` swaps them without invoking netplay state and returns false if they could not be
updated and verified.

### Pausing for the menu

All menu surfaces share one physical Practice pause: the first visible surface acquires it, the last releases it, and closing only unpauses if the mod froze the game itself, so a pause
the player set beforehand is left alone. Practice objects captured during netplay suspend are treated as dangling, because the netplay mod deletes the Practice controller once its session
initialises.

Without Revival, the mod mirrors Revival's pause: gamespeed 0 plus NOPs on 10 animation and effect update sites in efz.exe, freezing only from the default speed so a speed the player chose
isn't overwritten. Those sites are shared with Revival's patch toggler, which saves live bytes as its originals. It must only ever see real bytes, or NOPs become its "originals" and it restores
them on every close. The owner refuses bytes it doesn't recognize, and at the Practice boundary it drops ownership regardless of order (`include/utils/visual_freeze_policy.h`).

- `ForceCloseAllMenuSurfaces` is for emergency and session teardown only. Normal UI releases only its own surface.
- `IsPracticePausedByMenu` is published before the pause flag flips, so a snapshot taken on another thread can tell the menu's
  pause from a real one.
- The menu and framestep are separate users of the one visual-site owner (`PauseIntegration::SetVisualFreeze`). The last user to
  let go restores the bytes, and nothing is patched outside Practice or unless every site holds its known original bytes.
- `RestoreVisualSitesAtBoundary` drops every user and writes the originals back. It touches code bytes only, so it is safe after
  netplay is published.
- NOPs that no user owns are put back to the originals, except while Revival itself is paused: its own pause legitimately holds
  them (`VisualFreezeOwner::RepairOrphan`).

Details of the pause path in `src/utils/pause_integration.cpp`:

- The latch that says the mod used Revival's own toggle is published before the toggle is invoked. Framestep's menu snapshot on the monitor thread reads the pause flag first and the latch second, so the other order would let it take the menu's pause for the player's.
- Once netplay is published the Practice controller may already be deleted. Closing the menu then drops its ownership latches without writing to the controller, while the code-patch restore still runs, because code bytes are process-wide.
- `ApplyPatchFreeze` runs Revival's patch toggle, which writes gamespeed and code bytes, so it is refused outside the Practice context.
- Revival's own pause holds the NOPs legitimately. `RevivalMayHoldVisualSites` therefore counts the sites as held whenever the Practice pause flag is set or can't be read.
- Without Revival, the gamespeed address is cached only from the qualified Memorial image, while the screen is Battle and the byte reads as a valid speed (0 to 3).
- Calls into Revival's toggles go through small SEH wrapper functions with no C++ objects in scope, because MSVC does not allow `__try` in a function that needs unwinding.

### Character quirks

- **Doppel's throw follow-ups** are EFZ's only techable throw. The engine escapes through a latch on Doppel's own struct, filled from the opponent's rising-edge buttons while it's zero, so the
  first press wins. C refuses the A-branch follow-ups, B refuses the B-branch, and A locks out both. FOLLOW-UP TECH defers its write to the frame where the engine samples the opponent, because
  the engine zeroes the latch a couple of frames into each state. ALWAYS stays armed, because her recognizer rewrites the committed follow-up every frame. Outside those four states the field is
  generic scratch, so both a character gate and a fresh move ID are mandatory.
- **Sayuri's 214 stance** has no attack box. When an attack lands on a counter frame, the engine copies the opponent's move ID into her memory and throws them. On later grounded blockstun entry it
  compares the opponent's live move ID against that value, and a match arms the cut-out and lets A/B/C cancel into Magical Cutter. 999 means empty, because 0 is a real move ID. The picker stores a
  resolved move ID rather than a menu index, because "236A" is a different attack on every character. AUTO CUTTER goes through the normal pulse, so it lands after EFZ's producer and before her
  consumer, and it's the only way a CPU Sayuri ever cuts out.
- **Kaori's recoil duck** is a staged native 44 then 66. The engine consumes a forward dash token only on two frames of backdash, so the second command is submitted in exactly that window. It can't
  be one input-history pattern.
- **Rumi's mode** goes through the engine's own toggle routine rather than poking bytes, and is deferred until she is actionable.
- **Mai's forced summon** writes her native summon move, so the engine performs every side effect. One int timer serves all her statuses, so the three timer names are aliases.
- **Final Memory commands** sometimes need input shaping: Akiko needs neutral release windows, Kaori's 666S needs sustained forward holds, and the detector expects the terminating button a few history
  entries old.
- **Enforcement** can run on the monitor thread and on the game thread after a load, and its statics aren't atomic, so it uses `try_lock`. Skipping is safe because the other thread is enforcing.

The auto-action catalog keys actions by character and action type rather than move ID, because IDs change with stance, air state and follow-up phase.

- **Shiori's shield gauge** reuses Ikumi's blood slot on a larger scale (`SHIORI_SHIELD_OFFSET`). 5S starts it at 3600, which is
  also the full width of the gauge.
- **After a successful tech** Doppel goes to her recovery state 258 (`DOPPEL_MOVE_TECHED_RECOVERY`) and the opponent to backward
  airtech 158.
- **Sayuri's cut-out window** is grounded blockstun 150-155 only; the engine excludes air blockstun (156). The white "ready" flash
  that appears with the armed flag is a flat colour blit (`SAYURI_FLASH_COLOR_OFFSET`, `SAYURI_FLASH_TIMER_OFFSET`), not a state.
- **Rumi's Final Memory** is called Kimchi in the code (`RUMI_KIMCHI_*`). Its timer starts at 3000 and drops by 3 every visual
  frame.
- **Akiko's curse** is split over both fighters. The level is on the victim, 0 to 3: 1 or more blocks dashing, 2 or more blocks
  specials and supers, 3 blocks jumps. The timer is on Akiko and runs 1000 ticks.
- **Mai's struct** also holds a transient charge helper (`MAI_CHARGE_HELPER_OFFSET`) and, in the shared slot, a one-shot summon
  flash flag (`MAI_SUMMON_FLASH_FLAG_OFFSET`). At 1, the first active tick spawns an effect and clears it. Force Summon uses it.

- **FOLLOW-UP TECH modes** (`DoppelTech::Mode`): Off never touches the latch. Never latches A, which escapes
  nothing. Tech B latches B and escapes the B-branch follow-ups; Tech C latches C and escapes the A-branch
  follow-ups. Always follows whichever branch Doppel actually committed to. Random picks B or C with equal
  chance, rolled once per stage entry. The stage filter is All, 1 (the capture hold), 2 (Maiden Crash) or
  3 (Barrage / Inner-Soul Fist).
- **Sayuri's settings** (`include/game/sayuri_counter.h`): the memory choice is Off (leave the memory alone),
  Nothing (hold it empty) or Last Blocked (load whatever she most recently blocked). The cutter mode is
  Normal (only the remembered move opens the window) or Always Ready (every grounded block opens it).
- **Kaori's recoil duck, in numbers:** `updateKaoriMovementState` checks the frame index (+0x0A) before
  advancing it, and consumes a forward dash token only on frame index 4 or 5 of the ground backdash (move
  164). That is the only way into move 251 (`KAORI_RECOIL_DUCK_ID`). `KaoriRecoilDuck::Tick` runs once per internal battle update and
  submits the native 66 only inside that window. The recipe's result stays Pending across both native command
  transactions and becomes Accepted only once EFZ enters exactly move 251.
- **Enforcement rate:** the monitor loop calls `TickCharacterEnforcements` on every 12th tick, about 16 times
  a second. It starts no threads of its own.
- **S and D actions** aren't universal. The catalog (`include/game/character_action_catalog.h`) offers them
  for the same characters `CharacterSupportsDIntent` (`src/input/input_hook.cpp`) accepts, and the two lists
  change together.
- **Boss UNKNOWN** (resource "mizuka", not Mizuka, whose resource is "nagamori") has 66A, 66B and 66C
  confirmed. Its 662 family is unverified and is not offered.

- **Kaori's recoil duck, in code:** `ConvertTriggerActionToMotion`
  (`src/game/auto_action_helpers.cpp`) keeps `ACTION_KAORI_RECOIL_DUCK` at `MOTION_NONE`, and `ApplyAutoAction` hands it to
  `KaoriRecoilDuck::Begin` before the generic dash conversion.
- **Doppel's tech windows** (`InWriteWindow`, `src/game/doppel_tech.cpp`) are counted in animation indices. In the capture hold (254) the
  engine samples the opponent on index 2 only. In Maiden Crash (255) it clears the latch at index 1 subframe 0 and the escape window runs
  through index 9. In the two stage-3 follow-ups (300 and 306) it clears at index 0 subframe 0 and the window also runs through index 9.
  A write made before the clear is wiped, so the mod writes only after it.
- The mod follows first-press-wins itself: if the latch holds a value the mod didn't write, it is finished for that state and never
  overwrites the opponent's escape.
- Doppel is recognised by comparing the first 8 characters of the resource name with "exnanase". No other resource name starts with it,
  and Rumi's "nanase" doesn't.
- `doppel_tech.cpp` keeps its state in file-scope atomics indexed by player number 1 or 2, with index 0 unused. The XP build compiles with
  `/Zc:threadSafeInit-`, so function-local statics aren't thread-safe on the monitor thread.
- Rumi's return to normal mode is posted to the game thread by `enforceRumi`. `RestoreRumiNormalModeOnGameThread` reads every gate again,
  because the world may have moved between the post and the run.
- `src/game/character_settings.cpp` caches the resolved field addresses of each player. Player objects are reallocated on Practice
  re-entry, so the caches are zeroed there and every pointer is resolved again.
- Enforcement's `try_lock` has a second reason: some callers run it under SEH, which can't unwind a lock guard.

- **Final Memory details** (`src/game/fm_commands.cpp`): Mai has two awakening contexts with the same input. Her gate doesn't
  read the awakening state yet, so it always allows the command. Mizuka's pattern uses single-frame button presses (`*1`). The
  neutrals that age the terminating button are appended to the pattern (`indexAdvance`, 4 for Mizuka), and the last of them
  goes through the native poll.
- **Sayuri's counter tool** (`src/game/sayuri_counter.cpp`):
  - LAST BLOCKED samples the opponent's move once per blocked hit, because the opponent's later states would overwrite the
    memory. The engine compares on frame 0 of every blocked hit. A re-block inside a string restarts the animation and counts
    as a fresh entry, which the mod sees as her blockstop rising.
  - A picked move remembers which character's table it was resolved against, and it's written only while the live opponent
    resolves to that same table.
  - ALWAYS READY reads her move ID again right before it writes the armed flag, and writes only in grounded blockstun.
  - The engine cancels into Magical Cutter (move 258) only on a rising A, B or C edge while the cut-out is armed, her blockstop
    is over and the opponent has no superflash running. A press consumed inside a freeze leaves no edge, so AUTO CUTTER waits
    for that window before it presses.
  - Both slots are ticked the same way. Switching players swaps control only, so a Sayuri in the P1 slot keeps P1 behaviour.
    The engine may arm P1 and P2 differently; that isn't modelled, because there's no live trace of it.

### Combo string

- The string follows the attacker's own combo counter, which the game raises for body, projectile and scripted hits and clears when the
  defender leaves hitstun. One counter run is one chain.
- A hit by the move's own hitbox is recognised by the attacker's hitstop and remaining-hit budget. The attacker's result latch is not used:
  many move scripts write it themselves.
- A new action is a new move instance, which the game marks by clearing the latch and the move's scratch counters. A held dash or a looping
  animation only rewinds its frame, so it stays one entry.
- Moves that take a further input by rewinding themselves, automatic continuations and run-time outcomes such as Akiko's and Rumi's clean
  hits are listed in `include/game/combo_string_data.h`. Those rows are display-only and win over the mission notation tables.
- The game stores no producer for a projectile, so its hit goes to the entry its notation names, else to the action that was running when it
  appeared.
- A move that whiffs inside the chain is shown in parentheses; nothing after the last hit is listed.

- The engine rewrites the defender's combo-start HP (+0x10C) on the first hit of a combo. Each contact of the
  move's own hitbox lowers the attacker's remaining-hit budget (+0x16C), and the attacker's hitstop (+0x14A)
  is set by own-hitbox contact only.
- Every move has an `ActionKind`. None is not an action: idle, walking, landing, being hit. Fold is part of
  the action already in progress. Route is movement or IC: listed, but never counted as a hit or a whiff.
  Attack is an ordinary attack. Attempt is an attack that is not listed when it whiffs, because the game
  turns it into another move.
- `kInPlaceRestarts` holds moves that take a new input by rewinding their own frame index. Akiko's 258 is
  each further 623C of the chain, up to three.
- `kContinuationEntries` holds move IDs the game also enters by itself, at the given frame or later, as the
  tail of another action: Doppel's 4 from frame 7 (j.B / j.C ending in the air), sleepy Nayuki's 268 from
  frame 8 (recovery of the sleep-stance rolls) and playable UNKNOWN's 179 from frame 7 (back to hover after
  an air move).
- `kFrameLabels` covers one input whose outcome is decided at run time and shows as a frame only that outcome
  reaches. Akiko's rekka finishers pick their hit frame from the height gap to the opponent: 623C (move 254)
  uses frame 3 under 3 px, frame 4 under 10 px and frame 5 otherwise; 623A/B (move 259) uses frame 4 under
  8 px and frame 5 otherwise.
- `kHitstopLabels` covers one input whose outcome shows as the attacker hitstop its scripted hit sets; the
  first matching row wins. Rumi's swing after the 41236 throw (moves 252 and 306) sets hitstop to
  120 * (1 + opponent y / 80), and it is a clean hit above y -30, which is a hitstop of 75 or more. The sample
  can trail the hit by three ticks, so the row accepts 72.
- Some rows in `kNoteOverrides` are there for a reason the notation doesn't show:
  - Doppel's 320 is an automatic power-up with no input, so it is not an action.
  - Ikumi's blood level 2 and 3 versions share the base move's input (266 shows as 236B).
  - Kanna's air dashes are held directions, one move ID each.
  - Kaori's forward dash is 250/251, and her dash attacks come from it, not from 163.
  - Mai's 213 is 6A while awakened.
  - Mayu's 262 is A after 236A; after 214A or 214C the same move's input is 236A.
  - Mio's long-range stance has its own normals, so two IDs can share one notation.
  - Mishio's follow-up dashes are a direction plus any button.
  - Playable UNKNOWN's 235 (662C) is a hop with no hitbox, so it is a Route.
  - Mizuka's 215 is 2C with the bow out.
  - Sleepy Nayuki's 214 is C pressed from f.5B.
  - Sayuri's 258 is A/B/C pressed in guardstun with the cutter armed.

- The monitor thread builds the string under the combo overlay mutex. `g_stringPublished`, `g_stringWantsDraw` and `g_stringStatRows` are
  the lock-free view the render thread reads. `ReadStringEntities` (`src/game/combo_overlay.cpp`) copies the entity ring into a static
  buffer, which is safe because only the monitor thread calls it, with that mutex held.

### Values on the HUD

- The monitor thread reads HP, meter and RF once per tick and publishes them as plain atomics; the render thread draws them next to the
  matching gauge. A value older than a quarter of a second is not drawn, so the labels cannot outlive the monitor.
- Character gauges the game draws without a number get one under the gauge frame. `kGauges` in `src/game/hud_values.cpp` lists the field
  each one reads. Akiko's time-slow clock and sleepy Nayuki's jam count are left out because the game prints those itself.
- The labels respect the HUD hide settings.

### HUD disable

Whole-HUD hide wraps the battle render and forces the engine's own intro gate positive around it, the same path the game uses every round intro, so everything suppresses itself. Per-element hide is a blit
filter: the two HUD render functions set a thread-local seam around their draws, and the blitters skip a draw only inside a seam when its destination matches a disabled element. Gameplay sprites have no
seam, so they always pass through. All six hooks are refused as a unit if any entry differs, because a generic x86 prologue proves nothing about the body.

All of the hooks are in efz.exe's battle render pipeline; `EfzRevival.dll` is never touched. They are
addressed as base plus RVA, are declared `__fastcall` with a spare EDX argument, and pass through outside a
live Practice battle. `HudDisable::SetAdmitted(false)` is the netplay boundary: closed hooks pass every call
straight through, with no seam, no gate rewrite and no blit filtering, and they reopen on resume.

An element bit covers a whole group of sprites: the HP bars bit hides the green and the red bars, the SP meter
bit hides the meter bars and the level icons, and the combo panel bit hides the combo, score and damage panel.

### Character hotswap

The direct path creates the fighters inside the Loading screen (`HookedUpdateLoadingScreen`, `src/game/character_hotswap.cpp`) and tracks
itself in `s_directBootstrapState`: Idle, Armed, Entered, BattleHandoff.

- Two empty fighter owner slots are the entry precondition (`PracticeLoadingIsReadyForDirectBootstrap`). They change during the native
  loader, so the same test is never used as a guard after loading.
- A cancelled Armed request can still leave a delayed Practice Loading transition queued. Its signature is a Loading screen nobody owns
  with both owner slots empty. The native tail would dereference those nulls, so the hook returns to Character Select before calling the
  original. The same return is used when a cancellation wins the race for the Armed-to-Entered step, where the slots are still empty.
- Once the loader has been entered, a cancellation is deferred (`s_directAbortAfterHandoff`) until fighter and stage ownership has
  finished moving to Battle. If the loader completes after a logical cancellation, ownership is already Battle's and overriding the
  result would clean up twice, so the handoff is kept and the cancellation is finalized after Match.
- Only the completed-initialization join in `OnBattleInitialized` authorizes completion. Seeing screen 3, or the Loading update returning
  3, is not enough.
- A request made from a match stays in the old Match while native cleanup runs. While waiting for Loading, the reload may complete only
  after Loading was observed or a handoff receipt was published.
- On the Character Select fallback, the phase flips before the screen finishes its lifecycle init, and EFZ resets the selection fields
  and timers at that point. The selection is injected only after two ready ticks in a row (`CharacterSelectReadyForApply`).
- Before injecting, the 12 held-input bytes at GameSystem+12 are cleared so a held button can't race the synthetic selection. Character
  Select polls those bytes again on later frames.
- Character Select never allows an exact mirror with the same color. Skipping the screen reproduces that by moving P2 to the next palette
  slot, so the two palette mappings stay distinct and native resource selection sees a valid pair.

`BattleExitRouting` (`src/game/battle_frontend_result.cpp`) turns the battle frontend's native exit result into the title or the Loading
screen: with a route armed, a result of 1 becomes 2 for Loading or 0 for the title. The route survives up to 120 results of 3, the native
fade still running, and then expires. While the destructive cleanup gate is still held, a 3 is passed through without being counted,
because it is not another native fade visit.

A completed-load receipt (`include/game/character_hotswap.h`) describes one destination session. The same
tuple can appear again later, so a receipt is accepted only when its lifecycle generation is the one that was
current when the reload completed (`ReceiptGenerationMatches`; generation 0 never matches). Teardown
invalidates the receipt at once, so an old tuple can never authorize setup in a later match.

The blit filter identifies an element by its seam and the top Y of the blit's destination in the game's 320x240 space
(`ShouldSkipElement`, `src/game/hud_disable.cpp`). In the top seam, 0 is the top bar, 9 the timer, 14 the portraits, 18 the HP
bars, 33 the round dots and 40 the nameplates. In the bottom seam, 206 is the bottom bar, 209 and 224 the SP meter and 232 the
RF gauge.

Installing can be retried. A hook already recorded for an address reuses its slot, so a retry never erases an original pointer
that is still retained.

## Palette editing

Both menu styles expose a top-level Palette tab. Compact colour controls sit
beside an animated preview. Restore, Apply and Save form the
bottom action row; the shared menu header is unchanged. Palette uses the
same pane transition as other tabs, including its clip rectangles, and
waits for the transition to finish before accepting input. Each control
has a description for mouse hover and keyboard/gamepad focus.
Shade groups are selected initially, and opaque control backgrounds keep
the underlying match from obscuring the editor.
Back closes the editor without discarding the draft. It first cancels an
open dialog or finishes colour adjustment or panning when those are active.
The visual picker edits saturation/value and hue in the existing colour
control area. RGB/HSV sliders and three/six-digit hex entry are also available.
The sprite eyedropper selects the clicked index in Shade mode and its group
in Ramp mode; transparent and shared effect colours remain uneditable.
Shade groups come from `palette_area_table.h`: each named area of the
character (skin, hair, top and so on) is one group, with its slots in the
table's brightest-to-darkest order even when they are not adjacent. Slots
outside every area, and characters without a table, are grouped by colour
similarity. The background slot belongs to no group and shows as an empty
slashed cell in Shade mode that cannot be selected. The preview animation
starts paused.
Numbered shade groups preserve the stock palette's lightness relationships.
Pins protect individual edits from group changes. Undo keeps sixteen edits,
with a slider drag or held adjustment recorded as one edit. Hue remains editable on black and
gray even when changing it does not change the visible RGB value.

Tools beside the colour selector provides a random palette, selected
ramp/shade randomization, RGB/HSV endpoint gradients and a reset of every
colour to stock. Small square icons
below the color controls provide Pin, Reset, Undo, Lighten, Darken, Copy and
Paste; hover or keyboard focus shows their descriptions.
Random palette works from `palette_area_table.h`, which names each
character's palette areas (skin, eye whites, iris, hair, clothing,
accessories, effects, background). Every area except skin, eye whites and
the background slot gets one random hue, chroma and lightness shift, and its
shades follow that colour in Oklab so the stock shading survives. The result
replaces the draft over the stock baseline and pins nothing, as does opening
a saved custom palette, so a later group edit moves every shade of the group. Selection
randomization samples hue, saturation and lightness, then uses the
existing ramp composition to retain stock shading. Each invocation uses a
private random engine; it does not consume game or process-wide RNG values.
Generators preserve pinned shades and the sprite's actual transparent index.
Gradients use the selected ramp, or the ramp containing the selected shade,
and keep its visible endpoints fixed. Changed intermediate shades become
pinned overrides. HSV gradients take the shorter hue path. Lighten/darken
adds or subtracts sixteen RGB levels from the selected shade or ramp target.
Copied colors remain inside the editor session and can be pasted into another
shade or ramp. Each operation is one Undo step and uses the normal live preview.

`palette_assets.cpp` reads the character's DAT and PAT files into bounded,
mod-owned assets. Six stock palettes supply forty colours each. Transparency
comes from the sprite data, and shared effect colours come from the stage
palette rather than the editable fighter bank. Animation choices use PAT
IDs, classification subtabs and the move/entity notation catalogues,
including sparse IDs and the native last-definition rule for duplicates.
Nanase and Ikumi also expose their alternate PATs. Preview playback uses visual frame durations at 64 Hz and
never executes a move or advances the match. Dynamic default-pool D3D9 textures
support both classic and Ex devices. They belong to the overlay's device and
are released through its reset/shutdown gate.

Move classifications are embedded as Windows resources from `assets/movedata`.
The shared move-data cache reads them directly from the loaded DLL, including
Nanase and Ikumi's alternate tables. External move-data files are not required
or read; resource filenames remain internal keys while menus use character
display names.

The editor works on the game's own custom palettes. The colour selector
lists the six stock colours, each followed by its custom palette when
`<character>/<character><n>.pal` exists in the game folder (or its
`system/` copy). On opening, the editor follows the fighter: a fighter
using its custom palette opens on it. The folder icon reads any 40-colour
`.pal` into the draft as one Undo step without touching the file. The stock
colours stay the reset baseline either way. Save asks which of the six
colours to write, defaulting to the one being edited, writes the draft to
`<character>/<character><n>.pal`, asks before replacing an existing file,
then applies the saved colours to the match. Saving to another colour moves
the editor onto that colour and its stock baseline. A native PAL stores forty
BGR colour triples and their count, so pins and group targets last only for
the editing session. Writes use a flushed temporary file and atomic rename.
Japanese labels, descriptions and move names use the shared translation
table and embedded font. A language change rebuilds cached move labels
without discarding the palette draft.

`palette_live.cpp` owns temporary fighter recolouring. The panel requests a
snapshot; the existing admitted battle update applies it on the game thread,
including while Practice is paused. Native entry bytes are verified before
use. Only the selected fighter's palette row changes, preserving each
entry's reserved byte. DirectDraw's palette upload result is checked before
the native blend tables are regenerated. Changed previews coalesce over
100 ms; unchanged colours do no refresh work. No simulation, RNG, reload or
additional game hook is involved.

The live snapshot records the fighter, scene generation, character and slot.
Restoration requires that identity and the last-written bytes to still match.
Leaving the editor restores uncommitted preview colours. **Apply** retains
the edited colours for the current match without writing a file; later preview
edits restore to those applied colours. **Restore** cancels temporary preview.
Saving a PAL to a native character slot makes it available through the
existing custom-palette selection. Savestate writes
suspend the panel, invalidate its old ownership, and refresh the complete
restored palette after simulation state has been restored. An unavailable
graphics device defers presentation refresh without failing the savestate.
Scene retirement drops stale snapshots, and netplay admission prevents every native palette read or
write through this adapter. Suspending the menu preserves the editable draft.

A few contracts in the palette code:

- The decoders in `include/game/palette_assets.h` leave their destination unchanged when a load fails.
- `PaletteEditor::Live::BeginPreview` is the explicit editor entry. It clears stale requests but keeps a
  restore baseline the adapter already owns.
- `RefreshCurrent`: a backend that has been used retries presentation recovery on the next `Pump`; a backend
  that was never used needs no refresh.
- `Restore` called off the owner thread only requests restoration. The next `Pump` on the owner thread
  performs it.
- When the panel is hosted inside the menu (`Open(player, true)` in
  `include/gui/custom_menu/palette_editor.h`), `IsOpen` stays false, because the editor must not take the
  screen. `IsActive` is true in both modes.

A slot that two areas of the table list stays with the first one (`DetectRamps`, `src/game/palette_editor.cpp`).

`ShadeArea` recolours one slot `c` of an area whose key colour `k` moves to a target `t`, with `top` the lightness of the
area's lightest slot. Lightness keeps the slot's offset from the key, scaled by target lightness over key lightness and never
by more than 1. Slots lighter than the key use a tighter scale when the lightest slot would otherwise pass white. Chroma scales
by target chroma over key chroma. Hue follows the target, and a slot keeps its own hue offset from the key in proportion to how
close the target hue is to the key hue, down to nothing at 90 degrees apart. When the key has no chroma, the slot's a and b
shift by the same amount as the key's.

`palette_live.cpp` uploads through the game's direct graphics object, the same one Revival's battle palette injection uses. It
calls the palette's `SetEntries` itself, because the native wrapper discards the HRESULT. A failed upload returns before the
blend tables are regenerated, so a lost surface can't trigger a full blend-map rebuild on every retry.

## Menus and rendering

The overlay owns the final draw call: `src/gui/overlay.cpp` hooks
EndScene, validates the device every frame, and runs the registered
external renderers, the ImGui menu, and the mod's own message layer in a
fixed order over the game's 640x480 surface, remapped into whatever
letterboxed area the real render target uses. The ImGui backend
(`src/gui/imgui_impl.cpp`) owns font atlases, gamepad/keyboard navigation
with per-direction repeat gates, and the fallback window used when the
game's own device is unavailable.

There are two menu systems:

- The **ImGui menu** (`src/gui/imgui_gui.cpp`) - tabs for values,
  auto-actions, macros, characters, settings, and help.
- The **custom menu** (`src/gui/custom_menu/`) - a hand-drawn menu in the
  Revival style with its own embedded font atlas, layout engine
  (`layout.cpp`, `renderer.cpp`), and screen definitions
  (`screens.cpp`, `screens_defs.cpp`). Builds with the experimental missions
  enabled also use it for the title-screen MISSIONS/TUTORIAL browser
  (`src/game/practice_menu/`).

Messages for the overlay queue through `AddMessage` /
`AddPermanentMessage` in `overlay.cpp`, which is what auto-actions, frame
advantage, and the menu's settings actions use to talk to the player. The
update check does not: it shows a `[!]` on the Help tab instead.

Overlay layers that draw in 640x480 coordinates are bracketed by `BeginVirtualDrawRange` and `EndVirtualDrawRange` (`src/gui/overlay.cpp`), which move that range's vertices and clip rectangles onto the render target. The range ends by starting a new draw command, so a later message can't append to a command whose clip rectangle has already been converted.

A minimized window gives ImGui a display size of zero. `RenderFrame` (`src/gui/imgui_impl.cpp`) ends the frame without rendering in that case, which avoids ImGui's style asserts.

### The ImGui menu

- The top tabs keep the numbers the rest of the mod requests through `guiState.currentTab`: 0 Main, 1 Auto Actions, 2 Characters, 3 Palette, 4 Help, 5 Settings (`kNav` in `src/gui/imgui_gui.cpp`). On screen Settings comes before Help, so `TopTabLogicalToActual` and `TopTabActualToLogical` translate between a tab's position and its number.
- ImGui applies `ImGuiTabItemFlags_SetSelected` one frame late. `TabStrip` therefore counts a tab that ImGui reports as a click only when it changed without having been requested the frame before.
- `RenderPlayerValuesEditor` applies edited values only while no field is active, so a half-typed number never reaches the game.

### Sharing EndScene and the window

Other mods should register through `EFZ_RegisterOverlayRenderer` rather than hook EndScene, so one mod owns the device hook. Registered renderers run before ImGui initializes, so they appear on the first
640x480 frame, and each call is SEH-guarded so a misbehaving renderer can't take down the frame. Outside a Practice battle they still get their call, but the ImGui work stops, because the Win32 backend polls input
during NewFrame.

- A foreign image at the EndScene entry is either a peer chained over our live JMP, which still reaches us, or the peer's restored bytes, which don't. Only a recent detour entry tells them apart. The hook is
  re-enabled only over its exact preimage.
- If no 640x480 frame arrives within 6 seconds of enabling the hook, a watchdog publishes the external menu fallback. Any later 640x480 frame lifts it.
- The device is checked every frame, because a replaced device must never render through a backend retained for an older one.
- The font atlas work runs before `ImGui::NewFrame`, since it can recreate the shared font texture. It also runs while the title screens or pause menu are up, and in Japanese, because those glyphs live only in that atlas.
- The game-window subclass is detached at the netplay boundary and re-attached after, because peer mods re-subclass the same window. A peer on top either chains to us or replaced us, and re-attaching over a live chain would
  close a ring, so only a probe message that misses our procedure counts as a wipe. If a ring has already closed, the re-entering message is handed once to the window class procedure, which stops the recursion instead of
  overflowing the stack.
- The forward target is published before the window slot is written, because attach and detach run off the window thread and a message can arrive right after the write.

- `DetachWndProc` and `AttachWndProc` (`include/gui/imgui_impl.h`) do nothing for the fallback host. Detach
  restores the previous procedure only while ours is on top of the chain; attach chains over whatever is on
  top at that moment.

- The EndScene detour has a single slot for the original function, so `CreateHook` refuses a second target while the first one still holds it (`AttachEndSceneHookForCandidate`, `src/gui/overlay.cpp`).
- Any 640x480 frame that passes through the detour proves the hooked entry is live, whether or not the callback is admitted, because other devices share the same entry. The detour keeps checking while a watchdog fallback is published, so a late frame lifts it.
- `CustomMenu::PrepareFrame` is the place for the font rebuild because `CustomMenu::Render` is too late: it runs after `ImGui::NewFrame`, and by then overlay text has already queued draws against the old atlas.
- `g_originalWndProc` (`src/gui/imgui_impl.cpp`) is not cleared on detach, so calls that are already inside `ImGuiWndProc` still forward. Attach and detach run on the lifecycle watcher while the window thread reads both the forward target and the attached flag.
- The ring guard remembers the message being handled in plain statics rather than thread-local storage. Window messages only arrive on the thread that created the window, and the XP build of an injected DLL has no implicit TLS.
- Detach is skipped when another procedure sits on top of ours, because rewriting the window slot would drop that procedure from the chain.
- If a peer subclasses the window between attach's read of the slot and its write, attach puts the peer back on top and leaves ours detached. Calls already inside `ImGuiWndProc` then forward to the peer, not past it.

### Drawing at window resolution

The game renders at 640x480 and the display wrapper then enlarges that frame
onto the backbuffer. Anything drawn into the 640x480 frame is enlarged with it,
so small text ends up made of uneven blocks. When the backbuffer is larger than
640x480, the overlay is drawn after the enlargement instead:

- The frame is still built at EndScene, in 640x480 coordinates, so layout,
  mouse mapping and hit testing don't change.
- `Present` hooks on the device and on its swap chain draw that frame onto the
  backbuffer. `GuiPointer::MapDrawData` moves every vertex and clip rectangle
  into the picture's rectangle and rounds them to whole pixels.
- The rectangle is the one the mouse mapping already uses: the whole backbuffer
  for Revival's own presenter, or EfzDisplayManager's fit, integer or custom
  area. The overlay therefore stays inside the 4:3 picture and off the bars.
- Fonts are rasterized at the picture's scale (`RasterizerDensity`) while their
  metrics stay in 640x480 units, so each glyph texel lands on one screen pixel.
  The scale is capped at 4, Japanese glyphs at 2, to bound the atlas. If the
  larger atlas can't be created the fonts go back to normal size.
- Anti-aliased fringes are off, because they are sized for 640x480 and would
  smear when magnified. Sprites (gauges, input icons) are magnified with the
  same linear filter as text. Switching the sampler per command with inserted
  draw callbacks broke every draw after the first textured one, so it is not done.

The overlay is drawn once per presented frame. If a second 640x480 scene ends
before `Present`, it is left alone, because drawing again would blend every
translucent strip twice and turn it nearly black.

SHARP TEXT under Settings > Interface (`sharpOverlayText` in the ini) turns
this off and keeps the old look. The overlay also falls back to drawing into
the 640x480 frame whenever 30 frames
pass without a `Present` call, the picture is no larger than 640x480, the
window is smaller than the backbuffer, or a backbuffer draw failed. The window
case is Revival's default 640x480 window over a 1280x960 backbuffer: `Present`
shrinks the backbuffer there, and text drawn at twice the size loses pixels. The scene opened for the backbuffer draw has the backbuffer bound,
so EndScene hooks that only draw into a 640x480 target ignore it. A device
reset between EndScene and `Present` drops the pending frame.

### Device reset and the fallback window

A display reset invalidates only vertex, index and font objects; the ImGui context and window-procedure chain survive it. The fallback window has its own Direct3D 9 device, which is released after a short idle, because a second live
device blocks the game's exclusive Reset. The fallback host holds the only ImGui context, so the game window can initialize again only after that thread has shut it down.

Closing the menu isn't netplay-gated, because callers close it when the world is changing underneath it. The opener has the opposite rule: an open menu is never refused by the context gate, or the player would be trapped when the game
leaves a gameplay screen.

`EfzOverlayResetGate` (`include/compat/overlay_reset_gate.h`) is the owner state for one overlay backend and one pending device
reset. Every backend operation holds its `Access`, which only try-acquires: a reentrant caller is refused, because waiting would
happen inside the message dispatch of D3D9 `Reset`. A repeated `BeforeReset` for the pending device accepts an epoch that moved
forward, wrap-around included, and refuses an older one, so a stale `BeforeReset` can't authorize a stale completion.

Backend functions use ImGui's current context. Each call therefore selects its own backend's context for its duration
(`EfzScopedImGuiContext`, `include/compat/overlay_context_scope.h`) and never trusts one left current by another overlay or by the
caller.

The GIF player's textures belong to one device. `GifPlayer::ReleaseDeviceResources` drops them, and the next
request loads them again on the current device.

`OpenPracticeMenuDirect` (`include/gui/gui.h`) is the one path every live opener goes through, which is why
the gameplay-context gate sits there. Only a pause surface that owns the screen during setup or restore passes
`allowOutOfContext`.

- The fallback thread's `releaseDevice` runs with a `DeviceRenderScope` held by the caller. It shuts the DX9 backend down before releasing the device, because the backend owns a device reference of its own and the device would otherwise outlive the release.
- A windowed reset of the fallback device can't succeed while the game holds exclusive fullscreen. After 30 not-reset results in a row the fallback device stands down instead of retrying.
- When the fallback thread ends, `Shutdown` only try-locks the reset gate, and a game-thread admission probe can hold that gate briefly. A released host must not outlive its thread, so the thread retries until the host is gone. Only a process that is exiting gives up, after 200 tries.
- `ReleaseExternalFallbackHost` refuses to run on the fallback thread itself: that thread shuts ImGui down on its way out and can't wait for its own exit.

`ShowHotkeyInfo` (`src/utils/utilities.cpp`) opens the menu through `OpenPracticeMenuDirect` rather than a raw visibility toggle, because the opener applies the window check, the gameplay-context gate and the fallback-window path.

### Menu input

Mouse positions enter ImGui in the overlay's 640×480 coordinates before button
events. The Win32 backend still owns button, wheel, capture and leave handling;
its raw position events are replaced before ImGui consumes the queue. Frame
polling uses the same mapping, so a click cannot overtake its scaled position.

For supported Revival wrappers, training checks that DisplayManager owns the
known final-blit call before using its configured Fit, Integer or Custom image
rectangle. The rectangle is projected from the current backbuffer into the
window client area; clicks in its borders are outside the overlay. Native
presentation, unknown wrappers and the fallback host keep stretch mapping.
DisplayManager's startup configuration is read from beside its loaded module;
this integration does not patch or change DisplayManager.

- Custom menu navigation polls physical inputs rather than ImGui keys, because ImGui's mirror of the game input carries what auto-actions and macros write and would produce false presses. Polling is gated on EFZ being the foreground
  window, so keys typed elsewhere aren't consumed.
- Input held when the menu opens stays ignored until released, including phantom DirectInput directions and the menu key itself.
- Mouse hover takes focus only when the mouse actually moved or clicked, so a resting cursor can't steal keyboard or pad focus.
- ImGui navigation accepts gameplay inputs as well as XInput, so devices that work in-game can still navigate. All sources go through one edge and repeat gate, because ImGui's own NavUpdate would trigger a second time.
- Controller names come from a copy published by the watcher thread, because Windows controller enumeration must not run on the render thread.

- `CustomMenu::Input` (`include/gui/custom_menu/input.h`) reports each navigation input once per press. The
  results are cached for the frame, so the same query can be repeated safely.
- `UsingGamepad` is true while the pad was the last device used; keys, mouse movement and clicks switch it
  back.
- A right-stick flick up or down steps one section (`SectionStep` returns -1 or +1 once per flick), and the
  digit keys 1 to 9 select a top tab (`TopTabNumberEdge`).

- Besides the detected game bindings, the custom menu has fixed keys (`SampleCurrent`, `src/gui/custom_menu/input.cpp`): the arrow keys, Enter, Esc, Page Up and Page Down for the top tabs, and `[` and `]` (`VK_OEM_4`, `VK_OEM_6`) for the subtabs. Of the player's configured attack keys, A and C activate, B goes back and D switches the player column.
- A held direction repeats after 18 rendered frames and then every 4. At 64 frames a second that is about 280 ms, then about 62 ms.
- The number keys 1 to 9 that jump to a top tab have their own `GetAsyncKeyState` edge detection (`TopTabNumberEdge`), because ImGui may swallow them during text entry.
- Returning from the ImGui menu to the custom menu resets the custom menu's input edges, so the click or button press that switched menus doesn't act on the custom menu too.
- While the custom menu, the palette editor or the fallback window owns navigation, `UpdateVirtualCursor` (`src/gui/imgui_impl.cpp`) skips the gamepad's virtual cursor. The custom menu reads `io.MousePos` as real hover only, and a cursor moved by the pad would make the menu navigate itself.
- The menu copies one coherent controller snapshot per frame (`XInputShim::CopySnapshot`) and never keeps pointers into the watcher's cache.
- Right-stick scrolling feeds the mouse wheel with Y inverted on purpose: positive stick Y gives a negative wheel delta.
- While the menu is visible, arrow-key messages are forwarded past ImGui's Win32 handler in `ImGuiWndProc`. That backend would navigate a second time; `PreNewFrameInputs` owns all directional navigation.
- ImGui's Win32 handler is only fed while a training surface is showing in a Practice battle (`TrainingUiInputActive`), so a hidden menu, or one outside a battle, never accumulates input events.

### Custom menu internals

- Secondary screens are lists of `Row` descriptors built with small helpers, so a screen definition reads like a short table. To add a row, pick a `RowKind` and a builder in `include/gui/custom_menu/screens.h`.
- Row builders run twice per frame and must stay read-only. Changes that invalidate choice pointers are queued for the next menu tick, because the current frame can still hold `Row` pointers into those vectors.
- An open dropdown reads input before the list does, through an input-only pass, and is drawn on top afterwards. Otherwise the list would drain the edges first.
- Info rows take focus so keyboard and pad players can scroll long paragraphs; headers and spacers don't.
- Top tabs, subtabs and categorized popup tabs share the drawing geometry for hit testing, including font measurements, pixel rounding and label padding.
- Categorized popups hide empty categories and keep a fixed size, so the tab strip doesn't move between categories.
- Translations and default help are both looked up by whole string. Popup choices are translated before a marker prefix is added, and rows with translated labels set their help explicitly.
- ITC Bolt lacks several ASCII symbols and most accents. Noto fills those gaps by merging, which never overwrites existing glyphs. The atlas is shared with the ImGui context, so the default font is rebuilt too.
- Fades and slides use a high-resolution clock, because `GetTickCount` moves in steps of about one frame, which makes slides judder.
- The per-row footer shows one line and cuts off near 100 characters, so longer explanations belong on the Help pages.
- Continuous recovery values live in the menu's local data, which the apply step copies into the runtime, so a value written anywhere else is reverted by the next apply.

- `I18n::Tr` (`include/utils/i18n.h`) returns the translation for the active language, or the English string itself (the same
  pointer) for English or a miss. The table is static and read-only, so any thread may call it. `TrFormat` is `snprintf` over the
  translated string, so a translation has to keep the same specifiers in the same order.

- The menu holds its fonts as non-owning `ImFont` pointers. `Fonts::InvalidateAtlasReferences` clears them
  and every cached layout tied to the current atlas, and it has to run immediately before anything clears the
  atlas, including rebuilds started outside this menu.
- The tutorial fonts (`TutorialReadable`, `TutorialHeader`) are rasterized at about twice their logical draw
  size, so every `AddText` and `CalcTextSizeA` call passes an explicit logical pixel size.
- A row's `choiceFilter` only changes what is displayed. `choiceValue` stays the original stable value, and
  the hidden choices of a mask row keep their stored bits and per-entry data.
- The pane slide offset (`ScreenLayout::animOffsetX`) has to be the same value in input and in render, so hit
  testing matches what is drawn.
- `ClampFocus` runs once per frame before input and moves focus to a valid focusable row. `HandleListInput`
  relies on that, and returns true only for a Back press that no open dropdown consumed. Closing the menu and
  switching tabs are left to the caller.
- A slider row reserves its value column for the widest value text, so the track stays put while the value
  changes (`SliderTrackRect`).

- `Fonts::Rebuild` (`src/gui/custom_menu/fonts.cpp`) rebuilds the atlas only when the scale, font choice, language or raster density changed, or a font is missing. A failed build is retried at most once a second, so a failure can't rebuild the atlas every frame.
- ITC Bolt is added once per size with the atlas owning the data. The atlas frees owned data on `Clear()`, so every size gets a fresh copy of the embedded blob. The Noto data is merged straight from the DLL's resource memory, which lives as long as the module, so those font configs never give the atlas ownership.
- The ASCII symbols ITC Bolt lacks are `" # ' < > @ \ ^ _ { | } ~`. `fillBoltGaps` merges Noto over the range 0x20 to 0xFF for them. For the same reason drill rows draw a plain `>` (`src/gui/custom_menu/layout.cpp`) instead of the `kDrillGlyph` triangle, which Bolt may not have.
- MSVC does not allow `__try` in a function whose locals need unwinding, so every open and close step, pane tick and mirror refresh runs through a small wrapper that logs the exception code and the step's name (`SehInvokeStep` and `SehTickPane` in `renderer.cpp`, `SehRefreshMirrorStep` in `screens_defs.cpp`).
- The main screen's rectangles (`MainLayout`, `renderer.cpp`) are computed once per render and handed to both the input and the draw code, so the two always agree.
- `DefaultNumberHelpText` (`screens.cpp`) matches labels by substring and returns the first hit. Its generic rule for any row ending in TIMER must stay below the per-character timer rules, whose labels end in TIMER too.
- Wrapped Japanese text follows kinsoku: closing punctuation and small kana never start a line (`NoBreakBefore`, `screens.cpp`).
- Scrolling a list or a popup with the mouse wheel carries focus along to a row that is still in view (`MoveFocusIntoView`, `PopupMoveFocusIntoView`). Otherwise `EnsureFocusVisible` or `PopupEnsureFocusVisible` would scroll straight back to the focused row.
- The config path comes in the ANSI code page and menu text is UTF-8, so it is converted before it is shown (`AnsiToUtf8`, `screens_defs.cpp`).
- In the action popup's categories (`ActionPoolCategoryForIndex`), the 22 family, pool entries 40 to 43, counts as a special. Kano is the exception: her selectable 22 entry is 22B and is a super.
- The LANGUAGE choices are listed in `I18n::Language` order. Each language is named in its own script once it is active.
- `RefreshHelpStrings` is the only place where the update worker's published state is copied into the display buffers. It is one of the slow mirror steps, run at most every 250 ms inside the SEH wrapper, which keeps the render path single-threaded.
- Work that has to write runs outside the builders. `NormalizeOpenPoolOptions` is a mirror step that runs once per frame while the POOL OPTIONS page is open.
- One builder does write. `AddSayuriRows` checks the stored REMEMBERED MOVE choice against the current opponent (`SayuriCounter::ValidateChoiceIndex`). A choice that no longer names a move on this opponent falls back to OFF instead of keeping its index, because the same list position is a different attack on every character. The correction is published directly with `SayuriCounter::SetMemory`: it is the opponent that changed, not the player, and a full settings apply from a row builder would push health, meter and RF again in the middle of a drill.
- Mission authoring follows the pointer rule across threads as well. `PrepareNewMissionAuthoringSession` is called by the frame monitor just before the menu opens and only publishes a request, and menu callbacks only set request flags. `ProcessPendingMissionAuthoringActions` applies every string and vector change on the menu's side before any active submenu builds its rows, so raw choice and value pointers stay valid for the whole input-and-render pass.

### Help pages

The HELP tab has five subtabs: START, TASKS (a hub of things a player wants to do), SCREEN (a hub explaining what each overlay shows),
MOVES (the move list below) and ABOUT. The pages live in `src/gui/custom_menu/help/`, included into `screens_defs.cpp` inside its anonymous namespace so they can use
the menu's builders, the live key texts (`g_help*`) and `QueueMenuNav`. Each file keeps its helpers in its own namespace.

- Pictures are `Custom` rows whose callbacks draw with `help_figures.inl` (`HelpFig`): the real frame bar from a letter pattern
  (`FrameBar::Model::FromPattern`, letters F S A R G H B J L, lowercase frozen), colour swatches in the bar's own colours, numbered
  markers, the game's gauge sprites and the shipped input icons. A picture scales with the menu's layout scale, the same as row heights,
  so it never grows past its row.
- `HelpFig::FindRows` / `DrawPreview` can draw a slice of a real menu page without input (`DrawRowPreview` in `screens.cpp`). Help does
  not mirror menu rows a player can open: those previews are hidden (`HelpFig::HideMirror`) and a GO row opens the menu instead. Only
  YOUR KEYS shows the live hotkey rows, as a key reference.
- Every English line has a Japanese entry in `docs/i18n/ja/ja.json`.

### Move list

HELP > MOVES lists the moves of the P1 or P2 character in an offline Practice match, grouped as normals, command normals, throws,
specials, supers, movement and other. Opening a move shows its animation, its hit and hurt boxes, its frame bar strip, its numbers and a
short note. Everything comes from the player's own game files at run time, through the palette editor's loader
(`PaletteEditor::LoadCharacterAssets`); nothing from the game ships with the mod.

- Only moves with a name in `move_notation_tables.h` are listed, minus automatic and internal phases. `include/game/move_list_groups.h`
  sorts them by notation and by the move's class from `assets/movedata`.
- The notation table is shared with the combo string and the mission overlay, which print a label as the input that was
  performed. The list reads like a move reference instead, so it has a table of its own: `MoveList::kMoves` in
  `include/game/move_list_notes.h`, one entry per character, animation table and move ID, with the list row, the version
  inside that row, the group, an optional second heading line and the note. An entry without a row hides the move. A move
  that has no entry falls back to the shared notation.
- One row is one move as a player looks it up. The button versions of a special or a super share a row (`236A/B/C`), and
  so do the follow-ups of a move, written with a leading `~` (`~236A`, `~236A~236B`). Such a row is marked `+`; pressing
  it unfolds its versions as indented rows right below it, each with its own frame data and its own page, and pressing it
  again folds them. Any number of rows can be unfolded at once, and focusing the row itself previews its first version
  with a description of the move as a whole in place of that version's own note (`kRowNotes`, found by row text).
  Versions are ordered plain inputs first, then follow-ups by length. Entries of one character with the same row text and
  group form the row, so two different moves on one input keep apart by the text in front of it (Mio's short and long
  range forms, Mishio's elements).
- A Final Memory row is labelled `FM`. Its input is the second heading line of the info panel, so the list column stays
  short.
- A submenu row whose label does not fit beside its value is drawn without the value (`labelFirst` in
  `Layout::DrawRowDrill`); one that still does not fit also takes the room of the arrow. In the move list that drops the
  frame data from long rows; the info panel still shows it.
- The info panel prints the row, the version, the frame numbers, then facts the preview measured (the frame a projectile
  appears on, how long the opponent stays frozen, effects the move applies) and the note. A total followed by `+` means
  the game ends the move on an event the preview cannot see.
- Roles in the shared table follow the command code, not the animation order: Mayu's three 214B kicks are automatic phases
  (the move picks one by distance, no button is read), her close-range FM is a move of its own (the same command enters it
  directly when the opponent is within 60), and Sayuri's cutter out of blockstun is a player input.
- The list was checked against the game's command code for every character: a row is listed only if some input reaches its
  ID. Rows for IDs that nothing sets were removed (Kanna has no throw, Kaori's generic dash and dash normals, Minagi's second
  set of 236236, air versions behind a ground-only check), and reachable moves without a row were added (Ayu's FM and flight,
  Kanna's flight directions, Mio's long-range flight, UNKNOWN's flight and wake-up burst, Rumi picking the shinai up).
- Mai's 236S, 214S, 412S and 22S never change Mai's own move: the summoned Mini Mai reads the command while it idles and
  switches itself to the attack. Their rows are keyed on the summon's pattern (431, 451, 436, 414); for a row whose pattern
  is 400 or above the preview keeps the character in her idle stance and starts the summon in that pattern where 5S places it.
- A `.pat` frame is 240 bytes: duration in drawn frames, sprite, size and origin, then flags, damage, and ten 16-byte boxes from offset 80.
  Box 0 pushes, boxes 1, 2, 4, 5 and 6 can be hit, boxes 3, 7, 8 and 9 attack.
- A `.pat` duration is in drawn frames; the game multiplies it by 3 when it loads the file and runs patterns in logic steps
  (a duration of 0 still lasts one step). Durations run up to 9999, and many long ones (6666, 1000, 500 ...) are holds that the
  move's code ends on landing, a timer or a counter, so a pattern's file length says little about how long the move lasts.
- The page therefore runs each move and each projectile the way the game does, one logic step at a time, from
  `include/game/move_list_programs.h`: every player move state and character entity handler, translated into a few rules
  (conditions on frame, tick, position, velocity, counters, the owner's position and facing; set, add or multiply a value; skip
  the frame advance) plus what happens at the end of the pattern (return to neutral, disappear, loop, hold, jump to a frame, or
  turn into another state such as falling, landing or dash recovery; counters carry over).
- Each step follows the battle loop: rules, the frame advance, then the rules the game runs inside its frame advance (frame
  jumps, loops and values set on entering a frame, so they land on the same step), the end of the pattern, then velocity added
  to position for objects the engine moves (a player below the ground is put back on it), then the few rules that run after
  movement. A rule that sets the frame to -1 ends the program at once; 9999 hands over to the program's exit state. The game
  has no gravity of its own; every fall comes from a rule.
- Air moves start at the top of the character's neutral jump, dashes are released as early as the code allows, and states that
  only exist after contact (throw success, on-hit follow-ups) take the hit path with the opponent's own reaction time.
  Projectiles that follow, home on or return to their owner read the simulated owner's position each step, and a projectile
  turned the other way is drawn mirrored.
- Throws and grabs connect. The player's rules place a dummy opponent, drawn with Akane's sprites from the game folder, exactly
  where the throw code puts the victim each step (pattern, frame, position, velocity, facing); once the thrower lets go, the
  victim keeps moving by Akane's own reaction code (hit stun, launch, fall, knockdown, wake-up), which runs in the victim's
  own facing and is turned back into the thrower's frame for drawing.
- Moves that only exist after some setup play that setup first and count their frame data from where the move itself starts:
  Nagamori's bowless moves after 236A, Mio's long-range stance moves after the stance switch, Rumi's bare-hand moves after the
  shinai throw, Mai's awakened moves after awakening, Mishio's element moves after 623A. A follow-up to a command throw plays
  the throw first and starts where the game lets it start, with the thrown opponent still in the air: Rumi's bunt as soon
  as she has let go, her swings late in the wait and timed so the strike meets the falling opponent just above the ground.
  The setup tells which row it is playing for through the `goal` variable, the pattern id of the move being shown. Values a
  character passes to its own projectiles (Nagamori's bow commands) are shared through four slots that the character writes
  and the projectile reads.
- When the move ends before its projectile or the thrown opponent, the character goes back to its standing animation.
- Rules take the whiff path with nothing held; random rolls use their expected value. The opponent stands where the dummy
  does, 160 px ahead. A rule that tests the distance to the opponent measures it from whoever runs the rule, the character
  or one of its projectiles, so a dash that attacks on reaching the opponent or a summon that swipes when it gets close does
  so at the dummy. A move whose distance test has not been written as a rule still behaves as if the opponent were far away. Moves and
  projectiles that only end on an outside event (a screen edge, the opponent's reaction to a hit, the hit effects of the
  defender) run up to 4096 steps and are then cut short: 30 steps after the last frame change, or 60 steps after the last
  active frame, and the panel says so.
- Playback runs at 192 steps a second and the timeline shows 3 steps per cell.
- Startup counts drawn frames up to and including the first frame with an attack box. Active is every frame with an attack box, recovery
  is what follows the last one. A move without attack boxes shows its total length. Loops, holds, landing recovery and thrown objects
  are not in one pattern, so those moves run longer in a match than the list says.
- Rumi and Ikumi switch between two pattern files under one character ID, so their list has a row that picks one: Rumi's
  WEAPON row loads `nanase.pat` (SHINAI) or `nanase2.pat` (BARE, after she drops the shinai), Ikumi's FORM row loads `ikumi.pat`
  (NORMAL) or `ikumi2.pat` (GENOCIDE, the form a full blood gauge triggers). Doppel (`exnanase`) is a separate character.
- Doppel's FORM row (NORMAL or GOLD) does not change the file. GOLD is the state her Final Memory leaves her in, and her
  code reads one flag for it: every frame of her normals, dash normals, 214A/B/C, 623A/B/C, jumps, double jumps and dashes
  lasts 2 logic steps less (never under 1), a jump starts at 3.3 instead of 2.7 with gravity 0.06 instead of 0.045 and 0.9
  instead of 0.8 sideways, and dashes and air dashes gain 0.2. The rules read the flag as the `gold` variable and shorten
  their frames through `trim`; throws, 41236 and its chain, and her supers are the same in both forms.
- Bare-handed Rumi can only start IC, 41236A (any button) with its follow-ups, and 236236A/B/C; every other special and super
  checks that she holds the shinai, and 236236 checks that she does not. Her bare-hand pattern file still has 236, 623 and 214
  because a move that throws the shinai finishes in bare-hand mode. `MoveList::StartsInTable` hides what each file cannot start.
- The page is split: the list takes the left 55 percent, the right side previews the focused move (looping animation, boxes,
  numbers, note). Opening a move keeps the preview and puts the timeline, PLAY, FRAME and HITBOXES on the left.
- A move is played as a small world, one logic step at a time, in the battle loop's order: the character, then every object it
  has created, then the dummy opponent, then the hit test, then push collision. Objects are created only by the rules (a spawn
  action with its
  position, relative to the creator or on the stage, and its facing), so bursts, waves, loops and positions picked from the
  stage or the opponent come out the way the code makes them. Random rolls use their expected value; a random offset over
  several copies is spread evenly over its range.
- System effects (sparks, flashes, dust) are rule actions too and play from the game's `system\effect\effect.pat` and
  `effect.dat`. Their pixels index the shared battle palette (entries 175 to 254, filled from `system\object.dat`), and the
  colour key is the first pixel of `object.dat`'s picture. Character and projectile sprites use the same 80 colours above the
  character's own 40, so glows and flashes inside a character's sheet take their colours from `object.dat` too (the stage
  palettes under `system\stage` at those entries belong to the character select screen). An effect animates once per drawn frame, never freezes, and is
  removed after its last frame. Some effect types scatter particles on their first frame (the hit spark, the super flash ring,
  dust and debris) and some particles move by their own small rule (a burst in a random direction, a fan, a ring, falling
  debris that bounces); the preview repeats those rules with a fixed random seed so a move looks the same every time.
- Every object carries the draw settings of its spawn: a layer, a blend mode, and whether its position is on the screen or on
  the stage. Layer 0 is drawn behind the characters and layer 1 in front; effects also have layers 2 and 3 on top. Blend 0
  copies the sprite, 1 mixes it half and half with what is behind it, 2 adds it (glows, flashes, most projectiles), and an
  effect with a higher value is not drawn. The preview draws in the game's order: effects on layer 0, the character's objects
  on layer 0, the opponent, the character, objects on layer 1, effects on layers 1 to 3. Boxes are drawn in a second pass on top
  of every sprite. Objects placed on the screen (the full-screen text of Nagamori's FM) follow a camera centred between the
  two characters. These settings were read from every spawn site in the character code: the template the code fills before each
  spawn keeps its values within one state, so a spawn inherits what an earlier spawn in the same state set.
- An object can change its own blend or layer later, so both are stored per step. Four cases are followed: a projectile that
  turns into another animation (food bursting into an explosion switches to additive), one that changes blend on a fixed
  frame of its animation (most fade to half before they vanish), one that fades after a number of ticks in a frame, and one
  that changes on first touching the ground (Rumi's shinai pieces, Nayuki's jam, UNKNOWN's bouncing shards). Changes that
  depend on the owner's frame, on the opponent or on a private counter are not followed.
- A character leaves afterimages where its move code starts a trail: the game keeps the last 60 drawn-frame poses and draws
  three of them half transparent behind the character, spaced by the trail's length, and lets them run out over three more
  spacings when the move changes. The preview rebuilds that from the simulated poses.
- UNKNOWN draws herself half transparent, additive or as a see-through distortion in her dashes, dash normals and air 236.
  On the preview's plain background the distortion shows nothing, so she vanishes for those frames while her boxes stay.
- While a character's own super flash timer runs, its own objects stand still too, except those spawned to ignore it.
- A character in the air is drawn one pixel higher than its position, as the game does.
- A character's super flash timer freezes the opponent and everything the opponent owns while it is above zero; it counts down
  once per step. Super flashes, Nagamori's FM time stop (held at 1200 steps) and Akiko's slow (the timer set every second
  step) all work this way, and the panel shows how long the opponent stays frozen. Other lasting effects (curses, RF drain,
  awakenings) are status actions with a short line in the panel.
- With DUMMY on, Akane stands where the move's first active box (or its projectile's) reaches, and attacks are tested against
  her the way the engine does it: attack boxes against hurt boxes, edges included; a hit needs the attacker's hit latch at 0
  and hits left, which only the move's own code sets and clears (the latch also clears when the attacker changes state). A
  hit freezes the attacker and the dummy for the frame's two hitstop values, picks her reaction from the frame's ground or air
  force value or from the hit class bits, and gives her the frame's knockback; her own reaction code moves her from there.
  After the hit test of every step the two push boxes (box 0 of each current frame) are compared the way the engine does it:
  when they overlap, the character and the dummy each move half of the overlap apart, and the character takes all of it once
  the dummy is against the stage edge. So a dash or a lunge shoves her along instead of ending inside her, and frames with an
  empty push box pass through. If the two would already overlap at the start she is placed that much further away, and once
  the move has ended only she moves.
  Hit stop shows as frozen cells on the timeline. Frame data always comes from the run without the dummy.
- Frames with flags2 bit 0x20 are strike invulnerable: like the in-match box display, the preview draws no hurt boxes on them,
  and the timeline marks them the way the in-match frame bar does.
- Sprites are uploaded once per character into a texture cache (character, dummy and effect sheets) that is freed on a device reset or when the character changes.
- Notes are one or two lines per move and version, at most 90 characters, summarised from the community move references:
  what the move is and what it is for, in the words players use. They live beside the rows in
  `include/game/move_list_notes.h`, with Japanese entries in `ja.json`. Times in the effect lines are in drawn frames or
  seconds.

### Game sprites in the menu

The HP, METER and RF rows and the character gauge rows draw the game's own sprites, read from the game folder when the page first shows them
(`src/gui/custom_menu/hud_gauge.cpp`). A missing or unreadable file leaves a plain bar.

- `system\object.dat` is the HUD sheet: one byte palette count, a BGR palette, 16-bit width and height, then 8-bit rows stored bottom-up.
  Palette index 0 is transparent.
- A character's `.pat` starts with a 32-bit pattern count. Each pattern has four 32-bit fields (id, two unused here, frame count in the low
  byte) followed by 240-byte frames that begin with duration, surface index, width and height. Gauge art uses patterns 38 to 44.
- A character's `.dat` starts like the HUD sheet's palette, followed by surfaces in order: 16-bit width and height, then run-length rows from
  the top. A byte up to 128 sets the colour and emits one pixel; a larger byte emits that many minus 128 more of the same colour. Indices
  below 40 use the character's palette, the rest use the HUD sheet's palette shifted by 40. The first pixel of the first surface is the
  transparent colour.
- Surfaces have no index table, so reaching a gauge sprite means decoding every surface before it. That happens once per character.
- Textures hold the sprites doubled. The renderer filters linearly, and a whole number of texels per menu pixel keeps pixel art sharp.
- The RF row fills linearly so the drag knob sits on the fill's end. The game itself laps that gauge twice, blue to 500 and red over it.

- `HudGauge::Size` is the bar without its frame, in menu pixels.
- A character gauge (`HudGauge::CharGauge`) is drawn as the game draws it: a 74x16 frame with its caption,
  and a fill line at the frame's hotspot. In the menu the sprite is 148x32 pixels (`kCharGaugeW`,
  `kCharGaugeH`). `folder` is both the character folder and the file stem. `fullFrame` is a frame shown
  without a fill at the maximum, or 0 for none. `pips` is Ikumi's gauge: 8 pips at an 8 px pitch, coloured by
  level, with `aux` as progress from 0 to 99.
- An `IntSlider` row with a `gauge` draws the character's own gauge sprite instead of the plain track.
  `gaugeAux` feeds it a second value, which is Ikumi's progress to the next blood pip.

- The HUD sheet is 320 pixels wide and every bar sits in its rows 0 to 175, so only those 176 rows are uploaded. `kSprites` (`hud_gauge.cpp`) describes the left-anchored (P2) half of each bar in sheet pixels, together with its on-screen scale and its maximum value.
- The bars animate the way the game's do. `Draw` counts steps at 60 a second: the meter and RF pulses advance every 18 steps of a 90-step cycle, and the low-HP flash alternates every 18 steps of 36. The HP bar flashes below a third.
- Character gauge patterns 38 to 44 get one 152x32 slot each, the doubled sprite of at most 76x16, stacked top to bottom in one 256x256 texture.
- A character gauge's fill sits at the frame sprite's hotspot (4,4). Ikumi's pips start one pixel further in (`CharFillRect`). Their colour steps at 3 and 6 pips (patterns 39, 40, 41), and pattern 38 is the part-filled next pip.
- The rows that show these gauges (`kGauge*` in `screens_defs.cpp`) describe each one as the game draws it: character folder, frame pattern, fill pattern, the lit frame shown at the maximum, and whether it is made of pips.

## Missions and tutorials

This code is experimental and not in release builds. It only compiles with
`-DEFZ_ENABLE_EXPERIMENTAL_TRIAL_TUTORIAL=ON`, which also adds the title-screen
Practice patch.

Missions are JSON packs under `assets/missions/`. The data model and
serializer (with migrations for older pack formats) are
`src/game/mission/mission_data.cpp`; authoring/publish transactions are
`mission_authoring.cpp`; the recorder (which captures a real replay plus
an entity trace) and the strict runner are `mission_engine.cpp`
(`RecorderCapture`, `TickRun`). Tutorial sessions
(`src/game/mission/tutorial_session.cpp`) are lesson state machines that
grade tasks - sequences, contacts, goal states - against the same engine
snapshot, with their own pause menu, pages, and dummy control.

### Grading

- Contact grading trusts the collision resolvers, not sampled state. A latch or a life drop alone stays unclassified, and an unclassified contact never clears a strict requirement.
- State-sensitive contacts such as OTG, or an armor-breaking hit, use the defender state sampled inside the resolver. By the next snapshot the victim is already in hitstun.
- EFZ can reset an expired combo and apply a meaty hit in one resolver call, so the counter goes straight from N to a smaller positive number. A restart is accepted only when damage, hit reaction and hit branch agree.
- A same-ID rewind counts as a new action only at the animation head with a consumed button, because looping animations such as air IC float rewind too.
- Recorded multi-hit steps are route requirements: one hit is enough once the route continues, because the contacts a move lands can vary. Damage is compared per step because hit variants share a move ID and differ by thousands, while proration stays within a few hundred.
- While a combo is alive, EFZ's own continuation window governs; `maxGap` applies only after a combo end, and `maxDelay` only to armed delayed hits.

- `ClassifyDirect` (`include/game/mission/contact_event.h`) returns Throw or Guard Point only for the exact resolver branch. Armor, counter and Guard Point paths the evidence can't tell apart stay Unknown.
- Projectile contacts come from the entity-to-player resolver. The entity's own state latch is also written by character scripts, so it counts only together with a side effect that the resolver call itself produced.
- A recorded step with `directContact` binds Land, Hits and Connect to the exact direct player resolver, and a projectile contact can never satisfy it. Without the flag the step keeps the older aggregate adapter: the combo counter, plus a sampled edge of the hit-state latch for Connect. That edge may satisfy Connect and nothing else; typed predicates never reuse it. Projectile obligations go through `entityContacts`, never through this flag.
- A tutorial task with `fromMoveIds` is credited only when the move instance starts directly out of one of the listed sampled states. "A happened, then B happened later" is not a cancel.
- A `dummyState` qualifier is checked on the same sample that satisfies the task's primary requirement. For direct contacts, explicit move IDs are compared with the defender's move sampled before the contact.
- An `action_absence` window that ends on `grounded` closes only when P1 is actionable and at y >= 0, because `IsActionable` also counts an airborne fall.
- Akiko's 41236A/B/C is one authored input and one recipe step, but two consecutive move IDs: startup 263/265/267, then the automatic hit phase 264/266/268 (`AkikoVacuumHitPhase`, `include/game/mission/mission_sequence_policy.h`).
- Akiko's clean hits are positional and are not driven by her bullet cycle. `ClassifyAkikoCleanHit` (`src/game/mission/mission_engine.cpp`) takes the Y difference between the players at the last hit of 623 (move 259 for A/B, 254 for C): for C, between 47 and 53 is a full clean hit and between 40 and 60 a partial one; for A/B, between 32 and 48 is a clean hit.

#### The contact journal

The resolver hooks publish contacts into `Contact::Journal` (`include/game/mission/contact_event.h`), a fixed ring with one writer and many readers. Every payload member is atomic, so a versioned slot read stays race-free even when a game update wraps the ring while the monitor thread is copying a batch. A slot's version is odd while the writer owns it and even once it is published. `Publish` advances the public watermark only after the slot is complete: a reader that found an odd slot below the watermark would report an overflow, advance its cursor and lose that event for good.

### Projectiles

Projectile hits run in a schedule beside the linear step list, because a projectile can keep hitting while later normals are performed. Ring slots are reused and the contact journal has no generation field, so identity is slot plus a generation counted from observed
dead-to-live transitions. A contact grades only against the nearest preceding lifecycle of that entity.

Timing is never treated as causality: two actions active at spawn are ambiguous even with the same move ID. Flexible fanout, for interchangeable children that may connect in any subset, is curated per move rather than inferred. Rumi's 214C is deliberately excluded,
because its four random volleys can't be told apart by slot and generation. PAT's attack flag doesn't mean an entity phase will hit, so the catalog's lifecycle disposition decides that.

- Mai's command origins (`kOrigins`, `include/game/mission/entity_command_origin_policy.h`) normally make contact with the activation pattern itself, in the same slot and generation, reached by a morph from the root #401. One cross-slot relationship is curated: for (J.)412S the bound #401 -> #436 controller spawns a separate #454 hit child. Nothing else is generalized from timing, adjacency or family labels.
- Flexible fanout is a list of curated exceptions (`include/game/mission/mission_entity_fanout_policy.h`). Persistent traps, summons, deterministic multi-hit phases and successive casts keep their exact producer obligations.
- `LookupExactProducerSemantic` (`include/game/mission/entity_notation_tables.h`) never falls back to a wildcard row. That is what separates a setter the catalog proves from a move that merely was active at spawn time. The generated catalog is the authority; `kLegacySemanticNotes` stays because older mission JSON contains those generated strings, which are recognized during migration and used as a fallback for patterns outside the manifest.
- `MoveData::IsKnownEntityPattern` is a metadata query only. Ring-event capture never gates on it: an unknown pattern at 400 or above still has to be captured.
- The recorder and strict playback share one bounded lifecycle budget, `kTraceEventCapacity` (4096, `include/game/mission/recorder_entity_trace.h`), so a take that fits the authoring trace stays replayable.
- The tutorial's `projectile_interception` contract is curated, not generic entity contact: it observes the lifetime edge of Sayuri's #401 while Shiori's shield #423 is alive, and the runtime preflight rejects every other pair.

#### Schedule gates and resets

An entity objective opens behind a direct-step barrier. Contact ordinals are one-based: a positive ordinal opens immediately after that committed contact of the step, and -1 is the older whole-step contract. Due barriers within one step are ordered action start (0), contacts 1..N, then whole-step completion (-1); `DueContactSortRank` (`include/game/mission/mission_entity_schedule_policy.h`) uses that order for validation only.

Strict schedules (marker version 3) bind their generations to the restored world, so a value-only reset destroys the identity baseline (`RequiresRestoreBoundReset`). `Runner::Reset` is therefore a logical-only retry for version 1 and 2 schedules, and a strict schedule needs `RequestBaselineRestore`. After a manual state load during a run the world has already been replaced, so `NotifyStateLoaded` can safely reset the lineage through `Runner::ResetAfterWorldRestore`; the public `Reset` cannot.

#### Contact phase bridges

A projectile can enter and leave a contact phase between two samples, so the sampled lifecycle endpoints don't always include the pattern the resolver reported. `include/game/mission/entity_contact_phase_bridge_policy.h` lists the accepted cases as literal tuples: resource, sampled prior pattern, sampled current pattern and exact contact pattern. It is not a family graph, and a tuple that isn't listed is not bridged.

- The table only classifies patterns. Callers still have to prove the same slot and generation, the same closed sample, the action boundary and a complete contact journal. `SnowbunnyTransitionPolicy::ClassifyBridge` is the same lookup with the resource fixed to "nayukib".
- The "minagi" rows include Michiru's attack PATs, which can be entered and retired between endpoint samples.
- Shiori's fan can update several times before a sample; only #441 and #444 are accepted as its contact phases.
- A bridge proves which PAT owns the contact, not that the sampled destination can be dropped. `CanSuppressSampledEndpointObjective` omits an endpoint objective only when the catalog confirms it is post-contact recovery.

### Recording and data

- One recording is one authored take. A dropped combo becomes an explicit setup boundary rather than a retry timeout, committed only once a later step proves it was intentional.
- The recorder's clock excludes freezes, so measured gaps use the same clock the runner grades with.
- Publishing is transactional. Files are staged beside their destinations and the mission file is the commit marker, so an exit partway can't expose a partial mission.
- Migration reads older files in memory and never rewrites them. Field absence is a distinct state, so an old file isn't confused with a recording that proved no single setter.
- An embedded start state is a Revival savestate image, but heap pointers, sound IDs and other runtime-owned ranges keep the current session's bytes, because another session's would crash or play the wrong sounds. A mission with an embedded state never falls back to value-level setup, which would rebuild a different starting position.
- The on-screen recipe is presentation only: it can fold rows but never changes what is graded. Counts show the authored minimum, because showing the maximum would suggest every possible projectile must connect.

- Mission recording reads attack-button presses from a journal the poll hook fills
  (`include/input/input_poll_attack_edge_journal.h`): the rising edges of the attack buttons, each with its
  poll serial, in a bounded single-producer, single-consumer queue. The input hook is the only producer and
  mission recording the only consumer. Callers supply the drain storage, so neither side allocates or locks.
- A full journal drops the newest edge, and the next drain reports how many were dropped. `Reset` belongs to
  the consumer or a boundary owner. It discards the events before the cursor it read, so an edge that races
  in after that stays visible and a boundary can't erase it. The input hook owns the monotonic serials.
- `ConsumeInputPollAttackEdges` and `ConsumeInputPollAttackEdgeBatch` merge the queued events into one mask.
  Recording uses the ordered drain instead.

- `LegacyLifecycleMigrationEvidence` (`include/game/mission/mission_entity_review_policy.h`) is authoring evidence, not a runtime contract. Its defaults reject promotion, so a partial or older sidecar can't silently make a recording playable.
- The semantic source of an entity contact is a persisted tri-state (`include/game/mission/mission_semantic_source_policy.h`): -2 for a file older than the field, -1 for explicitly unresolved, otherwise an exact action and move pair. -2 means the field is absent and is never serialized, and -1 is never written as -2, because the recipe would then fold a later identical setter over it.
- The serializer always writes `allowPartialHits` for direct multi-hit steps, even when it is false. Migration reads a missing key as the flexible policy, so leaving false out would loosen a strict step.
- Older recordings stored a DirectSound buffer index in `bgm`. With no `bgmKind` marker, a value in a generated `recorded_*` file, or any value above 32, is read as a buffer index and becomes -1. Logical tracks are 0..32 and 150 means OFF.
- The recorder ages the motion token from the tick it changed from 99 to a value, not from its level, because the token can stay set for a whole move.
- Recorder timeline ownership is updated in one place only, `ObserveOrderedDirectRecorderContact`, in global resolver-sequence order.
- `RecordedGapAllowance` (`include/game/mission/mission_sequence_policy.h`) works in 192 Hz ticks: twice the observed gap plus one 60-tick fail window, capped at 5760 ticks (30 seconds).
- A tick counts as frozen when either player has superflash or contact hit stop. IC superflash doesn't reliably show in the superflash counter, so IC move IDs 167 (ground) and 171 (air) count as frozen too.
- `MoveData` loads its tables from `MOVEDATA` resources by upper-cased profile name, because the resource compiler stores named resources in uppercase. Rumi ("nanase") and Ikumi swap to an alternate `.pat` table at run time without changing character ID, so the "nanase2" and "ikumi2" profiles are merged in. `GetClass` is that merged metadata, not proof of which table is active on a given tick.

#### Setup and the embedded start state

- `Setup::Apply` (`src/game/mission/mission_setup.cpp`) hotswaps to the mission's characters, stage and BGM. With `applyValues=false` it stops there and writes no values, because an embedded savestate restore supplies them.
- A reload that stops being busy doesn't prove the requested match was created. Only the matching completion receipt releases value writes or a state restore (`DecideSettle`, `include/game/mission/mission_setup.h`).
- Character-specific setup keys go through `Classify`. An unknown key fails setup instead of being ignored. Rumi's "barehanded" needs her to be actionable; every other value is a direct memory write.
- The runner's startup restore waits for the Practice controller pointer. `PracticeTick` republishes the controller about 200 ms into Match, and a restore racing that would leave a dead mission.
- `StateDump::Capture` and `Restore` (`src/game/mission/mission_state_dump.cpp`) go through Revival's single manual save slot. `Restore` needs the Match phase, idle hotswap and setup, and characters that already match the dump, so the caller hotswaps first.
- The buffer image has a fixed region order: F-key latch, battle context, context tail, game state, P1, P2, palette, tail (`RegionLayout`).
- The F-key latch is always restored as zero, because a stale latch eats the next F5 to F8 press.
- DirectSound IDs are handed out in session load order, which is why the system sound table, the BGM buffer ID and each character's sound bank keep the current session's values.
- Rumi's stance swap exchanges her animation-table and collision-table pointers, so those fields keep the current bytes as well.
- Each entity ring slot caches its animation-table pointer. The game sets it once at load and never on spawn, so a pointer from another session crashes the entity hitbox calculation.
- A retry from the mission pause menu goes through the runner's own baseline, never the raw Revival slot, which may hold the player's state or one from an earlier session.
- The savestate hook calls `Engine::NotifyStateLoaded` after any Revival state restore. The runner filters out its own auto-retry loads there.

#### Paths

- `ValidateSafeComponent` (`include/game/mission/mission_authoring.h`) is only for generated authoring file names. It rejects paths, traversal, control and non-ASCII bytes, trailing dots or spaces, and device names.
- Read-only pack scenarios use `ResolveScenarioMissionPath`. Nested folders are allowed, but the canonical target has to stay below the pack folder, including through junctions and symlinks, and only an existing regular `.json` file succeeds.
- Authoring changes require the pack folder to be an immediate child of the missions root after canonicalization, which rejects forged paths and junctions.
- The pack manifest is replaced by rename from a staged file, so the known-good manifest is never opened with truncation.

### Input ownership in missions

From choosing a mission until the player takes over, one zero-input owner holds P1 with no release frame in between, because a stray poll would land in the baseline. Closing any frozen surface goes through a neutral gate, or the button that closed it would become a jump or attack on the first live poll.
Releases are ordered so the mistake is always over-suppression. The snapshot is thrown away before any restore, because a restore can change the world and still report failure.

A tutorial takes exclusive leases, each identified by a token:

- **P2 control** (`AcquireTutorialP2Control`): while it is held, legacy auto-actions can neither seize nor
  restore P2 control. Release is idempotent and restores the flags only if the same battle objects still
  exist.
- **Immediate input** (`ImmediateInput::AcquireTutorialLease`): regular `Set`, `PressFor` and `Clear` calls
  for that player are ignored while it is held.
- **Motion queue** (`AcquireTutorialMotionQueue`): auto-actions can't replace the leased queue.
- **Buffer freeze** (`AcquireTutorialBufferFreeze`): acquisition fails rather than stopping an existing
  freeze, other starts are rejected while it is held, and stop and release act only on the matching token.
  Ordinary callers use `StopBufferFreezing`, which will not tear down a tutorial-owned freeze;
  `StopBufferFreezingIgnoringTutorialLease` is the internal token-validated path.

The startup owner of P1 (`SetP1StartupNeutralGate`) survives character-select cleanup and a savestate
restore. It stays active until the runner baseline is ready and the tutorial owns its input.

- A title launch publishes the selected path and the parsed mission together, and they are consumed and cleared together, under one mutex (`g_pendingLoadMx`, `src/game/mission/mission_engine.cpp`). The file is never reopened at match entry, and a half-published state fails visibly instead of loading (`DecideConsume`).
- During the recorder's count-in the P1 zero-poll override is reasserted every tick, so no physical P1 poll reaches EFZ before the synchronized start.
- The recorder releases its physical pause after the menu close transaction rather than waiting for neutral polls. EFZ's Practice pause doesn't advance input polls, so that wait would deadlock, and the zero-input lease still suppresses the held button (`RecorderPhysicalPauseReleaseReady`).
- A teaching surface isn't navigated until the physical pause has been observed. Polling still updates the latches meanwhile, so a confirm held while the pause is being acquired can't fire when it becomes valid.
- `DemoSuspended` blocks menu commands even after `Demo::IsActive()` goes false: the restore result must be consumed and the freeze and neutral acquired first (`SessionMenuAllowed`).
- When a demo restore returns to a task, the tutorial acknowledges it, which releases the demo's neutral hold, before it arms the task. In the other order the release would clobber the new owner.
- The mission pause menu's `Toggle` is debounced (250 ms), because the ESC hook and the hotkey thread can both deliver the same press. Escape stays with `input_handler`'s `Toggle` route; consuming it in the menu's own poll would race open and close between the two polling threads. If the owning session ends underneath the menu, the menu closes itself so no freeze is left stuck.

While the recorder or playback owns the world (`Mission::Engine::IsPracticeAutomationSuppressed`), the frame monitor skips the
persistent Practice helpers: dummy auto-block, auto-actions, auto-jump, auto-airtech, Doppel tech, Sayuri's counter and
Continuous Recovery.

A demonstration owns P1's poll. While one plays, the hotkey monitor (`MonitorKeys`, `src/input/input_handler.cpp`) lets only Escape and the configured Menu action through, and both cancel the demonstration.

### Tutorial dummies

- Idle, block and RG episodes leave P2 under native CPU control, because forcing human control injects neutral every sub-tick and bypasses the native block processor. Only attack scripts drive P2 by injection.
- Wakeup attacks are a config lease over the native auto-action wake path, because injecting on the wake edge is always frames late.
- Dummy specials are frozen into the buffer with their full motion, or only the button lands (236A becomes 5A), and released once recognized so they fire once.
- Settings an episode changes are restored only if they still hold the episode's value, so a change the player makes during a lesson wins.
- Hit-confirm variants use a shuffled assignment that stays the same across retries, so a failed attempt can't change the answer.

- Tutorial P2 input always goes through the poll hook with EFZ's original processor running
  (`TutorialP2Route`), because that processor owns command and dash recognition and the character update. A
  bypass route is never valid.
- A trigger normal may share a tutorial P2 lease only while that lease is neutral. An actionable normal
  waits, and a dash normal that had to land on an exact tick is retired instead of firing late.

- Episode kinds: `idle` is a neutral P2 with guard automation off. `guard` is native auto-block in a fixed stance taken from `clip`, so the wrong stance opens it up; the stance comes from EFZ's own Practice stance setting, with no synthetic P2 direction. `block_answer` and `rg_answer` are a guard lease plus one injected action on its edge.
- `action` is preferred over `clip`: a motion name such as 5A, j.C or 236A that the dummy performs by input injection, after closing distance according to `approach`. When `expectedMoveIds` is present, a different attack, such as a failed special that came out as 5C, can't complete the episode.
- `telegraph: "jump"` makes the dummy hop in place before its opener. It is valid only on `taskArmed` macro episodes with an authored opener.
- `start` decides when an episode fires: `taskArmed` loops immediately, `playerState` fires `reactDelay` ticks after the learner's move matches `predicate` (for example `p1move:309`), and `trigger` fires on an auto-action trigger edge.
- `variants` picks one lease-only kind (idle, block or rg) at random per episode lease, and `kind` must be in the pool. Cue text has to be variant-neutral so it doesn't leak the pick. Episodes sharing a non-empty `variantGroup` are dealt from a shuffle without replacement, so a hidden hit-confirm pair is guaranteed one hit and one block.
- A script step with an action injects its move, during the previous move's cancel window when `cancel` is set. A gap step (`gapTicks` above 0, no action) is an authored pause that task contracts can bind to. `waitTicks` counts non-frozen ticks: a cancel step waits after the preceding action is acknowledged, an ordinary step after its own action resolves.
- A scripted input never advances while the world is frozen.
- For first-frame wakeup actions the tutorial only configures and observes the auto-action pre-buffer. It must not lease P2 control or the motion, immediate or freeze writers for them (`UsesNativeWakeProducer`, `include/game/mission/tutorial_episode_policy.h`).

- A tutorial lease on P2 supersedes an auto-action normal in flight. `AcquireTutorialP2Control` (`src/game/auto_action.cpp`) cancels it
  through the normal consumer lock before the AI flag changes, so a write after AI generation can't race the new owner. On release, a
  scoped wake normal's transaction is ended before the saved controller is restored. Once online, the teardown writes no controller state,
  because netplay has set up human control by then.

- A tutorial lease on P2 still runs EFZ's native input processor (`HookedProcessCharacterInput`). The native processor is what advances the history head and recognizes commands; bypassing it leaves a perfectly valid 66 pattern in the buffer that never becomes a dash.

### Title-screen submenu

The submenu coexists with InGameNetplay by leaving the title menu count, wrap bounds, geometry, jump table and vtable unpatched; it enters through a jump patch on the Practice case and a MinHook on the title update, so the detours compose in either install order. Its artwork loads into a private surface, so
it never competes over `title_ob.dat`. Starting Practice copies the vanilla case including its blocking fade, because skipping the fade starts the match BGM about a second late.

`PracticeMenu::Render::ApplyPalette` has to run on every entry into the submenu. Leaving it restores the
vanilla palette, and a re-entry without re-applying draws garbled glyphs.

The addresses in `include/game/practice_menu/efz_title.h` are virtual addresses of vanilla efz.exe, whose
image base is fixed at 0x00400000 with relocations stripped. EfzRevival hooks that executable without
relocating it, and `Resolve()` still rebases against the live module base.

### Tutorial sessions

A session (`include/game/mission/tutorial_session.h`) is always in one phase:

| Phase | Meaning |
| --- | --- |
| `Preparing` | Runner setup or baseline isn't ready; no visible controls |
| `Intro` | Reading pages; frozen, no attempt can start |
| `ConfirmExit` | Cancel on page 1: RETURN TO LESSONS?; frozen |
| `NeutralGate` | Release to neutral before a task is armed |
| `TaskActive` | Combat task armed; gameplay input is live |
| `Choice` | Choice task; frozen, navigable by controller |
| `Feedback` | Success or failure line before the checkpoint restore |
| `Review` | Re-reading pages mid-lesson; frozen, returns to the task |
| `DemoSuspended` | A demonstration owns input and presentation; returns through neutral |
| `Complete` | LESSON COMPLETE menu; frozen |
| `Error` | Checkpoint or setup failure; frozen until restart or return |

A lesson's `requires` list is exhaustive. An entry the build doesn't support makes the lesson unavailable in the browser; it is never approximated. The capabilities (`src/game/mission/tutorial_support.cpp`):

| Capability | What it promises |
| --- | --- |
| `coherent_state` | Gauge and state goal predicates: sp, rf, guard and hp thresholds |
| `juggle_state` | Exact untech counter and launched or airtech state goals |
| `dummy_script` | The dummy (P2) receives injected inputs while a task is active |
| `input_commit_mapping` | A consumed attack edge is bound to the move instance it produced |
| `block_state` | A pinned direct strike, verified by the defender entering blockstun |
| `rg_state` | A pinned strike, verified by a fresh defender RG entry edge (168/169/170) |
| `task_state_seeds` | Per-task rf, blueIC, meter and hp baseline, applied on arm and re-arm |
| `wakeup_state` | The `afterWake` window over the groundtech to actionable edge |
| `dummy_state` | A same-sample dummy state qualifier: airborne, downed, airtech, launched or blockstun |
| `whiff_window` | A punish window after a dummy attack the episode knows about misses |
| `action_absence` | Succeed by not acting inside an authored window |
| `result_comparison` | A sensed metric of this attempt against an earlier task's: a card, and optionally a gate |
| `combo_lifecycle` | The `endsCombo` boundary: metrics cover the combo up to its end edge |
| `branch_on_outcome` | The starter is classified as hit or block and the matching continuation is demanded |
| `episode_script` | Scripted multi-action dummy strings with authored gaps |
| `episode_telegraph` | A neutral hop as a tell before a dash-normal opener, for reactable drills |
| `rf_lock` | A session-long RF freeze at the authored player and dummy rf |
| `cancel_transition` | The destination action must start directly out of an authored source move |
| `projectile_interception` | Curated: Shiori's shield #423 against Sayuri's projectile #401 |
| `flicker_ic` | Curated: Sayuri's 236A #401 into a Red IC transition |
| `otg_contact` | Strict resolver event: the target was downed before a direct hit |
| `direct_contact_state` | Strict direct hit plus the exact defender move before contact |
| `guard_point_contact` | Curated: Misaki 66B against Ayu 6C, exact resolver branch |

Some task contracts need more than their field names say:

- A task state seed is a per-task baseline. It is applied when the task becomes live and applied again on every checkpoint restore.
- `action_absence` succeeds by not acting between its start and end conditions. A new forbidden P1 action fails it, an attack animation inherited from before the window is ignored, and it can't be mixed with move, sequence or goal contracts.
- `result_comparison` without `compareOp` is only a feedback card. With it, the task needs metric(this task) `<op>` metric(`compareVs`) at completion.

A page's `showHud` names what stays visible. Besides whole bands and single elements there are groups: `life` is the life bars, round marks and the centre FPS readout; `final_memory` is P1 Life plus P1 SP, the two conditions for the last-resort super; `meter_states` contrasts P1's one-level red meter with P2's multi-level light-blue one; `rf_states` contrasts P1's red RF with P2's light-blue RF. EFZ draws at 320x240 and enlarges nearest-neighbour onto the 640x480 canvas these rectangles use, and `PageBackdropDim` (`include/game/mission/tutorial_layout_policy.h`) leaves an eight-pixel gap in the middle so page chrome stays clear of the native HUD bands.

A page with a juggle focus stages a hit reaction on P2 behind the page's pause, so the native juggle gauge can be shown and outlined:

- Nothing synthetic is staged until the battle update that crossed the pause has completed, and after a refresh the in-flight battle call is quiesced before any player field is touched.
- A staged reaction needs two battle calls after the thaw before EFZ publishes its animation. Monitor ticks don't count, because they continue at 192 Hz while Practice is paused.
- The completed-batch counter may legitimately be one call behind the start batch. The comparison is a signed difference, because a raw unsigned compare would turn that -1 into `UINT_MAX` and finish immediately (`JugglePreviewRefreshComplete`).
- The outline mirrors EFZ's own HUD routine: the player's position doubles become integer native pixels before the camera offsets are added, and the one-pixel rows widen a left-facing gauge by two pixels.

### Mission threads and drawing

- Everything that decides runs on the frame-monitor thread. `Engine::Tick` consumes the recorder commands (`Arm`, `Advance`, `Retake`, `Cancel`) there, calls a tutorial session's `Tick` in place of `TickRun`, and the pause menu polls its input in its own `Tick`.
- Every `WantsDraw` and `Draw` runs on the render thread, once per EndScene. `Render::WantsDraw` is a lock-free hint that there is a reason to draw; `Draw` performs the coherent gate itself. Its `ox`, `oy` and `scale` map the 640x480 virtual space into the render target's inner 4:3 area.
- `PrewarmIcons` is render-thread only and decodes the input icons ahead of the first rich-text draw.
- The tutorial's `Draw` never blocks EndScene on the session mutex: it try-locks, and on failure draws the last snapshot again. That snapshot cache lives in an explicit Win32 TLS slot, since the XP build has no PE TLS directory for C++ `thread_local`, and `ReleaseRenderThreadState` frees it once the EndScene hook is detached.
- Font-atlas rebuilds recycle `ImFont` addresses, so every font-dependent cache key in `src/game/mission/mission_render.cpp` carries a generation.
- Rich text is drawn in two passes, text first and icon images second, because alternating the two textures costs a draw call per piece.

- The title detours guard their bodies with `__try`. A function that uses `__try` can't hold C++ objects that need unwinding
  (compiler error C2712), so string building stays inside the `Log` helper's own frame, and `PopulateMissionEntries` is a
  separate function that the guarded detour only calls. `PracticeMenu_EnterFromCase` runs inside the game's title update, so it
  only resets state and is guarded the same way.
- The vanilla title render draws and presents in one call. While the submenu is up the mod presents the frame itself and blits
  only the background surface (+1076), without the vanilla menu; otherwise the last vanilla frame would stay frozen on screen.
- The submenu palette is applied after `DrawBackground`, because setting the palette before a frame's first blit disrupts the
  blit target.
- `title_ob2.dat` stores its palette colour count in byte 0. Exactly that many colours are loaded at palette index 193, at most
  62, and 56 when the count can't be read.
- `LaunchPractice` restores the vanilla palette before the fade. The fade re-renders from the title's own object surface
  (+1080) at each step, so the submenu's palette entries from 193 up would fade out in the wrong colours.
- Launching a mission directly returns 2 from the title update, the native route into Loading, and a one-shot Loading hook
  supplies the fighter objects. A normal launch returns 1.
- `UnpatchPracticeCase` only closes admission on the Practice case. Putting the bytes back belongs to the native owner's
  continuation, so the detour code, the accepted bypass and its resources stay until the registry drains the site.

## Online safety and cross-mod cooperation

- `include/utils/efz_netplay_state.h` describes the state that InGameNetplay
  publishes through its `EFZNetplay_GetState` export. The moment an online
  session is live, injected inputs, training hotkeys, and risky patches are
  refused - most of that policy is enforced centrally in
  `src/utils/utilities.cpp` so no feature can forget it.
- Entering that suspend is immediate. Leaving it is not: a failed export read
  with the netplay mod loaded keeps the last known state, and when only Revival's
  own online state is available it takes three offline polls in a row
  (`RefreshNetplayRuntimeState` in `src/utils/network.cpp`).
- The overlay reset contract
  ([displaymanager-reset-contract.md](displaymanager-reset-contract.md))
  lets EfzDisplayManager reset the Direct3D device without destroying this
  mod's ImGui backend; the export is `EFZ_QueryOverlayResetApiV1`
  (`include/compat/overlay_reset_api.h`), and other mods can draw through
  this overlay via `EFZ_RegisterOverlayRenderer` (`src/gui/overlay_api.cpp`).

`EFZ_QueryOverlayResetApiV1` is exported without decoration. MSVC x86 would otherwise export the C symbol with its leading
underscore, so `overlay_reset_api.h` adds a linker alias.

### Netplay suspend

Suspend drains the current Practice writers before publishing the online
boundary. The monitor and battle callback share the P2 control mutex; retirement also drains the input buffer worker and
restores owned state. Suspend selects native hook routing directly before
cleanup; it has no audio subsystem dependency. The monitor releases that
mutex while parked or sleeping. On exit, resets run while online mode is still published, then
only offline frontend callbacks reopen. A new Practice battle opens its
own gameplay callbacks.

InGameNetplay calls `EFZ_TM_PrepareNetplayV1` before native online session
initialization or adoption. Starting a background host listener alone does
not retire the current Practice session. The call retires Practice synchronously and holds a pending
handoff until the producer publishes the resulting state and calls
`EFZ_TM_FinishNetplayPrepareV1`. A failed producer drain rejects the handoff
and releases its pending hold so the previous offline state can recover.
Both companion DLLs must support this handshake for synchronous handoff;
polling an older netplay producer cannot provide that guarantee.
The mod's WndProc detaches before netplay re-takes the window procedure,
because a foreign procedure on top would turn the re-take into a ring.
Hosting in the background is not a live match.

Training reads `EFZNetplay_CopyState`, which copies a complete publication
under the producer's mutex. A failed copy cannot reopen Practice. Older
producers fall back to native Revival state; only confirmed offline reads
count toward resuming, and uncertain reads retain suspension. Training
never opens the shared mapping by name, which could select another process.

The lifecycle hooks also gate the native battle cleanup (`src/runtime/practice_battle_gates.cpp`). Two naked gates, one per
cleanup branch, call `DispatchPracticeBattleGate` with the battle pointer. On `EFZ_TM_READY` a gate replays the instruction it
displaced and continues natively. On any other result it marks the battle as held and leaves through the native epilogue
returning 3, the battle screen, so the game stays in the battle. `PracticeResumeBattleCleanupA` and `B` finish a held cleanup
later. They build a fresh stack frame, store the battle pointer where the native code expects it (`[ebp-30h]`) and jump to the
same continuation. That works because the native tail uses only the battle pointer, not the frame it originally ran in.

While a retirement is pending, the game's own thread waits for progress in slices of at most 250 ms
(`WaitForRetirementProgress`, `src/runtime/practice_worker.cpp`). The wait is bounded because it blocks that thread, and the
caller polls again after a timeout.

`AuditNetplayMenuEntryState` (`src/utils/utilities.cpp`) follows the same split: its cleanup is bookkeeping only while online mode is published, and the audit of the fighters that follows only reads.

### Reading the netplay state from another mod

Consumer mods should call the `__cdecl` export
`EFZNetplay_CopyState(output, outputSize, minimumVersion)` on
`efz_netplay_mod`. It returns nonzero after copying a compatible snapshot
into caller-owned storage. Check the magic, version and `structSize` before
using fields. `EFZNetplay_GetState` and the named mapping remain for ABI
compatibility, but their raw pointer views do not synchronize with writes.

Capability bits say which field groups are live on this tick, and a bit can be zero simply because its data source is unavailable, so check the bit rather than trusting the struct version. Async hosting keeps `sessionMode` at hosting while the local player uses EFZ normally, so use `inNetplayMatch` to detect a live match. Scores are absolute, not adjusted for the local player's side.

### OST playback and native audio

The [audio implementation guide](AUDIO_VOLUME_CONTROLS.md) covers native loading,
character sound banks, volume hooks, fades and Revival compatibility.

The training mod leaves BGM/SE volume and all fade timing to EFZ and Revival.
It installs no volume, fade, sound-buffer or Revival audio callback hooks,
and it has no audio settings worker or shared volume configuration bridge.
The old `bgmVolumePercent` and `seVolumePercent` keys are ignored on load and
omitted when settings are saved.

Practice's OST selector calls native `playBackgroundMusic` or
`stopBackgroundMusic` through `src/utils/bgm_control.cpp`. GameSystem+0xF26
is an allocated buffer index, not a track number, so one read-only observer
records the logical track requested by the game. It uses the owned hook
registry and runs only offline. Netplay routes directly to the original
entry without entering the observer. Track selection does not write native
volume or fade fields.

Menu cursor and confirmation sounds call native `playSoundEffect` after
checking the sound manager, buffer index and required COM methods. These
checks do not change volume or take ownership of audio playback.

The removed gain layer could reset native fade state or change volume at
an online ownership boundary. A replacement audio mod must preserve native
fade samples and playback lifetimes without adding work to a simulation
stack that affects EFZ's uninitialized throw-contact data. Wave and streamed
music have different creation and reuse paths; a volume setter hook alone
does not cover first playback. Gain arithmetic tests alone cannot establish
netplay compatibility.

The Practice retirement check (`CleanupParticipantsReady`, `src/runtime/practice_runtime.cpp`) skips the track observer's hook,
because track observation outlives individual Practice sessions.

The observer's entry check also accepts an entry that already starts with a jump (`E9`), which is how a peer mod's hook on the same function looks. Online, the owned entry gate bypasses the observer either way.

## Controllers and hotkeys

All XInput and DirectInput hardware work happens on a background watcher thread (`src/utils/xinput_shim.cpp`), which publishes under a short copy-only mutex. Native polls can block for seconds on a disconnected slot and enumeration can stall on some drivers, neither of which the render or game thread can tolerate.

- Generic pads need a real neutral sample before their axes are trusted. A stick held during enumeration, an unused axis idling at its endpoint on some leverless and DualSense modes, and slow drift during a held direction must never teach a new neutral, or release would emit the opposite direction.
- POV neutral comes in several forms across HID drivers, and digital fallbacks stay untrusted until several fully neutral samples, so stuck bits can't become menu navigation.
- Sony DS4 and DualSense pads over DirectInput use Z/Rz for the right stick and Rx/Ry for analog L2/R2. Some fight sticks report the dpad as buttons 12 to 15 instead of a POV hat.
- Guide comes from the undocumented `XInputGetStateEx` (ordinal 100), which is why `xinput9_1_0`, which lacks it, is tried last. TOUCHPAD comes only from the DirectInput PlayStation mapping.
- Bindings above the XInput `wButtons` range are read from triggers and stick axes, so those can be bound like buttons (`ConfigPolicy::PadBindingDown`, `include/utils/config_policy.h`). Rebinding a navigation action onto a button another action uses hands that action the old button.
- First-run controller hotkeys treat any used face button as reserving the whole cluster, because DirectInput numbers them differently by device and `key.ini` stores only the number.

Hotkey detection samples every tracked key on every poll, live or not, so a press only counts if the key went down while live. A key's first sample never counts, because bit 0 of `GetAsyncKeyState` may be stale. User configs are never silently rewritten; collisions are only reported in the log. Hotkey actions that call into EFZ or Revival run as game-thread commands.

- The hotkey and INI rules live in `include/utils/config_policy.h` as pure functions with no Windows types, so the host tests can
  cover them.
- The tapped bit of `GetAsyncKeyState` (bit 0) also catches a tap that happened between two polls. Key repeat sets it again while a
  key is held, so it only counts from the up state (`HotkeyEdges::Sample`).
- `XInputShim::SetPollingActive` is published by the Practice battle owner. The getters can't turn polling on.

- The keys tried for first-run hotkeys (`ChooseUniqueKey`, `include/input/efz_input_bindings.h`) leave out 5
  and 6, the stats page keys, which stay hardwired.
- Key capture treats `VK_GAMEPAD_*` (0xC3-0xDA) and `VK_NAVIGATION_*` (0x88-0x8F) as non-keyboard codes
  (`IsNonKeyboardVk`, `include/gui/lifecycle_state.h`), so a pad can never end a keyboard capture's release
  wait or become a keyboard binding.

Key capture in the menu (`VkIsBindable`, `src/gui/custom_menu/screens.cpp`) refuses `VK_CLEAR`, which often reports as a phantom Num 5, and Esc, which is reserved for cancel. The menu key has a stricter test (`MenuKeyCaptureAllowed`): it must not collide with the game's own `key.ini` binds, which navigate the menu, or with any other hotkey. The other hotkeys are compared as `MonitorKeys` resolves them, with defaults filled in, plus its hardwired 5 and 6.

More controller details from `src/utils/xinput_shim.cpp` and `src/utils/controller_names.cpp`:

- A generic DirectInput pad is read with the conventional PlayStation numbering used by DualShock and DualSense style devices: button 0 is Square (X), 1 Cross (A), 2 Circle (B), 3 Triangle (Y), 4 and 5 the shoulders, 6 and 7 the digital triggers. On a pad that has a POV hat, 12 is PS (Guide) and 13 the touchpad.
- Pads that don't use Z/Rz for the right stick can report analog triggers there instead of on buttons. When buttons 6 and 7 are up, the left trigger is read from the negative side of Z and the right trigger from the positive side, with Rz as a second source for the right one, all measured from the neutral sample.
- An XInput-capable HID interface carries `IG_` in its device path, which is how the generic-pad enumeration leaves XInput devices to XInput. `controller_names.cpp` also reads `IG_<index>` from the path as a guess at the XInput slot.
- Generic-pad enumeration runs on the first pass and after that only while no generic pad is known: every 5 seconds, or every 60 seconds once it has seen nothing but XInput devices, since an XInput-only setup needs it only for a pad added later.
- `XInputShim::GetCapabilities` never asks the driver from a UI thread. It returns the capabilities the watcher published, or synthesizes a full gamepad from the published state when there are none.

And from the hotkey code (`src/input/input_handler.cpp`, `src/utils/config.cpp`):

- `key.ini` is read once when key monitoring starts and retried once a minute only until a read succeeds. It changes only in EFZ's own key config, which is outside a match.
- An action that `key.ini` binds to a controller leaves its virtual-key slot empty (`ReadKeyMappingsFromIni`). Controller actions are never projected onto virtual-key codes.
- The monitor thread opens the menu from Esc or the menu key only when the battle-hotkey hook isn't installed. When it is, the hook owns those keys on the game thread.
- Swapping positions has two bindings. The teleport key plus D cancels auto-actions like any other teleport; the dedicated swap binding leaves them running.
- The menu key can't be PageUp, PageDown, `[` or `]`, which are fixed custom-menu navigation, or F4 to F8, which are the game's own battle hotkeys (`IsMenuKeyAllowed`).
- `GetKeyName` (`src/utils/utilities.cpp`) uses the wide Windows API and converts to UTF-8, because the ANSI code page garbles non-ASCII key names in ImGui.

## Logging

Log lines wait in a fixed-capacity queue drained only when a console appears, so overflow is reported straight to the file log. High-frequency categories are dropped before any lock or timestamp unless detailed logging is on. QuickEdit is disabled on a console the mod owns, because a selection blocks console writes while `LogOut` holds its mutex, which would stall the game thread.

`DebugLog::g_EnableDebugLog` is only the startup-config flag. At runtime use `DebugLog::SetEnabled`, which opens the file or flushes
and closes it.

The overflow report can't go through `LogOut`, which already holds the log mutex at that point.

The debug file log (`src/utils/debug_log.cpp`) is separate from the console queue. Startup code may assign its enabled flag directly before `Initialize()` runs; after that, runtime code has to go through `SetEnabled()`. The first open in a session truncates the file, and a later re-enable appends. Disabling publishes the flag before the file is closed, and writers check it again under the log mutex, so none of them writes into a closed file.

`CreateDebugConsole` (`src/utils/utilities.cpp`) remembers the foreground window and gives focus back after `AllocConsole`, because the new console takes focus and EFZ never re-acquires its foreground-only input devices.

## Update check

`src/utils/update_check.cpp` asks the GitHub releases API when the menu opens,
on a detached worker, using only a `User-Agent` of
`EfzExtendedPractice/<version>`. A success ends checking for that session; after
a failure the next menu open retries once 5 minutes have passed. Tag comparison logic lives in
`src/utils/version_compare.cpp`, and the tests
(`tests/update_check_policy_tests.cpp`, `tests/version_compare_tests.cpp`)
pin the behavior, including which tags are safe to suggest.

- The worker never touches game memory and swallows every exception, because an escaped one would reach the crash handler's terminate path and kill the game. It's detached because `DLL_PROCESS_DETACH` must not wait on threads under the loader lock.
- WinHTTP is resolved at runtime, because a static import could stop the DLL from loading at all. On XP the check always fails silently, because GitHub needs TLS 1.2.
- Acknowledgement lives in a sidecar file, because `SaveSettings()` truncates the main INI and re-emits only known keys.
- Release tags are attacker-influenced text that reaches a UI buffer, so anything long or outside a safe charset is rejected. `tag_name` comes from a real JSON parse, because the changelog in `body` could contain matching text.
- Tagging rule: any text after the dotted numbers sorts below the final release, so `0.8.2-release` is a pre-release. Use at most four components and alpha, beta or rc.

- `UpdateCheck::Start` is idempotent and non-blocking. The `CheckForUpdates` setting and the netplay gate are tested before any
  attempt starts, so a gated call uses up neither the session's one check nor the retry cooldown. The worker never reads `Config`
  after `Start()`.
- `include/utils/update_check_policy.h` is pure decision logic with no globals, I/O, clock or Win32, which is what lets the tests
  pin it.
- `VersionCompare::Compare` ranks a final release above its pre-releases and counts missing components as 0. Strings that don't
  parse rank below everything that does, and equal each other.

- The sidecar is found from the DLL's own code address rather than its module name, because the DLL can be renamed.
- `SimulateLatestVersion` in the sidecar is a test hook: when it is set, the worker skips the network and reports that tag as the latest release.
- The response is capped at 256 KB. It needs that much room because GitHub embeds the whole changelog in it.
- Windows 7 and 8.0 default WinHTTP to SSL3 and TLS 1.0, so the session asks for TLS 1.0 to 1.2 explicitly. On an older WinHTTP that request is best-effort.
- In `version_compare.cpp` the per-component cap stays at the `int` limit. A smaller cap would make long digit runs compare equal.
- `IsNewer` requires both tags to parse. Otherwise an unparsable current version would make every candidate look newer.

## Where would I change this?

| I want to... | Start here |
| --- | --- |
| Add a menu screen or row | `src/gui/custom_menu/screens_defs.cpp` (row descriptors), `screens.cpp` (behavior); for the ImGui menu, `src/gui/imgui_gui.cpp` |
| Add a setting | `include/utils/config.h` + `src/utils/config.cpp` (INI schema), then the relevant screen row |
| Support a new game/Revival build | `include/utils/efz_revival_profile.h` (PE profiles), `src/game/efzrevival_addrs.cpp` (per-version addresses) |
| Add a character quirk | `src/game/character_settings.cpp` (+ a dedicated file if it grows) |
| Add an auto-action action type | `src/game/auto_action_helpers.cpp` (action-to-motion mapping), `auto_action.cpp` (arming) |
| Add a new export for other mods | `include/compat/` for the ABI header; keep it append-only and versioned |
| Change what is disabled online | The central gates in `src/utils/utilities.cpp` and `src/game/game_state.cpp` |

## Building and testing

Win32 (x86) with CMake and Visual Studio (2022 or the 2026 presets):

```bat
cmake --preset vs18-win32
cmake --build --preset vs18-release
ctest --test-dir build -C Release --output-on-failure
```

The DLL is written to `build\bin\Release\efz_training_mode.dll`.
`tools/build-task.ps1` wraps the same presets (including the
`v141_xp` XP-compatible build via `-Target xp`) and is what the VS Code
build tasks call.

The tests are plain C++ programs with no game dependency: policy suites for
missions, input, hotswap, updates and versions, plus gate tests for the
overlay reset contract. They are Windows programs, and some of them need more
than the toolchain:

- `mission_data_tests` checks source references to reference material that is
  not in the repository, so it fails on a fresh clone.
- `mission_entity_manifest_check` needs tooling that is not in the repository
  and is only registered when that tooling is present.
- `native_hook_passthrough_tests` needs 32-bit MSVC. It also exercises native
  OST playback, offline track observation, online bypass and menu sound readiness.

The XP build compiles with `/Zc:threadSafeInit-`, so a function-local static isn't safely initialized when a monitor thread can
reach it. State shared with those threads sits in file-scope atomics instead, as in `src/game/sayuri_counter.cpp`.
