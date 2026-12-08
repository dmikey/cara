# Gadd read-only color retention: closed without activation

One fresh U0 OFF / U1 ON physical Slide pair used source5f8eba87, the same genuine6ab8af43 engine state40e6a851, JIT at fixed100%, 1x, sound, Performance, AFS OFF. Both Android backends passed build48130024035. Four selected raw both-panel captures and metadata/ticks at120/240/480/720 matched byte for byte. All original staging/LUT/index/work/reuse/draw counters and guest file manifests matched; both native threads returned and postexit EGL checks stayed clean.

The complete pair gate FAILED coverage: every120-refresh window had2400 attempts, zero retained color attachments,2040 feedback-or-nonzero-image guard rejections, and360 other surface/extent eligibility rejections. Color attachment calls remained5040/window,42/ref. The aggregated rejection does not distinguish a precise PICA sampler alias from the conservative active-shadow-image guard; do not claim17/ref actually sample the retained allocation. The original first-failure gate is preserved. W1/V1/V2/W2 quiet cases were never run. There is no performance result, activation win or default change. Do not loosen the feedback guard or rerun this closed candidate.

The independent Android context-destruction repair passed two more clean physical exits and is merged into main at567ab736 via PR144. Original protected app data were not accessed by these replays. A separately attempted read-only preservation hash check was rejected by automatic approval review and was not retried; original hashes were not freshly reverified in this phase.

## Next distinct cost to inspect

The generator still emits a full final color for GLES logic-op NoOp, although SyncColorWriteMask disables every color component in that case. A compiler-visible overwrite may eliminate dead fragment RGB work while preserving alpha discard, scissor and fragment depth. First establish actual NoOp draw coverage and precise sampler/image rejection reasons. This is a source lead, not a measured opportunity or authorization to omit depth, alpha, reference vertex work, or effects. Keep it separate from framebuffer experiments and isolate its cache identity.
