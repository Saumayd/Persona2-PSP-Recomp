# Persona 2 PSP Recompiler for Windows

### Optional Innocent Sin restoration

Choose the North American PSP ISO (ULUS-10584), then select **Uncensored
(JP PS1 BIN)**. In the file picker, choose your unmodified Japanese PS1
Innocent Sin (SLPS-02100) single-track BIN. Extract the BIN first if
archived. The CUE, fan translations and later PS1 revisions are unsupported.
Turn the checkbox off and back on to choose another BIN.

Select your save folder if you want to import progress. Choose **Build game**.
Setup creates a separate build for this selection and leaves both discs intact.
The patch restores 41 story name references, two battle speaker labels, the
original portrait and symbols in four map events. It preserves the English
localization and uses the PS1 artwork at its original level of detail.
For the original artwork, leave optional texture packs off during comparison.

### Updating to the Windows v1.2 graphics fix

Extract this ZIP into a **new folder**. Open the new launcher and choose
**Build game** with your original ISO and the same patch choices for each
game. **Play last build** alone starts the old executable. Keep the existing
Games folder and back up your saves before upgrading. This build restores
black backgrounds, color tints and fades on sprites without vertex colors.

Use **Open setup log** to review the current build. The prior log is kept as
`Setup.previous.log`. If a download fails, retry with the same selections.
Verified downloads are reused. Keep the Games folder because it contains
your saves. Moving to a new source folder refreshes the CMake configuration
with CMake 3.24 or newer.

If colours still look washed out, close the game, then use **Video
test** on the last build. Compare neutral Vulkan with software rendering
in the same scene. These launches disable settings writes and auto-save.
Use **Play last build** to return to your normal settings. Report the disc
ID, scene, GPU and differences between modes. Check logs for private paths
before sharing them.

For the experimental music and event tools, see
`source/profiles/p2_common/RESTORATION.md` in the ZIP.

1. Extract the whole release ZIP and open **Persona2Recompiler.exe**.
2. Select your **PSP game dump** in ISO format. The launcher identifies the
   game and region, then shows compatible patches. Select a PSP save folder
   or memory-stick backup if you want to import saves.
3. Select **Build game**. On the first run, setup downloads the compiler and
   libraries, then builds the game locally. Leave the window open until it
   finishes. Select **Play last build** to launch it or **Open build folder**
   to find the game files.

Use 64-bit Windows 10 or 11 with internet access for the first build.
The initial compiler download is about 300 MB. Optional packs and game
builds use additional space. The setup cache and built games are under
`%LOCALAPPDATA%/Persona2Recompiler`. Your source ISO and saves are read
locally. Rebuilding with the same patch selection reuses the existing game
directory and preserves occupied save slots.

| Game | Disc IDs the launcher accepts | Optional patches |
| --- | --- | --- |
| Innocent Sin | ULUS-10584, ULES-01557, NPJH-50329, ULJM-05759 | North America: Japanese voices, portraits and Xbox prompts. North America and Europe: HD interface and Climax Theatre. Europe: French translation (v1.2.1) (adds the French HD add-on when combined with HD interface). |
| Eternal Punishment | NPJH-50581, ULJM-06081 | English translation for NPJH-50581. HD textures, Xbox prompts and the HD opening for the Japanese editions and translated builds. |

