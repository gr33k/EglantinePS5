# PS5 EmuHub direct NUP USB openat fallback, 2026-12-02

Scope: isolated EglantinePS5 fork checkout only. No PS5 action, Storage source/docs, shared EmuHub service, ROM, NUP or installed-data change.

## Physical evidence and diagnosis

Diagnostic provider commit 2e0c526 reported filesystem access status=0 with an existing path and uid 1/1. OpenAt then reported open source openat=78 direct=0 rootstat=0 identity=1. Direct open succeeded; the rejection came from the fallback's combined identity predicate. That predicate required both an unchanged root path and source.st_dev == held_root.st_dev. The log did not split these two clauses, so it cannot alone prove which failed. The latter equality is overstrict for a mounted USB file whose stat device ID can differ from its directory. It is not required to establish that a direct path names an allowed leaf under the held root.

## Narrow source correction

headless/held_nup_fd.hpp removes only the source-to-root st_dev equality. The direct fallback still runs only after openat fails with the allowlisted permission/unsupported errors. It keeps the exact allowlisted root and single-component .nup name check, opens the root directory with O_DIRECTORY|O_NOFOLLOW, directly opens the leaf with O_RDONLY|O_NOFOLLOW, requires lstat(root) to remain a directory with the held root's exact st_dev and st_ino, then fstat-checks that the held source descriptor is a regular nonempty file within the 64 GiB limit. The held descriptor is used for NUP structure/TOC validation and subsequent reads; no pathname reopen is used for content. A root replacement, symlink leaf, or invalid source still fails closed.

The fallback cannot make the direct open and root-path check atomic in the way openat would. The fixed allowlisted path, leaf O_NOFOLLOW, held-root comparison and held-descriptor content validation bound that limitation. If a future console run still reports identity=1, it now means the root-path identity check itself failed; do not relax it without a separate exact root observation.

## Focused host verification

tools/tests/test_emuhub_openat_fallback.cpp now wraps openat to force EPERM and fstat to simulate a regular file with a device ID different from the held directory. It verifies direct fallback succeeds, a symlink leaf fails, and replacement of the root directory between held open and direct open fails with identity=1. tools/check-emuhub-direct-nup.sh adds the fstat wrapper link flag. On NAS:

    timeout 120s ionice -c3 nice -n 15 bash tools/check-emuhub-direct-nup.sh

PASS: held-nup-fd; direct fallback, different file device, symlink denial and root replacement. git diff --check PASS. No local provider or Mac broad build was run.

## Release and physical gate

This source change is not PS5 proof. The next GitHub PR build must finish and produce the exact provider package before Main may consider an idle-console test. Physical gate: confirm the exact new provider hash in the nested EmuHub provider location, run an allowlisted root USB NUP, observe OpenAt fallback admission, a game frame and controls/audio, then confirmed Return. Main owns console scheduling and rollback. Preserve installed provider, ROM source, saves and active Storage pilot. To revert this fork-only change, revert its commit on the branch; no live restoration is needed from this lane.
