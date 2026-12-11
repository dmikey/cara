# M4 parallel MSL emission and the2706 receipt,2026-12-10

Status: **modest first-use hitch reduction verified in one physical M4 bracket**. No general CPU reduction or Metal-over-GLES result. Keep `CARA_METAL_PARALLEL_MSL_EMIT=1` as an explicit private experiment; its public/default value remains OFF. The late receipt wait was traced, not removed. [Complete numbers and evidence hashes](m4-parallel-msl-20261210.json).

## Candidate and proof

Measured source `e78155f31fc35649b25953137d71993be1f97326`; private signed bundle `com.dmikey.cara.m4transfer`,version1210.2. Both CPU/shader JIT disabled. Same executable selects nativeMetal or nativeGLES3. FastInterp,CLK100, all4 timers,1x,audio engine on,100% cap,frame skip/adaptive CPU off,full GPU vertex/reference/quaternion work,no CPU vertex fallback. Normalboot3,000refreshes with nineteen A presses60..2760 step150,each6refreshes: title/intro/Gadd lab, **not mansion Gate traversal**. Same authentic config/fixed RTC as the [prior comparison](m4-fastinterp-linear-transfer-20261210.md). Fresh local case caches; Apple's private driver caches preserved, warmth unknown and native programs already exercised. These are not drivercold/first-user measurements.

The previous opening120-refresh diagnostic measured204.710ms vertex parse and185.827ms vertex MSL generation, versus72.299ms fragment MSL across58 translations. These are nested/overlapping scopes. This candidate targets the independently owned fragment SPIRV-Cross compiler while the owner emits vertex MSL. Parse,full pair link,mapIO,interface/reflection/resource checks and binding assignment still finish before emission. A single `std::async(launch::async)` future joins before the FS compiler can be destroyed, including exceptions. Thread-start system_error falls back to the original serial path; compiler failures still propagate. The vertex cache stays on its original thread. The worker's measured MSL span is transferred to owner diagnostics, not mistaken for absent work. This parallelizes CPU compilation; it does not reduce guest GPU work or use JIT.

The diagnostic ON built an independent serial FS compiler from the same linked SPIR-V and regenerated MSL plus all texture/sampler/uniform metadata: **27 actual parallel emissions,27 exact comparisons,zero failures**. Full shader work counts,25 guest-tick/PICA windows,all NAND/SDMC/sysdata bytes,and raw bothLCD panels at2399/3000 matched OFF. All six timing cases passed the same appropriate renderer pixel/file/work gates; GLES matched retained GLES. Cross-renderer exact colors and wholeVRAM are not claimed.

The first source staging script stopped at an include-path assertion before any build; its script/source commits remain. First build passed; source review then removed disabled-trace ARC retains by borrowing a caller-held command only for the nested scope. The next build passed. A final benchmark-only marker was added after core shutdown,save-sync callbacks,display clear/context release; the final build passed. Only that final binary was signed/installed/run. First ON preflight found a reopened private app and launched no test; the exact private PID was closed under standing user permission and first ON ran once in a fresh namespace. Public apps/defaults were not changed. All actual native cases completed core result0 and post-shutdown marker; the idle UIKit process was explicitly terminated and confirmed absent.

## Quiet bracket

GLES-A / Metal-O1 / S1 / S2 / O2 / GLES-B. Only parallel MSL0/1 toggles withinMetal. Retain bytes-only1,packing1,cache24,original M4 queue/upload policy; rejected fragment/query caches OFF. Oracle,finecounters,late-owner and queue-wait traces OFF. Same window CPU/timing/capture observers in every case. Each case once; successor only after full gate; no automatic native retry. End thermal state nominal for all cases.

Milliseconds. CPU columns cover warm2401–2760 and overlap each other; do not add them. Frame531 is the camera-change hitch;529..540 protects against shifting the same stall to a neighboring refresh.

