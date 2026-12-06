# Shipped shader storage (Android)

The first time the game draws with a shader or pipeline, the phone translates it and compiles it. Doing that during
play causes hitches. The fix is to ship what the game needs, so the phone creates it at start-up instead.

## What is shipped

Two files per title, made on a phone during a play session:

- `<title>.fbo.vk.xpso` or `<title>.fsi.vk.xpso`: the pipeline descriptions the game used (driver independent).
- `<title>.xsh`: the translated shader ucode (driver independent).

They live in `files/cache/shaders/shareable/` on the phone. They are NOT part of the APK or the repo: they are derived
from the game, like `default.xex` and `data.cpk`. The VkPipelineCache (the driver's compiled blob) is not shipped: it
depends on the phone's driver and is made on each phone.

## How to make them (one play session)

1. Install the build with the fixes of this change and play the levels you want to cover (the title screen, a stage,
   the special stage). Every pipeline the game creates is written to the storage files.
2. Close the app normally (Back out of the game or use the system close) so the writer flushes.
3. Copy the files from the phone (`files/cache/shaders/shareable/`, with a file manager or USB) to a folder called
   `shipped_shaders` next to the game (`game_root/shipped_shaders/`), keeping both `.xpso` and `.xsh`.
4. Start the game again. The log should show, in order:
   - `[shaders] copied the shipped ... to the cache` (once, the first start);
   - `Pipeline storage ...: N descriptions on disk` with N close to the number of pipelines of the previous session;
   - `Created N graphics pipelines from Vulkan storage` (the start-up creation).

## What to check in the log

- During play, `Creating graphics pipeline state` should stop, or be far fewer than before (the last test had 102 in
  play, after two minutes).
- The start-up creation takes time before the title screen; that time is the price, and it is paid once.

## Caveats

- The files are tied to the build: a new shader library or renderer change needs a new session to regenerate them.
  A stale file is ignored for the pipelines it cannot use (the game checks each description).
- The copy replaces a cache file only when the shipped one is larger.

## The "Compiling shaders" screen

At start-up, the stored pipelines are created on their own thread while a progress screen shows
`Compiling shaders... done / total`. The game starts when they are done. The screen only appears when there are
stored pipelines to create: a first start with no shipped cache and no earlier session shows nothing.

Limit: the screen can only compile what is known. A shader or pipeline the game has never used (no shipped cache, no
earlier session on this phone) is not in the list yet, so it still compiles during play the first time it is needed.
A play session through every stage fills the list; the shipped cache lets a new phone start with it complete.

## Route B: inside the APK (2026-12-03)

Route A above (a folder next to the game on the phone) still works. Route B puts the same files into the APK, so a new
build starts with them and the phone does not need the folder:

1. Play once with the build (every stage you want covered). Close the app normally.
2. Open the phone's file manager at `Android/data/com.s4ep1.nx/files/shaders_export/`. The app copies the stored
   files there at each start. Keep the `.xpso` and `.xsh` files.
3. Zip them (the zip can hold them at any depth) and host the zip where the build can download it. Set that URL as the
   repository secret `SHIPPED_SHADERS_URL`. The URL never goes in the repo (game-derived data, like `GAME_XEX_URL`).
4. Build the APK (`android-native.yml`): the step "Shaders precompilados desde secreto" puts the files into
   `android/app/src/main/assets/shipped_shaders/`. That folder is in `.gitignore`.
5. Install the APK. On the first start of that APK version, `GameActivity` copies the files to
   `<external files>/shipped_shaders` (a marker `.apk_version_N` names the version). The game then copies them into
   its cache at start-up, as in route A.

What to check in the log: `[shaders] copied the shipped ... to the cache`, then `Pipeline storage ...: N descriptions on
disk`, then the start-up creation. In play, `Creating graphics pipeline state` should be far fewer than the 112 of the
2026-12-02 session (the first two minutes).

Caveats for route B:
- The descriptions and the shader ucode are checked record by record (a hash each). A new build that changes the
  shader translator makes some records fail the hash, and the reading stops there (the log says where). Records
  before that point still load. A new play session after such a build refreshes the zip.
- The first build with route B has no zip until someone has played once and hosted it. Until then the APK is built
  without the files.
- The VkPipelineCache (the driver's compiled blob) is still made on each phone; it is not in the zip.
