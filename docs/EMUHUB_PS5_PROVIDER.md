# EmuHub PS5 provider

This checkpoint uses EglantinePS5 v1.000.003 at 5eb70367ffde039f237b3b828856f4b4247ea09e. It preserves the direct NUP, held-file and drive checks from 2b4e342ed6c1a66b0cf6f3cec398423494679b34. The integrated sources include the Vulkan pause and return controls, managed internal storage and the one-use after-play receipt. Do not reapply the separate overlay patches on top.

Run `bash tools/check-emuhub-provider.sh` from a clean checkout. The host suite exercises disposable local fixtures. It does not boot a game, install a package or authorize file removal on a console.

## Updating

1. Fetch the chosen upstream revision, inspect the upstream changes and resolve the tag to a full commit. Keep the current working branch intact.
2. Run `bash tools/replay-emuhub-provider.sh 5eb70367ffde039f237b3b828856f4b4247ea09e NEW_FULL_SHA /absolute/new-stage` from this branch. The destination must not exist. The temporary tree shares Git objects with the source checkout. Keep the source checkout while reviewing it. The script stops on conflicts, missing paths or test failures. Review changes already taken upstream before resolving a reduced path set.
3. Review the staged diff, especially storage roots, startup handoff, Vulkan presentation, exit and receipt handling. Regenerate the HUD shaders in a clean build. The fragment source replaces the external menu injection. Do not reuse a stale video archive.
4. Pin the target build environment and inspect the resulting provider and imports. For reference, the prior .003 menu and receipt console build was 83,065,086 bytes with SHA-256 234743569da5b64645705b2be399f4d2cee8e4d11f29734a4c3a0873a6fd3717. Build stamps can change. The old binary is not distributed here.
5. Before promotion test a cold launch and a warm one, local and removable storage, the pause overlay on moving footage, Resume, canceled and confirmed Return, correct wheel selection, and Keep versus cleanup with disposable content. A failed launch must never authorize cleanup. Keep an exact rollback and preserve user saves. Only promote after device checks. Record the new upstream pin for the next replay.

This repository covers the embedded provider. The EmuHub frontend owns library discovery, download routing, the parent receipt, user policy and cleanup. The server owns the catalog and media.
