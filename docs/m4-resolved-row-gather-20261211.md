# M4 checked GPU row gather, 2026-12-11

Decision: **CLOSE_OFF**. All seven device correctness gates passed. Existing exact layout planner/kernel retained; current M4 activation measured before quiet runs. No new CPU/GPU fixture rerun.

| Case | Warm owner CPU/ref | Warm process CPU/ref | 601..1200 p99 | 2706 elapsed | 2704..2708 sum | Opening531 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
|gles-a|12.385634|13.464869|20.639542|22.455834|84.855041|93.790542|
|off-a|14.297690|17.041378|17.847208|27.294875|84.506583|553.271000|
|on-a|13.459990|16.164472|17.817083|27.336667|84.696334|552.308917|
|on-b|13.540094|16.222553|17.837916|27.339209|84.386792|547.584750|
|off-b|14.199142|16.919780|17.921500|26.879208|84.541000|554.974750|
|gles-b|12.633173|13.724742|20.472542|23.568334|85.189792|77.187292|

All values milliseconds. Full p50/p99/worst/rolling120 and drift guards retained in ACTUAL-REPORT.json.

Actual M4 row-gather activation: {'resolve_row_gather_plans': 8744, 'resolve_row_gather_copies': 7179424, 'resolve_row_gather_dispatches': 17488, 'resolve_shared_row_gather_plans': 2987}

Warm CPU primary pass: True; opening preserved vs OFF pass: True; regressions: ['1-600/p99_ms', '2401-2760/p99_ms', 'sum2704_2708_ms'].

- One short matched bracket, not statistical confidence or cross-title proof. Fresh Cara case caches; driver private cache preserved and warmth unknown.
- Normalboot title/introduction/Gadd lab, not mansion Gate traversal. Selected within-renderer LCD pixels and persistent bytes exact; lower captured cutscene panels blank, no whole-VRAM/audio listening or cross-renderer pixel proof.
- CPU scopes overlap; do not add owner/process or phases. Quiet diagnostic oracles and fine counters disabled.100% pacing retained; no uncapped headroom claim.
- All original per-writer Covers/Status/bounds/hazard checks before gather planning retained; exact layout checks, retained sources, original fallback and byte payload preserved. Only eligible staging blits replaced by original word-copy compute dispatches.
- Opening parser held1 throughout Metal; same-parser OFF opening scopes and all warm tails/CPU have independent drift guards. No public renderer/default change or other device test.
