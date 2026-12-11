# Playing in a browser

[← Full player guide](README.md) · [Gallery](graphics.md)

[Play the browser game](https://xberenguer.github.io/phoenix-link-confucius-say/). The build adapter is in `browser/` and the hosted game uses the verified `demo/` bundle from the [latest stable GitHub release](https://github.com/xberenguer/phoenix-link-confucius-say/releases/latest). You can also run `python3 -m http.server --directory demo 8080` from the repository root and open the local page.

The browser compiles the C++ Engine, UI and audio programs to WebAssembly. Its buttons represent the Stick controls around the 240 × 135 game. No connected Stick, account or game server is needed.

## Controls

<img src="media/gameplay/screens/menus/rules-1.png" alt="The actual in-game How to Play page, opened through Game Rules" width="720" height="405" loading="lazy">

On a computer, **Space** is blue, **Enter** or **→** is grey, and **Escape** opens or backs out of the menu. The on-screen buttons work by touch too.

Blue spins/selects; holding blue toggles autoplay. Grey opens the wager panel or moves menu focus. Holding grey on the first denomination screen toggles volume between 10% and 100%. A brief percentage and click confirm the change. After setup, holding grey returns from the wager panel to the game or opens Game Menu from gameplay. Double-grey opens the live Jackpots board. Rotation is in Settings → Display → Flip Screen. See [controls](controls.md).

A click or tap may be required before browser sound can start. The Sound menu controls master sound, stops/landings and volume. Opening a menu pauses the current feature and its music; returning resumes their existing positions. Sound-menu auditions preserve the paused tune. Switching tabs keeps play and sound running, including autoplay. If the browser or operating system suspends audio, the game pauses with it; return and tap the game if prompted.

## Fresh sessions

<img src="media/gameplay/screens/primary/startup-denomination.png" alt="The actual denomination screen shown at the start of a fresh session" width="720" height="405" loading="lazy">

The [first-game walkthrough](README.md#your-first-game) shows the denomination, wager and voucher steps together.

Each reload, new page instance or new build opens the denomination chooser with **zero balance**. Select a wager, then press blue at the reels to enter a custom voucher amount. Progress is held in that live page only. There is no saved-game upload, download or restore and no shared bank with a Stick or another tab.

Static asset caching is separate from game state. Once the complete bundle is cached, its files can be available offline; reloading those files still creates a new game. The first load needs the bundle to be available. Online updates install a complete new bundle, then refresh older game tabs. Offline play retains the last complete cached release.

## Randomness and errors

WebCrypto supplies fresh entropy to the same AES-256 CTR_DRBG service used by native code. If the API is missing or fails, play stops without a new committed outcome. No clock or weak random fallback is used. A reload starts a new session rather than recovering the interrupted round. See [fresh sessions](saving.md) and [math](math-and-evidence.md).

## Audio and platform scope

WebAudio submits the C++ cue/music banks through the browser adapter. Browser mixing, output latency, resampling, speakers and scheduling can differ from the Stick. This is not a claim of recovered manufacturer audio or identical physical acoustics.

Current checks cover real WebCrypto startup, controls, fresh reload and random-source failure behavior. Host/Wasm provider and Engine fixtures agree, and the target build passes; physical hardware claims are listed separately in [current release notes](../CHANGELOG.md#validation). Browsers/devices outside the exercised tests remain unverified.

## Hosting and building

GitHub Pages serves the static HTML, JavaScript, Wasm and assets. The README's preview links to this page because GitHub Markdown does not run the game scripts. See [GitHub Pages](https://docs.github.com/en/pages/getting-started-with-github-pages/what-is-github-pages) and the [browser build README](../browser/README.md).

The bundle's `PROVENANCE.json` records its code/asset identity. Match it to the current release rather than inferring a version from an older browser cache. Build validation and hosted deployment are separate steps.