| Case |531 elapsed|529..540 sum|Warm owner CPU/ref|Warm process CPU/ref|2706 elapsed|
|---|---:|---:|---:|---:|---:|
| gles-a | 78.961 | 286.593 | 12.446 | 13.554 | 18.533 |
| metal-o1 | 586.322 | 875.529 | 14.377 | 17.085 | 25.612 |
| metal-s1 | 564.693 | 849.590 | 14.243 | 16.945 | 27.050 |
| metal-s2 | 565.620 | 850.979 | 14.359 | 17.079 | 26.444 |
| metal-o2 | 585.849 | 872.904 | 14.332 | 17.039 | 27.948 |
| gles-b | 76.549 | 278.969 | 12.480 | 13.571 | 22.612 |

Frame531 OFF averaged586.085ms versus565.156ms ON: **20.929ms /3.57% lower**. Both ON below both OFF,between-control margin20.229ms versus OFF drift0.473ms. The529..540 cumulative window also passed beyond-control-drift, so the observed reduction did not simply move to the immediately adjacent refreshes. Most of the original hitch remains; no subtraction of this wall delta from the old519ms translation span is made.

Whole replay owner CPU OFF averaged12.270988 versus12.245073ms/ref ON; process CPU14.819415 versus14.802307. Neither is a beyond-both-controls CPU win. The full/warm CPU and mean/p99/worst guard comparisons are retained in JSON; no ON regression beyond OFF drift in these guard windows. This is a scoped hitch wall improvement, not a claim that compilation became cheaper across the emulator. The2706 dip and steady Metal/GLES CPU gap remain.

## Exact late wait

`CARA_METAL_LATE_OWNER_TRACE=1` records only>=25us owner spans at before-vblank frames2703..2709,cap4096/thread. No cap hit. It instruments existing receipt/producer/predecessor waits and LCD encoding/nextDrawable; it changes no wait,error or ownership policy. GPU endpoints plus per-process command identity bind the receipt to the separate GPU timeline; process addresses are never matched across runs.

Both diagnostics found one long `validation.wait` at before-vblank2705, contributing to refresh2706. It maps exactly to **Sample producer5**,submit/retire2705. OFF:1.432ms wall /0.005916ms ownerCPU, GPU command0.075792ms, GPU start1.093625ms after wait began,host return0.262625ms after GPU end. ON:1.625ms wall /0.006166ms ownerCPU, GPU command0.0755ms, GPU start1.237625ms after wait began. The small checked command is waiting behind earlier GPU work; its kernel alone is not the1.4..1.6ms cost. This is not evidence of OS/core scheduling or an expensive CPU validation loop.

No>=25us nextDrawable span was observed. LCD presentation/encoding itself took roughly0.4..0.5ms ownerCPU. Broader nativePresent includes the earlier mandatory validation wait. The whole late refresh was25.821/26.853ms in diagnostics; this receipt explains only part. Guest draw cadence also alternated698/349 requests across neighboring refreshes. Nested spans and GPU command durations overlap and are not added.

`ValidatePresentationReceipts` waits before `MetalLCD::PresentNative` prepares/encodes the LCD. A useful **unimplemented next candidate** is to overlap safe LCD encoding with the already queued checked sampling work while retaining validation before every drawable/capture commit. It requires proving command/resource lifetime and all commit/failure paths,including coalesced/capture paths; merely filtering receipt lists or suppressing a wait is not safe. No source implementation or gain is claimed for this idea. No evidence authorizes dropping checked depth or full vertex work.

## Retention

Raw captures,local cartridge,private signing material,exact source/build/sign receipts and repro adapters stay local under `/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-parallel-msl-20261210`. The JSON hashes the final source/build/sign/correctness gates,quiet plan,all six full gates and timing data,and the exact late trace analysis. No copyrighted game assets or private keys are committed. Public/GLES settings stay unchanged. This completed bracket is closed; do not repeat it as a new experiment.
