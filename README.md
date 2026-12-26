# Job Sources

Choose which buildings a job takes resources from and stores them in.

In Kenshi the game picks the storage a worker takes water, ore or crops from, and the one the product goes to.
Job Sources adds a small **I/O** button to a job in the job list, and with it you mark the buildings that job may use.
It is a plugin mod for Kenshi, loaded by RE_Kenshi.

Source code: <https://github.com/alex0x12/kenshi-job-sources>

Nexus Mods page: <https://www.nexusmods.com/kenshi/mods/2372>

## Requirements

- Kenshi, Steam version. The GOG version has not been tested.
- RE_Kenshi (tested with 0.3.5).

## Installation

1. Install RE_Kenshi.
2. Extract the archive into `Kenshi/mods/`, so that you get `Kenshi/mods/JobSources/JobSources.dll`.
3. Enable **JobSources** in the mod list of the Kenshi launcher.

To remove the mod, disable it and delete the folder. Saves stay loadable.

## Usage

1. Select a character and open their job list. "Operating machine", "Hauling to" and automatic machine jobs get an
   **I/O** button next to the cross. It is highlighted when the job has marks.
2. Click it. A panel appears at the top of the screen, and badges appear over the buildings of the same base that fit
   the job.
3. Pick **Take from** or **Store in** and click a badge, or the building itself, to mark or unmark it. Hover a badge to
   see what is there.
4. **Done**, Esc or selecting another character closes the panel. It works while the game is paused.

The building the job is for is framed in yellow. The frame also shows while the cursor is over the job's **I/O**
button, which tells apart two jobs of the same name.

**Apply to all jobs with this resource** copies the marks to the character's other jobs that use the same resources.
**Clear** removes the marks of the side shown.

| Job | Take from | Store in |
|---|---|---|
| Operating a machine (mine, ore vein, farm, bench) | if it needs materials | its product |
| Automatic machine | - | its product |
| Hauling to | what the target holds or accepts | - (the target is the place) |

## How the marks work

- Marks belong to one job of one character. Without marks nothing changes, and NPCs are never affected.
- For a machine, farm or kitchen, a mark limits only the resources the marked building can give. Mark a water
  collector for a kitchen and water comes only from there, while vegetables come from wherever the game finds them.
- For "Hauling to", items are taken only from the marked buildings.
- Of several marked sources the character goes to the fullest, and keeps to it while it holds at least half of what the
  fullest one holds.
- When no marked source has the resource, the character moves on to the next job. A limited resource is not picked up
  from the ground for that job.
- The product goes to the nearest marked building with room. When all of them are full, the character moves on to the
  next job.
- What a character carries is not tied to a job: a job without "Store in" marks follows those another job of the same
  character has for the same resource. So does the game's "Ditch items" option.
- What a character fetches for one of their machines still goes into that machine, even when other places are marked
  for that resource. The job on that machine may also use what the character already carries.
- A one-off order (without Shift) for the same target follows the marks too.
- Deleting a job forgets its marks. The order of the jobs does not matter.

Marks are saved with the game, in `JobSources.txt` inside the save folder.

## Limitations

- The game never carries between two buildings of the same type, so those get no badge.
- Haulers do not take from a natural ore vein (the miner unloads it), so a vein only has "Store in".
- There are no rules by radius or "this building only", and no marks for construction materials, medics, guards and
  other roles.
- There is no minimum stock: with a single slow source marked, the character walks there for every unit.
- Squads with the autonomy of Squad Autonomy turned on get their work from that mod, which this version does not cover.
  Ordinary jobs work as described.
- Copying jobs with Kenshi Job Management does not copy their marks.
- The interface is in English only.

## Compatibility

Tested on the Steam version of Kenshi together with Squad Autonomy, AI Fixed, Kenshi Job Management, Better Storage
System and Dark UI. The GOG version has not been tested.

## Reporting a problem

Set `Log=1` in `JobSources.ini`, reproduce the problem and attach `JobSources.log` from the mod folder. Look through it
before posting: it contains the names of your characters.

## Building from source

The scripts build on Linux under Wine, with the Visual C++ 2010 x64 compiler that KenshiLib plugins need. Two folders
are not part of the repository; put them (or symlinks to them) in the repository folder, or set `KENSHI_BUILD_ROOT` to a
folder that holds both:

```
toolchain/msi/build/  Windows SDK 7.1 x64: headers and libraries
toolchain/msi/kb86/   KB2519277 vc_stdx86: CRT and STL headers, amd64 libraries
toolchain/msi/kb/     KB2519277 vc_stdamd64: x64 cl and link
toolchain/x-boost/    boost.zip from KenshiLib_Examples_deps, unpacked
deps/                 KenshiLib_Examples_deps (commit b566d74), cloned with Git LFS
```

Each MSI is unpacked with `wine msiexec /a X.msi /qn TARGETDIR=...`. Git LFS matters: the libraries in `deps/` and
`boost.zip` have to be real files, not pointers.

- `./build.sh` builds the mod folder into `build/JobSources/`.
- `tests/run.sh` runs the offline tests against a fake game.
- `python3 tools/check_imports.py build/JobSources/JobSources.dll <Kenshi folder>` checks every import against the
  game's DLLs.
- `./package.sh` makes the release archives in `dist/` from a committed state.

## License

GPL-3.0-only, see [LICENSE](LICENSE).

## Credits

- KenshiLib and RE_Kenshi by BFrizzleFoShizzle.
- [Squad Autonomy](https://github.com/Au2942/KenshiPlugins) by Au2942: the order of saving and the address of the
  Escape handler come from it.
