# Changelog

All notable changes to 4PlayersCoop are documented here, following [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [1.1.0]

### Added

- Configurable health bars for P1–P4 on the side HUD, overhead or both. Bars can be hidden independently of player tags.
- Ammo Display with total ammunition, reload, unarmed and empty states. Optional Infinite Ammo gives P2–P4 unlimited reserve while retaining reloads.
- Persistent Friendly Fire and manual or automatic P2–P4 revival settings. Manual revival is the default.
- Q/E target switching for keyboard and mouse players in P2–P4, on foot and as passengers.
- Solo Dynamic Camera and single-device Testing through the standard launcher.
- Paired Windows x64 and Corresponding Source packaging with pinned dependencies, automated regression checks, file inventories, checksums and shared build provenance.

### Changed

- Dynamic Camera starts with the first clone and restores the original camera after the last removal. Manual overrides apply during the current session.
- The Mod Menu has a new visual design with compact headings and separators that group player controls, display settings, gameplay options and secondary features. Player numbers stay consistent across creation, removal, revival, Testing, tags and targeting.
- Downed clones leave the active team. Their bodies remain available for revival or removal while present. After P1 respawns, team reunion, revival and camera recovery happen in stages.
- The launcher verifies the host, ScriptHook core and plugin as a matched set using co-op ABI 1.8 and package hashes.

### Fixed

- Restored keyboard access at startup and for P1 with a controller selected. Assigning keyboard and mouse to a clone now excludes P1 immediately, including after creation and shortcut changes.
- Device shortcuts respect reservations and save assignments. Disappeared actors release devices while pending spawns and revivable bodies keep theirs.
- Creation now guards against duplicate late spawns, allows retries after confirmed failures and isolates unresolved requests to their original slot.
- Removal immediately excludes departing clones from play and indicators, waits for a valid script context and supports retries and late confirmation. Cleanup diagnostics include timing and ownership information.
- Borrowed NPCs regain their original behavior and relationships. Story character removal checks identity. Appearance changes track the outgoing actor until cleanup completes.
- Player tags stay visible while the menu is open. Overlay fallback keeps the menu usable when possible and releases input if rendering stops.
- Auto-aim tracks crouching teammates, skips animals and ranks eligible teammates and NPCs consistently. Directional switching no longer skips NPCs or repeats while the stick is held. Friendly Fire targeting handles crowded areas and standard-camera interactions.
- P1 releases aim on equipment changes and retries unconfirmed aim poses. On-foot firing works independently of the pose and uses the weapon muzzle when available.
- Clone firing now checks native ammunition consumption before applying assisted damage, including the last round. It guards against duplicate hits and ammo deductions, blocks empty or unreadable stock with Infinite Ammo off and avoids refills on equip retries.

## [1.0.0]

See the [original release notes](https://github.com/vyksav/4PlayersCoop/releases/tag/v1.0.0).
