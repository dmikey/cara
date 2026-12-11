# M4 exact texture equality, 2026-12-11

Decision: **CLOSE_OFF**. All nine device correctness gates passed. CPU standalone gate passed 976,873 checks; original fixture timeout preserved.

| Case | Warm owner CPU/ref | Warm process CPU/ref | 601..1200 p99 | 2706 elapsed | 2704..2708 sum | Opening531 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
|gles-a|12.390734|13.472364|20.591459|22.223833|85.018250|80.873250|
|serial-a|14.218573|16.954350|17.710084|26.657583|84.577792|589.894542|
|off-a|14.249192|16.973080|17.938209|28.110583|83.894500|551.145833|
|on-a|14.247775|17.005236|17.815583|26.762333|84.672916|552.182125|
|on-b|14.322522|17.030520|18.319875|26.909125|84.038584|551.955000|
|off-b|14.284906|17.008822|17.807750|27.151666|84.621333|552.184209|
|serial-b|14.299014|16.995164|17.714333|27.856250|84.223708|569.803125|
|gles-b|12.556705|13.646386|20.642625|22.139083|84.273041|78.908208|

All values milliseconds. Full p50/p99/worst/rolling120 and drift guards retained in ACTUAL-REPORT.json.

Independent in-game memcmp oracle: {'texture_equality_requests': 2553770, 'texture_equality_bytes': 24222536704, 'texture_equality_oracle': 2553770, 'texture_equality_failures': 0, 'texture_equality_different': 0}

Warm CPU primary pass: False; opening vs serial pass: False; regressions: ['1-600/owner_cpu_ms_per_refresh', '1-600/process_cpu_ms_per_refresh', '601-1200/process_cpu_ms_per_refresh', '601-1200/p99_ms', '601-1200/worst_ms', '2401-2760/owner_cpu_ms_per_refresh'].

- One short matched bracket, not statistical confidence or cross-title proof. Fresh Cara case caches; driver private cache preserved and warmth unknown.
- Normalboot title/introduction/Gadd lab, not mansion Gate traversal. Selected within-renderer LCD pixels and persistent bytes exact; lower captured cutscene panels blank, no whole-VRAM/audio listening or cross-renderer pixel proof.
- CPU scopes overlap; do not add owner/process or phases. Quiet diagnostic oracles and fine counters disabled.100% pacing retained; no uncapped headroom claim.
- All source bytes, aliases, GPU lifetime/ownership and error checks retained. FCRAM epochs remain insufficient to skip validation.
- Opening parser gain and warm comparisons have independent acceptance guards. No public renderer/default change or other device test.
