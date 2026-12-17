# Tasks: `ecg-ir-omop-contract`

Plan: `tasks/plan.md` · Spec: `docs/superpowers/specs/2026-12-17-ecg-ir-omop-contract.md`

## Phase 0 — Contract
- [x] Task 0: Update spec with 9 resolved decisions (commit pending in current turn)

## Phase 1 — SQL foundation
- [x] Task 1: DDL core signal entities (PG15+, 5.5 profile)
- [x] Task 2: DDL semantics, splits and 5.4 compatibility profile

### Checkpoint: SQL foundation
- [x] Migrations present and verified by contract tests (static DDL assertions)
- [ ] Real `psql` apply on clean PG15+ — blocked: PostgreSQL not installed in environment
- [ ] Human review before C++ types

## Phase 2 — C++ contract
- [x] Task 3: ECG-IR domain types
- [x] Task 4: Adapter and error contract

### Checkpoint: C++ contract
- [x] Types compile, tests pass, no dataset adapter implementations yet

## Phase 3 — HDF5
- [x] Task 5: HDF5 schema writer/reader (C++ descriptor + h5py writer; реальный .h5 проверен)

## Phase 4 — Tests and export
- [x] Task 6: Fixture-based contract tests (PTB-XL, Chapman, MIT-BIH, idempotency, unknown fs)
- [x] Task 7: OMOP export adapters 5.5 and 5.4

### Checkpoint: Complete
- [x] Spec §14 success criteria verified by contract tests
- [x] Full suite green: 21 suites, 0 failures
- [x] DDL applied statically (real `psql` run blocked: PostgreSQL not installed)
- [ ] Human approval before `format-adapters`
