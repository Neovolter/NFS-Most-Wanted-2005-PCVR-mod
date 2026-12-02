# What's new

## v0.32: the merged version

v0.32 puts the two newest versions of this mod together and fixes the problems that came up when
combining them:

- **cook1e0's v0.30.0**: the original mod
  ([mw2005-immersion-pack](https://github.com/cook1e0/mw2005-immersion-pack)).
- **spinesplitter's v0.31**: a separate fork
  ([nfsmw05-mod](https://github.com/spinesplitter/nfsmw05-mod)). It was built from the older
  v0.29.0, so it never had cook1e0's v0.30.0 improvements.

Jump to your case:

- [You played cook1e0's v0.30.0](#if-you-played-cook1e0s-v0300)
- [You played spinesplitter's v0.31](#if-you-played-spinesplitters-v031)
- [New in v0.32 itself](#new-in-v032-itself) (both cases get these)

### Read this before you upgrade

- **VR: crash and chase cutscene cameras are on now.** Before, the game's third-person crash
  camera, pursuit-breaker cutscenes and cop chase cameras were always blocked in the headset, so
  the view never left the car. In v0.32 they're **allowed by default**. To get the old behaviour
  back (recommended if sudden camera jumps make you feel sick), set **F4 > VR > Third-person
  cinematic cameras** to off, or `CinematicCameras=0` in `scripts\nfsmw_vr.ini`.
- **More traffic by default.** Offline races and free roam ask the game for 3 times more traffic,
  and races have a minimum traffic level. For the game's normal traffic, open **F4 > Traffic and
  HUD** and set *Offline traffic multiplier* to 100% and *Offline race traffic floor* to -1.
  Drag races always keep their normal traffic.
- **Career races have 12 cars (11 opponents).** This covers Career Sprint, Circuit and Speedtrap.
  Blacklist (boss) races and the first five story races keep their normal opponents. There's
  currently **no setting to turn this off**.
- **Neither of these traffic and grid changes has been fully tested in game.** If a race
  misbehaves, back up your save first and test there.
- **The Extra Options plugin isn't switched on automatically.** It's bundled, but you have to
  run `Install-ExtraOptions.ps1` once (see `EXTRA-OPTIONS.md`).
- **The animated driver needs model files that aren't included** (see `drivermod\README.txt`).
  Without them the option does nothing.

---

## If you played cook1e0's v0.30.0

Everything you had is still there. On top of that you get spinesplitter's v0.31 features and the
v0.32 fixes.

### From spinesplitter's v0.31

**Races and traffic** (F4 > Traffic and HUD)
- **More traffic**: *Offline traffic multiplier*, 100% to 1000% (3x by default). It works in
  offline races and free roam, but not in drag races or online. It asks the game to spawn more
  cars; the game's own limits still apply, so it's not a guaranteed number of cars.
- **Minimum race traffic**: *Offline race traffic floor* (75 by default) means even a race with
  no traffic gets some. -1 keeps each race as the game made it.
- **Full Career grids**: 11 opponents in Career Sprint, Circuit and Speedtrap. See the note
  above.
- **Career opponent speed**: *Career opponent speed*, 25% to 200% (100% = normal). It makes Career
  rivals drive faster or slower, in corners too. You, the police and traffic aren't affected.
- **Tollbooth time bonus**: up to 300 extra seconds at the start of a tollbooth race (0 by
  default).
- **Extra Options**: the popular *NFSMW Extra Options* plugin is bundled, with its own page in
  F4. Quick Race allows up to 15 opponents and has traffic presets. After installing it, settings
  apply when you restart the game.

**Driving** (with the mod's wheel and pedal controls)
- **No automatic braking.** The game used to brake the car by itself when you let go of both
  pedals at low speed. Now the car coasts or rolls like a real one. Classic input is unchanged.
- **First gear while rolling back.** You can put it in first while still rolling backwards slowly
  (up to 12 km/h), e.g. on a hill start. The clutch rules still apply.
- **Smoother tyres at very low speed.** When parking or setting off (below about 18 km/h), the
  game's own low-speed tyre grip is blended in, so the car doesn't twitch or slide strangely.
- **Wall damage.** Hitting walls causes slightly more damage than other hits, and a blown engine
  now counts as a totaled car.
- **Smoke.** The engine smoke trail can be set much higher (up to 5 instead of 1).

**Telemetry panel** (Right Shift)
- The panel shows what you're actually doing: your steering wheel angle and your gas, brake,
  clutch and handbrake pedals.
- The physics log is only written while the panel is visible, so the log file stays small.

**VR**
- **Animated handbrake and gear lever.** In **F4 > VR > Triangle editor**, mark a car's handbrake
  and gear lever. The handbrake then lifts with your handbrake input, and the gear lever moves
  when you press your sequential shift up and down buttons.
- **Experimental animated driver**: hands that follow the steering wheel, gear lever and
  handbrake. It's off by default and needs model files that aren't included.
- **Mirrors cost less performance**, and the log reports frames that miss the headset's time
  budget.

**Force feedback**
- **Better kerb detection** (*Kerbs and bumps*). Short hits aren't missed any more, each front
  wheel is detected on its own, and a long compression doesn't kick the wheel over and over.

### New in v0.32
See [New in v0.32 itself](#new-in-v032-itself) below.

---

## If you played spinesplitter's v0.31

Your traffic, Career, opponent speed, Extra Options, kerb, animated lever and animated driver
features are all still there. On top of that you get cook1e0's v0.30.0 improvements, which v0.31
didn't have, and the v0.32 fixes.

### From cook1e0's v0.30.0

**VR**
- **Sharp in-car display.** The minimap, cop radar, speedometer, pursuit info, leaderboard and
  messages on the in-car display are drawn from the game's own HUD, part by part, instead of cut
  out of a blurry picture of it. Your layout stays the same, just sharper.
- **Cop radar fixed.** The radar's dotted strip now shows on the display, and half-transparent HUD
  art (the radar's glow, menu backgrounds) is no longer shown at a fraction of its strength.
- **Display placement for every car.** Each car starts with its own in-car display position, and
  F4's "back to default" returns to it.
- **Per-car steering wheel position** in F4.
- **Mirror glass and cockpit fixes** for the Murcielago, CTS, Corvette C6.R, Carrera GT, Camaro,
  Punto and Cayman S.
- **Better spectator view.** `SpectatorPreset=broadcast` gives a steadier 16:9 view for watching
  or recording, and `SpectatorWidth=0` makes the window borderless and fill the monitor.
- **Widescreen fix.** It ships with `FixHUD = 0`, which is what VR wants. If you play flat on a
  widescreen monitor, set it to 1.

**Gameplay**
- **Traction control.** The traction control slider now really controls the game's traction
  control.
- **Per-car settings.** Car character and the tyre sliders can be set for each car separately.
- **Physics profiles** save the car's real weight distribution.
- **Crash fix.** A crash in the downforce log is fixed.

**Force feedback**
- **Road rumble is back.** v0.31 had removed it; see below.

### Removed from v0.31
- **Research and backup files** in the main folder are gone: notes, disassembly, patches, backup
  copies and one-off installer or test scripts (about 19,000 lines). The features they belonged to
  are built into the mods, so nothing you use is lost.
- **The opponent skin fix installer is gone.** It only switched on an Extra Options setting. To
  fix opponents missing body panels, set `CarSkinFix = 1` under `[Fixes]` in
  `scripts\NFSMWExtraOptionsSettings.ini`, with the game closed.

### New in v0.32
See the next section.

---

## New in v0.32 itself

### New and changed features
- **VR: Third-person cinematic cameras** (F4 > VR, `CinematicCameras`). This is a new switch for
  the game's crash camera, pursuit-breaker cutscenes and chase cameras in the headset. It's **on
  by default**; see [Read this before you upgrade](#read-this-before-you-upgrade).
- **FFB: road rumble is back** (F4 > Force feedback > Road rumble, off by default). It's the
  game's own vibration for the road surface under your front tyres, such as rumble strips and
  cobbles.
- **FFB on more wheels.** Some wheels have their force motor on a different axis than their
  steering. The mod now drives the motor's own axis, and if the wheel refuses it, falls back to
  the steering axis automatically.
- **Downforce switch is back** (F4 > Physics, `DownforceSquared`, on by default). Off gives the
  game's original downforce, which is already strong at low speed.
- **Gravity for all cars** now only changes the gravity of cars, not of other flying physics
  objects.
- **Race traffic floor in the settings file.** The default settings file has the
  `RaceDensityFloor` line again; it was missing even though the mod uses it.

### Bug fixes you might notice
- **Side mirrors show the correct side.** Both earlier versions had their own mirror fix, and with
  both applied, the mirrors flipped back the wrong way. Now the left mirror shows the left and
  `MirrorFlip` works as described.
- **The car no longer stays frozen.** The F4 menu and a totaled car both block the car's controls,
  and they could get in each other's way. That could leave the car stuck after closing F4, after
  a repair, or at the start of a race.
- **No stuck pedals or steering after changing bindings** in F4. The old inputs are released, and
  your clutch calibration is kept when you change other bindings.
- **The game's pedal deadzone comes back** if you unbind your pedals or switch to classic input.
  Before, it stayed removed until you restarted the game.
- **Typos in the .ini files are safe.** A value like `0.5x` or `abc` now falls back to the default
  instead of being read as 0 or nonsense. This covers all three mods, physics profiles, car
  groups and bindings. Clutch bite points that cross each other are reset to safe defaults.
- **F4 menu:**
  - The settings preview on the main page can't be changed by accident any more.
  - "Back" returns to the right page.
  - A duplicated pair of steering wheel rows is gone.
  - The animated driver page says that its files aren't included.
- **In-car display:** a HUD part that can't be moved to the display stays on the floating HUD
  instead of disappearing.
- **Fewer crashes:**
  - Hitting a car or object that the game has just removed.
  - The damage and heat meter after menus unload the HUD.
  - A damaged game file when building the HUD icons.
  - The mouse wheel in F4 after the game window is recreated.

### VR stability
- **Alt-tab, resolution changes and headset reconnects** are handled much more safely. Mirrors,
  the spectator window, the in-car display and the frame timing tool no longer use graphics data
  that the game has already thrown away.
- **A dropped frame instead of a broken image.** If the graphics card can't confirm a frame is
  finished, that frame is skipped rather than showing a broken image in the headset.
- **Lost tracking is ignored.** Bad tracking data from the headset, or extreme values for
  `NearZ`, `WorldScale` or the field of view in the ini, are ignored instead of breaking the view.
- **Crash reports are safer.** The crash logger can no longer crash while writing a report.
- **The animated driver and levers are faster.** Their shape is worked out once per frame for
  both eyes, and the lever positions are remembered instead of searched for every time.

### For people who build the mod
- **Linux build.** `build_linux.sh` and `package_linux.sh` build all three mods on Linux with
  MinGW-w64. The VR mod now compiles with GCC as well as Visual Studio. The zips and the version
  shown in F4 are named after the latest git tag, and the ASI-plugin zip includes the widescreen
  fix (pass its folder to `package_linux.sh`).
- **Newer compilers.** The Windows build scripts work with GCC 16.
- **About 20 new automated test files** cover settings parsing, bindings, menus, the HUD, race
  start, mirrors, the spectator view, device resets and headset failures.
- **Release zips** include `HOW-TO-INSTALL.txt` and this file. A standalone-DLL zip (no ASI
  loader needed) is offered next to the usual ASI-plugin zip. It has no widescreen fix, which the
  VR mod needs, so VR players should use the ASI-plugin zip.

---

Older versions: cook1e0's full history is in [release/FIXES.md](release/FIXES.md).
