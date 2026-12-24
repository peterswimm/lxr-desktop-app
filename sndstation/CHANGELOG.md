# Changelog

## Unreleased

- Packaging: the old-name transitional packages lxr and lxr-sndstation are no longer built; install toilville-sndstation-lxr.

## 0.2.0-beta.5 (2026-12-23)

The package is `toilville-sndstation-lxr` 0.2.0~beta.5-1.

For a player:

- **Home menu.** A Menu tap opens the home menu: Return, Font and Quit. Up and Down pick, A does the row, B or another Menu tap closes it. Before, a tap did nothing. Another button pressed while Menu is down cancels the tap and the hold, so Menu + Volume is brightness only. Not yet tried on a handheld.
- **Font list.** PROJECT's Font row lists Atkinson Hyperlegible, then every family in the shared user folder (`~/.local/share/fonts`) and the system's font folders. A pick is drawn in at once. A family wider than Atkinson is drawn smaller, sized to fit the screens laid out for Atkinson, and the sample line in the list is drawn whole.
- **Fonts.** LXR is drawn in Atkinson Hyperlegible Next and Mono, Fux Capacity's faces, in place of Open Sans. Without them it does not start.
