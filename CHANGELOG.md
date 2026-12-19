# Changelog

All notable changes to PxModRim will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added
- Interface-scale changes offer a **Restart now** action after saving, using the normal close and shutdown path. AppImage builds relaunch the AppImage itself.
- `--ui-scale N` (also `--ui-scale=N`) and `PX_UI_SCALE` temporarily override the saved scale; `--ui-scale 100` recovers from an unusable saved value. An existing `QT_SCALE_FACTOR` still takes precedence.

### Changed
- Dependency graphs use compact adjacency lists and allocation-free edge views instead of per-type hash sets. Metadata-cache lookups stream UTF-8 JSON rows from SQLite instead of retaining every payload, reducing memory use without changing the cache format or mod ordering.
- Settings identifies active interface-scale overrides and hides restart prompts while an override prevents saved changes from taking effect.
- The main window's initial size and position are clamped to the screen's available logical area. The layout's own minimum width (rail, sidebar and info pane) is not reduced, so very large interface scales on small screens can still make the window larger than the screen.
- Rewrote PxModRim in C++23 on Qt 6 (Qt Quick UI, QCoro coroutines) with CMake, replacing the Python/PySide6 implementation. User-visible behaviour is unchanged. Building from source now needs CMake 3.24+, Qt 6.8+ (CI uses 6.10.3), QCoro, pugixml, libzip and spdlog, see `AGENTS.md`; release packages are built from CMake install rules and Qt deployment tools.
- Re-implemented the RimSort-derived modules (XML conversion, game constants, About.xml metadata structures and parsing, startup-impact report parsing) independently of the original code, working only from the clean-room rewrite of their behaviour and the existing tests; their public interfaces are unchanged.
- Dropped the stale RimSort-derived attribution note from `README.md` and `NOTICE`; no RimSort code remains after the clean-room rewrite.
- Ported the Organizer rail view, folder dialogs, tree and filter models, tag editor, and auto-folder rule editor to the C++/Qt UI, retaining the existing QML behavior and adding Catch2 UI regression coverage.
- Pinned third-party CI and release actions to immutable commits without changing their selected versions.
- Removed unused Workshop injection imports and discarded callback results explicitly to satisfy static analysis.
- Removed dead code and collapsed single-use abstractions across core and UI (unused dialogs, widgets, QSS rules, test-only helpers, duplicate cached-database and mod-provider classes, nullable `ConfigService` paths); user-visible behaviour is unchanged. The undocumented `PX_SMOKE_EXIT_MS` environment variable is gone, and the app version now comes from `project(VERSION)` in CMake.
- Workshop cards are built from typed card data in one pass instead of repeatedly patching row maps, the mod information panel refreshes only the parts that changed (metadata, active order or diagnostics), providers take their metadata cache per discovery instead of through two channels, and the Organizer tree model takes ownership of the tree it displays instead of copying it.

### Fixed
- An invalid saved interface scale in `ui_prefs.json` now falls back to 100% instead of resetting every other UI preference.
- Wayland menus, tooltips and combo box lists stay anchored after moving or resizing their window and when Qt reuses a popup for another control. Popup anchors use the live QQuickWidget render offset and refresh before each native show, including with `QT_SCALE_FACTOR`.
- Malformed or unreadable community rules are ignored with a warning instead of failing the mod load, and rules that are no longer used are dropped so they cannot keep affecting diagnostics and sorting.
- Auto-sort no longer reads the live checker graph and rules from its worker thread, and a sort whose inputs change while it runs is discarded with a warning instead of overwriting newer user changes.
- An asynchronous startup failure (mod load or plugin init) now ends the application instead of leaving an open window with no running logic behind it.
- Workshop backend: Steam HTTP failures no longer reset the dependency crawler's cursor or pass for a complete dependency graph, and the legacy resolver uses the catalog's Steam transport and error classification.
- Moving from the Python app preserves dependency declaration order by rebuilding legacy metadata-cache rows from About.xml once.
- Snapshot discovery and retention follow Python's platform-specific filename matching, leaving unrelated case-mismatched files untouched on POSIX.
- Windows and macOS builds no longer fail on the renamed `Platform` enumerators; the UI-off configuration no longer builds UI tests; presets work with CMake 3.24; `just run*` launches the macOS app bundle; CI/release QCoro builds no longer require Qt WebSockets.
- Shutting down while a Workshop download is queued, logging in or running no longer leaves the catalog or Steam downloader coroutines touching freed objects.
- Concurrent Organizer folder moves can no longer create folder cycles; the move is validated against the committed tree.
- Auto-sort now resolves alternative package ids per dependency declaration instead of one shared substitute per missing id.
- Configuring the game path after a first run without one now initializes plugins (Organizer, Steam downloader) without a restart.
- The embedded Steam browser exposes its native bridge only to `steamcommunity.com`; deactivating a Workshop mod from it disables every installed copy; Organizer keyboard focus and range selection survive folder expansion.
- Mods with a parsed About.xml but no description no longer show the "invalid mod" text.
- Workshop backend: queue continuations are acknowledged only after they are re-queued, emptied collections drop their old members, picked collections honour version tags in the version filter, and failed search-index writes are retried by the crawler.
- Workshop backend validates picked-collection fields with the ES2022 own-property API.