The portable compiler uses SHA-256-pinned native UCRT64 packages from
[MSYS2](https://repo.msys2.org/mingw/ucrt64/). Setup downloads PSPDecrypt,
DXC, xdelta, and translation patches from their GitHub projects as needed.
Optional GameBanana packs use its download API. The Eternal Punishment HD
texture archive comes from the author’s [PPSSPP forum post](https://forums.ppsspp.org/showthread.php?tid=28838).
Downloaded patches and tools are checked before use.

For a clean European **ULES-01557** Innocent Sin ISO, select **French
translation (v1.2.1)** to apply the pinned [Grimoire du Cœur translation](https://personalegrimoireducoeur.fr/p2is/).
If you already applied the translation yourself, select the translated ISO
and leave the French checkbox clear. Build Climax Theatre separately with
a clean ISO.

Select **Climax Theatre** and point the saves picker at your original
memory-stick backup for all eight **Imported Films**. Setup looks for
`PSP/GAME/NPJH50329` containing `PARAM.PBP` and `quest01.EDAT` through
`quest08.EDAT`. It can also find an `NPJH50329` folder beside the ISO.
The enabler can be built with the ISO alone. The original quests are
required to play Imported Films.

Press **F1** in the game to choose software rendering, Direct3D 11,
Vulkan, or Direct3D 12, and to control frame generation and HD textures.
**HD Textures** loads installed texture packs only; textures without a
replacement stay untouched unless you choose **HD Detail 2x (Smooth)**
under **2D Filter**.
Change the prompt style to the PSP original if you want the downloaded
Xbox prompt art to take precedence over the built-in overlay.
With **Auto-Save & Quick-Resume** checked in the launcher, press **F5**
to quick-save, **F9** to load the latest save state, or configure auto-save
intervals and resume prompts under **F1 -> [2] System**.

The last run's detailed log is stored at `%LOCALAPPDATA%/Persona2Recompiler/Setup.log`.

[Upgrading from the first Innocent Sin ZIP](UPGRADE_FIRST_WINDOWS_BUILD.md).

## Optional Python decryptor

In the launcher, open **Decryptor** and select **Use a trusted local Python
script**. Choose your script and the Python executable from the environment
where its dependencies are installed. The [reference script](https://github.com/Grimoire-du-Coeur/P2-IS-FR-PSP/blob/main/p2is/outils/decrypt_eboot.py)
uses `cryptography`. Keep your script and any keys local. Setup runs the
selected script only for an encrypted executable. The default is PSPDecrypt.

The reference matched PSPDecrypt byte for byte on the tested encrypted
North American Innocent Sin (ULUS-10584) and Japanese Eternal Punishment
(ULJM-06081) dumps. An English-patched Eternal Punishment dump was also
tested and its plaintext executable was preserved.

## Installing HD texture packs manually

If a download times out (for example MEGA for Eternal Punishment HD v0.50), you
can install a pre-downloaded PPSSPP pack with **no rebuild required**:

1. Download the pack ZIP or extract its folder (containing `textures.ini` and PNG files).
2. In `Persona2Recompiler.exe`, select your built game under **Installed games**
   and choose **Tools → Install HD texture pack (ZIP / folder)...**.
3. Alternatively, copy the files directly into:
   - `<your-build>\build\bin\textures\<DISC_ID>\` (e.g. `NPJH50581`, `ULUS10584`, `ULES01557`), **or**
   - `%USERPROFILE%\Documents\Persona2\textures\<DISC_ID>\`.
4. Press **F1** in-game and ensure **HD Textures** is set to **On**.

CLI equivalent:

```powershell
python profiles\p2_common\tools\p2_mods.py --game-dir "<build>\build\bin\game" install-pack --archive "C:\path\to\pack.zip"
```

## Build-time code mods (`p2mod.json`)

See [MODDING.md](MODDING.md) for the opt-in C++ code mod loader specification
(**Tools → Select code mods folder...** or `--code-mods`). Only use mods from
trusted authors.

## Windows Defender false positives

Release executables (`Persona2Recompiler.exe`, `DiscInspector.exe`) are
unsigned open-source binaries compiled on GitHub Actions, which can occasionally
trigger heuristic detections in Microsoft Defender. Before running any release:

- Verify the ZIP checksum against the published `.sha256` file:
  `Get-FileHash .\Persona2-PSP-Recompiler-v1.2.4-win64.zip -Algorithm SHA256`
- You can inspect and compile the launcher yourself from `source/profiles/p2_common/tools/SetupLauncher.cs` using the built-in .NET Framework `csc.exe`.
- If Defender quarantines a verified release, you can submit the file as a false positive to [Microsoft Security Intelligence](https://www.microsoft.com/en-us/wdsi/filesubmission).
