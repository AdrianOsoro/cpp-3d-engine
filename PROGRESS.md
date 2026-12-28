# Progress

Stages are listed in SPEC.md section 10. Stop for review after each one.

## Done

- Stage 1, one block from C++: `scripts/e2e.sh` passes on the real server, including after both programs restart.
  Waiting for the owner's review.

## Next: stage 2, batched sending

- Replace SET_BLOCK with DEFINE_PALETTE, SET_BLOCKS and FILL_REGION, plus PROGRESS and DONE.
- Keep affected chunks loaded; queue blocks and apply a configurable number per tick, starting at 5,000.

## Known problems

- Blocks can be placed only in chunks that are already loaded (error 6). Stage 2 fixes this.