## [0.3.2] - 2026-10-20

### Added
- Settings > General > Appearance: Interface scale (100–250%) enlarges text, controls, icons and rows together after restarting PxModRim.

### Changed
- Project license changed from LGPL-3.0 to GPL-3.0-or-later. Parts of earlier releases were derived from RimSort (GPL-3.0); `NOTICE` previously described RimSort as MIT-licensed, which was incorrect and is fixed.
- Install PxSteamDL from PyPI wheels instead of building it from GitHub source; supported platforms no longer need CMake or a C++ compiler for the downloader.

### Fixed
- Startup no longer crashes when the metadata cache holds entries in a shape this build cannot read (for example, written by another build sharing the config directory); those mods are re-parsed instead.

## [0.3.1] - 2026-10-13

### Changed
- Workshop backend avoids rebuilding full-text search for statistics-only updates and skips rewriting older items encountered at incremental indexing boundaries. Weekly full verification and cache freshness remain unchanged. Apply Worker migration `0008_search_fts_gate.sql` before deploying.
- Workshop backend logs actual D1 rows written by catalog cache, search index, query cache, collection summaries and legacy dependency cache operations.
- Workshop backend indexes one catalog page per scheduled tick to reduce D1 load.

### Fixed
- Direct launch recognizes RimWorld 1.7's Waylith executables on Linux, Windows and macOS, prefers them over leftover Unity files, and tracks the new `RimWorld` process name while retaining support for older versions.

