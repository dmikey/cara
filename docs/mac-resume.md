# Resume and recovery on Mac

With Instant Resume on, Cara opens the last checkpoint for the game you choose. Hold Shift while opening the game for a clean boot. This bypasses loading once. Closing that new session normally creates a new checkpoint. Turn off Instant Resume to disable both loading and saving automatic checkpoints. You can still save and load the numbered slots yourself.

Cara writes a checkpoint when you close a running game or switch games. The first periodic checkpoint is due after a minute, then every five minutes while the game advances. A due checkpoint during MP4 recording is skipped until the next interval. Saving uses the existing synchronous serializer and can briefly pause gameplay. A crash before the first successful checkpoint has no new state to recover. The next launch after a crash returns to the most recent available checkpoint, so progress since that checkpoint may be lost.

Automatic checkpoints are separate from manual slots. Under the states directory, each resume folder is identified by title ID, executable hash, hardware mode, and state format. Apple silicon JIT and CaraInterp share one [portable v2](save-states.md) pair. Legacy formats use separate CPU backend folders. The existing state loader checks build compatibility, game identity and checksum. If the current checkpoint is invalid, Cara tries the older checkpoint. If neither is usable, Cara starts normally unless rollback itself failed. The folder normally retains two compressed snapshots. Allow room for one additional staged snapshot during a write. Diagnostics and relay sessions never participate.

## Failure boundaries

- A nonblocking exclusive lock prevents concurrent updates to a game's automatic files. If the lock cannot be acquired, play continues without automatic state operations.
- The serialized staging file is synced before renaming the last checkpoint to previous and staging to latest. If the process exits between renames, the previous checkpoint remains available. Temporary files are never restored. Staging is cleared before writing so the core never generates a second set of slot backups for uncommitted files.
- A state is renamed out of the candidate list before loading. After ten seconds of advancing play, or at a successful session close, the state becomes eligible again. A process crash during restore or shortly afterward therefore skips that generation on the next launch.
- Checkpoints use the emulation thread after a successful loop iteration, before renderer teardown. No signal handler or crash handler serializes state. This protects against process exit, without guaranteeing recovery after storage failure or power loss.

## Reproduction

Run the filesystem tests from the repository root on macOS.

```sh
clang++ -std=c++20 -Wall -Wextra -Werror -Iemulator/src tests/mac_resume_checkpoints_test.cpp -o /tmp/cara-resume-tests
/tmp/cara-resume-tests
```

For application verification, use an isolated data directory and a game you can legally run. Leave a manual save in slot 1, advance beyond it, and close the game window. Reopen the same image and compare both screens and the manual slot. Hold Shift while reopening it and confirm a clean boot. Wait for the first checkpoint to finish, exit the private test process unexpectedly, and check recovery on the next normal launch. Do not use benchmark mode for this check.
