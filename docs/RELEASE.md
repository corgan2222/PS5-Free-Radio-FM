# Making a release

The radio's ELF files are built by `.github/workflows/release.yml` when a release is published. The ps5-mvfg build that every release carries cannot be built in CI: its build needs a local toolchain (see ps5-mvfg's `BUILD.md`). It is attached by hand before publishing.

1. Set `RADIO_VERSION` in `src/player/radio_version.h` and the version marker in `web/index.html` to the new version, and merge that to `master`.
2. Open the draft release that Release Drafter keeps on the repository's Releases page. Set its tag to `v<RADIO_VERSION>`, for example `v0.80`. The workflow refuses a tag that differs from `RADIO_VERSION`.
3. Save the draft, then attach the ps5-mvfg V0.10 build under the name the READMEs use:

   ```sh
   gh release upload v0.80 ps5-mvfg-v0.10.elf
   ```

   Dropping the file into the draft's assets on the release page does the same.
4. Publish the release.
5. The workflow "Release build" builds `gta6-free-radio-fm.elf`, `gta6-free-radio-fm-player.elf` and `gta6-free-radio-fm-menu.elf` and attaches them with `SHA256SUMS.txt`. The checksums cover every `.elf` on the release at that moment, the ps5-mvfg build included. An ELF attached after publishing is missing from `SHA256SUMS.txt`, so attach the ps5-mvfg build before step 4.

"Release build" can also be started by hand (`workflow_dispatch`). It then keeps the radio's files and their checksums as a workflow artifact and attaches nothing.
