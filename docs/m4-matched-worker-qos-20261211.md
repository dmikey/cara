# M4 matched worker QoS, 2026-12-11

Decision: **CLOSE_OFF**. All eight physical device case gates passed. The scheduling hint is isolated from renderer changes.

| Case | Observed QoS | Warm owner CPU/ref | Warm process CPU/ref | Warm p99 | Warm worst | Opening531 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
|gles-d1|21|12.350462|13.435192|21.517500|23.284500|84.781083|
|metal-d1|21|14.260614|16.956905|21.180458|27.636625|556.223417|
|metal-q1|33|14.218917|16.862697|20.118625|25.206709|552.948041|
|gles-q1|33|12.539148|13.627575|21.236792|22.196834|79.857166|
|gles-q2|33|12.456825|13.547991|21.394041|22.340459|69.428875|
|metal-q2|33|14.249097|16.938103|20.239917|26.344500|561.802084|
|metal-d2|21|14.253880|16.979158|19.324208|28.350958|550.829292|
|gles-d2|21|12.417680|13.509075|21.612125|23.277792|78.385833|

Values are milliseconds per refresh, except QoS class. Full metrics and drift guards in ACTUAL-REPORT.json.

- First short currentM4 matchedpriority experiment; two processes per backend/priority, no statisticalconfidence/universalclaim.
- Actual ownerQoS setter0/endclass33 verified for requestedInteractive; default initial/end21. This is not P/Ecore placement, frequency or retiredinstruction evidence.
- No guestclock/ticks/work/algorithm/submission/resourcepolicy changes. All previously rejected renderer optimizations stay0; parser1/parallelMSL1/packing1/cache24/bytesonly1 retained forMetal.
- Each backend selectedbothLCDs/work/guestfiles match retained controls. Lower sampled panels blank, notGate traversal, no wholeVRAM/crossrenderer exactpixels/audio listening proof.
- Fresh localCara caches, private drivercache preserved andwarmthunknown; no drivercold claim.
- CPU/time scopes overlap; do not add.100% pacing means wallmean near16.7ms does not establish uncappedheadroom.
