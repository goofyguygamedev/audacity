# Sound packs (optional)

daw/main (ADR-0022). The app ships **no SoundFonts**. MIDI tracks get their sounds from SoundFonts the
user chooses to download in the **Sound packs** window, which opens from a MIDI track's instrument or
sound dropdown › "Get more sounds…". Nothing is downloaded unless the user asks. Each pack is saved in the
user's SoundFonts folder with a `<file>.license.txt` note, and can be removed again in the same window.

`catalog.json` lists the packs. It is installed to `<app data>/soundpacks/catalog.json`. Each entry has
these fields:

- `id`, `name`, `category`, `description`, `highlights`
- `author`, `license`, `licenseUrl`, `homepage`, `attribution`
- `file`: the name it is saved as
- `url`: https only
- `sha256` and `size`: the download is checked against both before it is installed

## Where the packs come from

| Pack | Source | Licence |
|---|---|---|
| GeneralUser GS | S. Christian Collins, pinned commit on GitHub | GeneralUser GS License v2.0 |
| MuseScore General | MuseScore's mirror on ftp.osuosl.org | MIT |
| FluidR3 GM | Frank Wen, via the PianoBooster project's GitHub release | MIT |
| TimGM6mb | Tim Brechbill, MuseScore's old repository at a pinned commit | GPL-2.0-or-later |
| Salamander Grand Piano | Alexander Holm (SF2 by FreePats), compressed to SF3 | CC BY 3.0 |
| VSCO Strings, VSCO Winds and Brass | Versilian Studios, VS Chamber Orchestra 2 CE | CC0 1.0 |
| VCSL Mallets and Bells, Keys and Organ, Harps and Winds | Versilian Studios, VCSL | CC0 1.0 |

The first four are downloaded from their authors' or long-standing mirrors, unchanged. The others are
built here from the sample libraries and hosted as release files of this fork.

## Rebuilding the built packs

These are developer tools; the app doesn't need them.

1. **Get the sources** into folders of their own:
   - VSCO 2 CE: `git clone --depth 1 https://github.com/sgossner/VSCO-2-CE`
   - VCSL: `git clone --depth 1 --filter=blob:none --sparse https://github.com/sgossner/VCSL`, then
     `git sparse-checkout set --no-cone` with the folders listed in `tools/build_vcsl.py`.
   - Salamander: `SalamanderGrandPiano-SF2-V3+20200602.tar.xz` from freepats.zenvoid.org.
2. **Make the SF2 files.** This needs Python 3 with numpy:
   - `python tools/build_vsco.py <VSCO folder> <out>`
   - `python tools/build_vcsl.py <VCSL folder> <out>`
   - The builders map file names to keys and velocity layers, keep the first round-robin take, find
     sustain loops for held instruments and bake a crossfade into them. They also check every sample's
     pitch against its name and print the ones that disagree. Both libraries name middle C as C3, and a
     few instruments differ; those are noted in the scripts.
3. **Compress to SF3** with `daw_sf3pack`, which is built with the unit tests (`build.ps1 -Tests`):
   `daw_sf3pack in.sf2 out.sf3 --quality 0.4 --name "…" --rename "Old=New"`.
4. **Check them** with `miditrack_tests`. Its test `NoteTrackSynth.SoundPackPresetsPlayCleanlyAndHeldOnesLoop`
   plays every preset of every pack in `.ai/soundpacks-out` through FluidSynth.
5. **Publish and list them.** Upload the `.sf3` files to the release that `catalog.json` points to,
   then update each entry's `size` and `sha256`.
