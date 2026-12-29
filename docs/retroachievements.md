# RetroAchievements for Nintendo 3DS

Cara can calculate a RetroAchievements game hash offline with the developer
tool below. The app does not sign in, evaluate achievements or submit scores.

The [official 3DS catalog](https://retroachievements.org/system/62/games)
showed **0 of 423 games** with “Has achievements” set to “Yes” at review time.
Recheck that filter before testing live unlocks. A system page and game listings
alone do not demonstrate a published set.

In [rcheevos 12.5.0](https://github.com/RetroAchievements/rcheevos/tree/1433173220a7eaede6a9ed7a18e94117be1821e0),
[console 62](https://github.com/RetroAchievements/rcheevos/blob/1433173220a7eaede6a9ed7a18e94117be1821e0/include/rc_consoles.h#L77)
has [3DS hashing support](https://github.com/RetroAchievements/rcheevos/blob/1433173220a7eaede6a9ed7a18e94117be1821e0/src/rhash/hash.c#L924).
The [memory region API](https://github.com/RetroAchievements/rcheevos/blob/1433173220a7eaede6a9ed7a18e94117be1821e0/src/rcheevos/consoleinfo.c)
returned zero regions on the Mac. A compatible address mapping needs to be
confirmed with RetroAchievements before wiring up guest memory reads. DS and
DSi mappings refer to different platforms.

## Local identification

From Cara's root on macOS, use a temporary checkout of the official source.
Only the checkout needs network access.

```sh
work=$(mktemp -d)
rc="$work/rcheevos"
git clone --quiet https://github.com/RetroAchievements/rcheevos.git "$rc"
git -C "$rc" checkout --detach 1433173220a7eaede6a9ed7a18e94117be1821e0
cc -I"$rc/include" tools/retro_3ds.c "$rc"/src/rhash/*.c \
  "$rc"/src/rc_compat.c "$rc"/src/rc_util.c "$rc"/src/rcheevos/consoleinfo.c \
  -o "$work/retro_3ds"
python3 tests/retro_3ds_test.py "$work/retro_3ds"
python3 tools/make_test_elf.py "$work/counter.elf"
"$work/retro_3ds" "$work/counter.elf"
```

Expected output for Cara's original ARM fixture:

```json
{"console_id":62,"memory_regions":0,"game_hash":"cfb14ac6e6cf6f652878de17036ebacc"}
```

Pass an unpacked, decrypted game file in place of the fixture. No keys,
accounts or network calls are used by the probe. The hash identifies content
for a future lookup. It cannot establish that the service recognizes a file.
The tests also check 3DSX code-only hashing and failures on invalid or missing
files. They pin the observed region count so an upstream change prompts review.

## Check a local catalog

The optional lookup tool uses the raw HTTP JSON response from
[RetroAchievements GameList](https://api-docs.retroachievements.org/v1/get-game-list).
Use an authorized export for console 62 with hashes included and the achievement
filter off (`i=62`, `h=1`, `f=0`). Cara does not request your web API key or
send the name, path, hash or game file anywhere. A private export is not
included.

```sh
python3 -B tests/retro_3ds_lookup_test.py
"$work/retro_3ds" "$work/counter.elf" | python3 tools/retro_3ds_lookup.py GameList.json
```

Replace the counter fixture with a local game for a real lookup. A match
returns the game’s catalog link and listed achievement count. Zero means the
export reports no achievements. A null count means unknown. If multiple games
share the same hash, the tool returns every candidate. A missing match only
applies to the supplied export. Check the number of rows missing hashes before
drawing conclusions. Tests use synthetic listings, not a live account.

## Before enabling the app

Confirm an actual published set and recognized game hash. Verify its memory
addresses against live guest reads. Test the official client at frame boundaries,
including title switches, resets, rewind and save loads. Validate softcore
unlocks on an authorized test account through legitimate play before advertising
support. Keep hardcore disabled unless incompatible features can be blocked.
