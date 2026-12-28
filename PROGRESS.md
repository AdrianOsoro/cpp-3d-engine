# Progress

Stages are listed in SPEC.md section 10. The owner has said not to stop between stages: keep building.

## Done

- Stage 1, one block from C++.
- Stage 2, batched sending. `scripts/e2e.sh` builds the test shape, reads every block back and finds no differences.

## Next

- Stage 3, PNG renderer, then the city.

## Known problems

- GET_SECTION compares by palette index, so two spellings of one state in a palette read back as the first.