## [0.3.0] - 2026-10-06
### Changed
- Workshop collections show their members' total size in MB and the game versions all members support (cards, banners and details) when the server knows them; the catalog stores both per collection once the members have been read (expiring after a day), and hides them otherwise.
- Workshop cards are shorter and show a two-line title, a plain-text summary, game-version compatibility and a single primary action; Discover shows wide collection banners above compact popular mods, and Installed is a multi-column grid of compact tiles with an active checkbox beside each title and an Update button.
- Workshop Back walks the detail history (a dependency's Back returns to the mod you came from) and is labelled with the previous page. All navigation goes through `modrim://` links — rail views, view shortcuts, Settings (`modrim://settings`) and Workshop tabs and pages (e.g. `modrim://workshop/mod/<id>`); opening a Workshop page from another one keeps Back history like a browser.

- Plugin settings live in each plugin's own `plugins/<name>.json` (`steam_downloader.json`, `workshop_catalog.json`), seeded once from the old `config.json` keys; plugins add their own Settings tabs, so the Settings dialog and the main window no longer refer to specific plugins.
- Workshop pages refresh in place when only item details change, instead of rebuilding every card.
- Collection members and a mod's required mods use the same rows as the Installed tab (active checkbox, thumbnail, author and size, Download/Update); collection members fill a multi-column grid above the description.
- Workshop detail pages: no boxes around the description and member lists; collections show the description first, with small "Jump to mods" / "Back to top" links when the description is long. The "Supports …" line is gone (versions join the tag line, e.g. "Mod · 1.6") and the incompatibility warning is just "Does not list your game version."

### Fixed
- Picked collection API responses now expose the stored `featured_rank` in lists, details and PUT results, so metadata editors can preserve the collection's existing featured ordering.
- On Wayland, QML tooltips, menus and combo box lists open again: every QML surface's window gets its top-level window as transient parent.
- Closing Settings no longer logs a burst of `Cannot read property … of null` QML errors.
- Collection download buttons show `Preparing…`, `Queued` or `Downloading` while the collection's mods are being planned or downloaded, instead of offering the download again.
- Collection banners show Installed (or Complete download when partly installed) as soon as the list loads, instead of only after opening the collection.
- Collections that declare the game version themselves (e.g. a `1.6` tag) are no longer flagged "No common version" because one member lists older versions; members without listed versions no longer constrain a collection's versions. Worker migration `0007_collection_compatibility.sql` recomputes the stored summaries.
- Cancel or Save in Settings no longer crashes the app (the dialog's QML was unloaded while its click handler was still running).
- Workshop catalog refreshes remove deleted, private, banned and other non-public Steam items from cached details and search, while failed refreshes preserve cached items and picked collections.
- Workshop Installed lists refresh immediately when the installed set changes while retaining the five-minute cache for unchanged sets; Deactivate removes every active copy, and Activate only this pack keeps dependents when a redundant copy is removed.
- Workshop downloads queued during auto-update no longer disappear after an earlier cancellation, and unavailable dependencies show a warning without preventing public mod details from opening.
- Organizer rule-editor UI tests wait for the modal window to become active before clicking its controls, avoiding lost initial clicks on macOS.
- QML menus, combo box dropdowns and tooltips open in their own window, so they are no longer clipped by the widget that hosts them (the header's launch-strategy menu and help menu).
- Workshop thumbnails and detail previews request display-sized Steam CDN images, avoid loading hidden previews and collages, and preserve existing URL queries and fragments when resizing.
- Workshop supported versions are deduplicated, sorted numerically, and shown once rather than repeated among category tags.
- Collection detail pages show member-image collages when no collection preview is available, including cached responses without thumbnail metadata.
- Closing the Workshop browser disconnects its core event subscriptions before Qt deletes its models, so queue cancellation during application shutdown no longer calls a deleted model.
- App header logo SVGs place decorative orbital arcs behind the PxModRim text, eliminating the accidental strikethrough appearance across letters at smaller sizes.
- Workshop Mods, Collections and Installed lists only keep the visible cards (and their images) alive, and hidden lists no longer keep their cards in memory, which cut memory use when switching tabs by tens of megabytes; the list scroll position is kept when returning from a detail page.
- Workshop Installed tab reuses the installed-mod list for 5 minutes instead of re-downloading and re-decoding about 2000 mods on every visit, and list cards no longer render their full descriptions (only the detail page does), so memory stays flat when switching tabs.
- Workshop cached Installed results reuse the displayed mod objects after unchanged refreshes and retain disk-loaded results in memory, avoiding a second full installed-mod list and repeated cache decoding.
- Workshop cards create button and badge tooltips only while hovered, reducing card memory without changing their appearance, action colours or accessible labels.
- Qt Quick Controls default to the customizable Basic style on every platform; UI tests allow slower CI rendering and wait for organizer rule-window activation before interacting.

### Added
- Native QML Workshop browser: Discover, Mods, Collections and Installed views, catalog filters and detail pages, dependency-aware mod/collection downloads into Local mods, compatibility warnings and updates for downloader-managed copies. Downloads queue in the background (progress in the header, results in Downloads) so browsing stays usable, pages show remembered results immediately and refresh in the background, and the Installed tab loads 48 mods at a time. Catalog URL defaults to `https://api.modrim.pyxiion.dev` and can be changed or emptied to disable network requests; no catalog descriptions execute as HTML and downloads never activate mods.
- Favourite Workshop collections: a star on collection banners and pages adds the collection to the Workshop's Favourites tab (`modrim://workshop/favourites`, newest first, searchable). Favourites are stored locally in `plugins/workshop_favourites.json` with the last seen catalog details, so the tab works without a network round trip.
- Settings and Help are pinned to the bottom of the left rail (the header no longer has a Settings button). The Help menu has Report issue, Log & system info, Open logs folder, Keyboard shortcuts, Check for updates and About, so they no longer need the Alt-only menu bar.
- Settings > Steam Workshop: `Proxy` (empty uses `https_proxy`/`all_proxy` from the environment), `Connect timeout` and `Stall timeout` for Workshop downloads. Changing them logs in to Steam again before the next download.
- Launch workflow: Play shows `Launching…` then `Running` and is disabled while RimWorld runs (tracked by process, for Steam launches too); a toast reports when the game closes or exits with a non-zero code.
- Settings > Launch: game arguments (also passed through `steam://run` for the Steam strategy), a wrapper command for direct launch (`KEY=VALUE` env vars, `%command%` placeholder, e.g. `gamemoderun %command%`), and what the window does after launch (stay open, minimize while the game runs, close).
- Pre-launch prompts for a mod list with errors, unsaved changes (saved before launch), and a game that is already running. Each has a "Don't ask again" checkbox and a Settings toggle.
- The left rail's collapsed/expanded state is remembered between sessions.
- Native Workshop cards display approval percentage with thumb icons, formatted vote counts, score, and mod file size.
- Installed Workshop mod cards and detail views provide Activate/Deactivate toggles alongside installed badges, keeping mods safe from accidental activation during download.
- Workshop tag filtering uses a searchable dropdown populated from known mod and collection tags, replacing free-text exact matching.
- Navigating back from Workshop mod details preserves the current tab, search query, active filters, and scroll position.
- Workshop and Mod Info share the same sanitized description pipeline and selectable rich-text description renderer.
- Release builds come in three variants across Linux, macOS and Windows (artifact names end in the variant): `NoWorkshop` (plain mod sorter without the Steam downloader, Downloads tab or any Workshop browser, and without building PxSteamDL), `SteamWorkshop` (downloader with the Steam web browser) and `NativeWorkshop` (downloader with the native browser, no WebEngine).
- Fully downloaded Workshop collections show Activate all / Deactivate all and Activate only this pack (deactivates every other Workshop mod, keeps local mods), matching the Steam web integration. Workshop buttons are colour-coded: Download blue, Update orange, Activate green, Deactivate red.

### Changed
- Updated PxSteamDL to 0.3.0: failed updates keep the previous item installed, concurrent downloads of one item are serialized by a lock, transient network failures are retried, and a failed item-details request fails only its batch instead of the whole download. Download progress uses the unpacked byte counters and cancellation uses `Result.cancelled`.
- A network failure in a Workshop download (`ErrorKind.NETWORK`) drops the Steam session so the next batch logs in again.

## [0.2.0] - 2026-10-05
### Added
- Settings > Steam Workshop: `Parallel mods` (1-8) and `Threads per mod` (1-16) control pxsteamdl download concurrency, with tooltips. Defaults are 8 and 1.

### Changed
- Linux release builds (AppImage, tar, deb, rpm) are built on Ubuntu 22.04 so they run on systems with glibc 2.35 or newer; the previous AppImage required glibc 2.38. CI fails the build if a bundled binary needs a newer glibc.
- `LICENSE` is now the unmodified LGPL-3.0 text so license detectors recognise it; the copyright header and RimSort MIT attribution moved to `NOTICE`.
- No Version Warning and Use This Instead databases load from cache instantly and refresh in the background (progress shown in the header) when missing or older than 1 day, instead of blocking startup.
- Organizer is the first view; its left navigation and right mod-info sidebar match Mods in width. Its search, folder actions, selection controls, and tree layout follow the #37 mockup while retaining the existing mod-info sidebar.
- Auto-folder rules show first-match and newly assignable mod counts without blocking the editor; folder expansion controls persist their state.
- Organizer auto-rules open in a centered, resizable window parented to the main window, with the rule list scrolling inside the window.
- Standard auto-folder rules come from popular Workshop collections: exact About.xml package ids for libraries, performance and quality-of-life mods, family prefixes for Vanilla Expanded (including Races/Quests/Storytellers), Alpha, Combat Extended and Dubs. Loose `framework`/`performance` name matching is removed to avoid false positives.
- Enabling mods places them next to load-order constraints and briefly highlights the new row.
- Active mod-list changes show an unsaved indicator and prompt to save, discard, or cancel before closing.
- Startup impact window redesigned: a last-launch summary bar (base game, mods, off-thread), a filterable ranked list of every mod with per-phase bars and expandable breakdowns, and a Phases view grouping game metrics into fixed categories (textures & audio, constructors, patches, defs & XML, deferred init) with per-phase mod lists and optional base-game contribution. Durations of a minute or more show as `4m 29s`.

## [0.1.0] - 2026-09-28
### Added
- Mod organizer (#37): SQLite-backed folder hierarchy, tags, placement rules, and tree resolver; QML TreeView with nested folders, search, source/status/tag filters, bulk toggles, folder actions, organizational drag-and-drop that leaves load order unchanged, the shared mod-info sidebar, and QML editors for tags and ordered auto-folder rules built on shared themed QML controls (`ui/components/controls`); an on-demand set of standard rules (Official, Frameworks & Libraries, Performance, Quality of Life, Vanilla Expanded, Alpha Mods, Combat Extended, Dubs Mods)
- Extended keyboard shortcuts (#35): search, mod toggling, fullscreen, view navigation, full metadata rescan, and a Help menu shortcut reference
- Mod list snapshots and rollback (#24): automatic timestamped backups of `ModsConfig.xml` before save and on launch, configurable retention, and a restore snapshot dialog in the File menu
- Persistent mod metadata cache (#29): SQLite-backed cache keyed by mod path and mtime to avoid re-parsing `About.xml` across launches, with automatic invalidation and corruption recovery
- Native packaging artifacts and CI release pipeline (#36): Linux AppImage/tar, architecture-aware
  .deb/.rpm, and Flatpak with common Steam/RimWorld access; Windows NSIS installer and portable zip;
  ad-hoc-signed macOS app zip and DMG, with optional Developer ID signing and notarization

- Versioning and migration system for config files and database schemas
- `core/migrator.py` — lightweight ordered step migrator
- `core/services.py` — `Service` protocol for `setup()` lifecycle
- Atomic config file saves (write to tmp, os.replace)
- Backup before migration (`config.json.bak.{timestamp}`)
- Managed `config.json` and `ui_prefs.json` use a top-level `schema_version` marker (currently `1`); unversioned files are migrated with a timestamped backup.

### Changed
- Workshop downloads use the [PxSteamDL](https://github.com/PyXiion/PxSteamDL) library instead of SteamCMD: anonymous login in about a second, parallel incremental downloads straight into the local mods folder with SHA-1 verification, and per-mod byte progress in the download queue. The SteamCMD installer, its settings section, the workshop symlink and the "validate downloads" preference are removed; old `steamcmd_prefix`/`validate_downloads` config keys are ignored
- Updated the PxSteamDL source dependency to its cross-platform Linux, macOS, and Windows implementation.

### Fixed
- macOS packaging preserves the `entrypoint` binary alongside its `PxModRim` runtime directory and records the correct `CFBundleExecutable`
- All six official Core/DLC mods (Core, Royalty, Ideology, Biotech, Anomaly, Odyssey) now show their names instead of "Unknown Mod Name"; stale metadata-cache entries are reparsed after upgrade
- Workshop downloads accept only numeric Workshop IDs; queued/downloading rows can no longer be removed mid-batch
- Mod description links restricted to HTTP(S); oversized `<size>`/`<indent>` values no longer crash rendering
- Saving `ModsConfig.xml` preserves unknown elements and attributes
- Startup no longer crashes on config failure cleanup, and closing the window during startup shuts down cleanly
- Closing the last window waits for asynchronous plugin shutdown before stopping the Qt event loop
- Plugins shut down in reverse dependency order
- Dependency cycle detection reports all overlapping cycles (SCC-based); sorting/cycle checks no longer hit recursion limits on long chains; tier sort no longer quadratic
- `About.xml` version keys match exactly (`v1.5` no longer matches `v1.50`); mods without `packageId` are invalid
- Stale time-analytics results no longer overwrite the selected mod; sidebar icons update with entries; proxy model keeps persistent indexes valid across filtering
- Startup-impact database writes are serialized

### Removed
- Unused per-mod `community_rules`/`user_rules` and `overall_rules` merge; unused `DownloadRunner` protocol
