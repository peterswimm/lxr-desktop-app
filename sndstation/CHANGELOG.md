# Changelog

## 0.2.0 (2026-12-23)

The package is `toilville-sndstation-lxr` 0.2.0-1, the first release out of beta. It sorts above every 0.2.0~beta package, so a unit on a beta takes it on its next update.

For a player:

- **Projects.** PROJECT gains Load and Save as. Save as names the project with the on-screen keys and saves it in `~/.local/share/lxr/projects`; from then on that file is the one saved every 30 seconds and on quit, and it is open again at the next start. Load lists the untitled session, your projects and the starter projects; the project open is saved before another opens. In the list X renames a project and Y, pressed twice, deletes one that is not open, into `projects/.deleted`. Not yet tried on a handheld.
- **Starter set.** A new session starts with sixteen patterns of our own on the init kit: house in 1-4 (pattern 1 is the demo beat it started with before), techno in 5-8, breakbeat in 9-12 and electro in 13-16. The read-only starter projects STARTER SET, HOUSE, TECHNO, BREAKBEAT and ELECTRO open as your own copy, MY HOUSE and so on.

For a packager:

- The old-name transitional packages lxr and lxr-sndstation are no longer built; install toilville-sndstation-lxr.

## 0.2.0-beta.5 (2026-12-23)

The package is `toilville-sndstation-lxr` 0.2.0~beta.5-1.

For a player:

- **Home menu.** A Menu tap opens the home menu: Return, Font and Quit. Up and Down pick, A does the row, B or another Menu tap closes it. Before, a tap did nothing. Another button pressed while Menu is down cancels the tap and the hold, so Menu + Volume is brightness only. Not yet tried on a handheld.
- **Font list.** PROJECT's Font row lists Atkinson Hyperlegible, then every family in the shared user folder (`~/.local/share/fonts`) and the system's font folders. A pick is drawn in at once. A family wider than Atkinson is drawn smaller, sized to fit the screens laid out for Atkinson, and the sample line in the list is drawn whole.
- **Fonts.** LXR is drawn in Atkinson Hyperlegible Next and Mono, Fux Capacity's faces, in place of Open Sans. Without them it does not start.
