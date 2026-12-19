# What to test

Merge in this order, then update the editor once, from the last merge. Each pull request’s base is the previous branch, so GitHub will show only that build’s own changes.

1. Pull request **#4** (Build 2, catalogue and apron spawn) into `main`.
2. The Build 3 pull request (paint, config, transform, copy, grab, scale, saves) into `main`.
3. The Build 4 pull request (sit, camera, ladder, push) into `main`.
4. The Build 5 pull request (motors, servos, the example car) into `main`.
5. The Build 5.1 pull request (menus) into `main`.

## Get that code into the editor

Do these in order. Skipping the close-and-rebuild step leaves the previous build on screen.

1. In GitHub Desktop, switch the current branch to **main**.
2. **Fetch origin**, then **Pull origin**. The history must include the merge you just made.
3. **Close the Unreal Editor completely**, including Live Coding. An editor left open keeps the old DLL.
4. Double-click `IdealWorld.uproject` and let Development Editor compile. Do not press Play on a hot-reload prompt from an editor that was already open.
5. Press Play. The corner readout must read `Ideal World UE5 - Build 5.1` and a date and a short git sha. The Output Log prints the same line, then `play started, apron spawn`. The first thing on screen is the title panel, on the left.

If the corner says Build 2, 3 or 4, the editor is not running this merge.

You start on the concrete apron, hangar behind you, grey pad in front.

## Controls

| Key | What it does |
| --- | --- |
| WASD | Walk, until you are sitting. Then these keys belong to the machine. |
| Shift | Run, while walking. |
| Space | Jump. While sitting, stand up. |
| E | Sit in the nearest seat on a spawned machine, within 2.5 m. |
| Drag right mouse, or hold middle mouse | Look. |
| Wheel | Zoom. All the way in is first person. |
| Left click | Use the current tool. |
| Right click | Delete the part under the cursor. A drag looks around and does not delete. |
| 1 2 3 4 5 6 | Place, Delete, Config, Transform, Paint, Scale. |
| 7 | Sub-assemblies. |
| F8 | Save list (`saves/` and `Saved/Builds/`). |
| F5 | Quick save to `Saved/Builds/quicksave.json`. |
| F9 | Load `saves/example-gate.json`. |
| F10 | Load `saves/ring-test.json`. |
| F11 | Load `saves/example-car.json`. |
| R T Y | Turn 90° about X, Y, Z. In Place that turns the ghost. In Transform it turns the selection, or the copy you are about to paste. |
| Arrows, Page Up, Page Down | In Transform, step the selection one cell. Arrows follow the camera along the ground. |
| G | Grab the selection. Click to put it down. G or Esc puts it back. |
| Ctrl+C / X / V | Copy, cut, paste where you point. Ctrl+Shift+V pastes in place. |
| Ctrl+A | Select everything (Transform). |
| Delete | Delete the selection (Transform). |
| Ctrl+Z / Ctrl+Y | Undo, redo. |
| Enter | Spawn. Enter again returns to building. |
| Shift+C / Shift+V | In Config, copy and paste a part’s size and settings. |
| Alt+click | In Paint, pick up the material you clicked. |

Key inputs on a spawned machine do nothing until you are sitting in **that** machine’s seat. Standing up gives WASD back to walking.

## Build 2

1. The corner says Build 5 (this list assumes every pull request above is merged). You are on the apron, not in the middle of the pad. Hangar behind, pad in front, island and lake around you.
2. Left-click the pad. A block appears. Place a second on top of it.
3. Put a wood block inside a plastic one. The ghost goes red and the status line says the materials must match.
4. Press R, then place a wedge. It is turned.
5. On the bottom bar, place a ladder, a curved wedge, a camera, a seeker and a reload gate. Each ghost matches that part.
6. On the left list, pick cobalt-titanium and depleted uranium. The HUD shows 220 kg/m³ and 19050 kg/m³.
7. A camera may sit inside a block. A wood block still may not sit inside a plastic one.
8. Enter. The ladder, wedge and seeker become physics. The camera does not (it is a hidden control). Enter returns to building.

## Build 3

1. Press 5. Click a placed block. It takes the material selected on the left. Alt+click a different block and the brush becomes that material.
2. Press 3 and click one part. A panel opens on the right. The − and + buttons change its size in cells, growing away from the low corner. Click a number or a yes/no row to step that setting. Type a key name into a text row and press Enter.
3. On an input block, click **Link**, then click another part. If it has one fitting output, the link is made. If it has several, pick one in the panel. **Clear** removes it.
4. Press 4. Click a part. Shift-click adds another. The yellow boxes are the selection. Arrow keys move it one cell. R turns it. Delete removes it. Ctrl+Z puts it back.
5. Ctrl+C, then Ctrl+V and click the pad. A copy appears. Ctrl+Shift+V drops a copy where the original was.
6. Select two blocks and press G. The ghost follows the cursor. Click to put them down. Grab again and press Esc. They return.
7. Press 6, select a block, and drag a face handle. The block grows. Shift snaps to a whole cell. Alt grows both sides. Letting go on a red preview does nothing.
8. Press 7. Type `wing`, click **Save selection**. Close, press 7 again, and click `wing`. Click the pad. The copy appears.
9. Press F8. Click `example-gate`. The oak gate loads and the view moves to it. F5 writes `Saved/Builds/quicksave.json`. F8 lists that file too.

## Build 4

1. Place a seat, a ladder, and a camera. In Config, link the camera’s Seat input to the seat’s Occupied output. Enter.
2. Walk to the seat and press E. You sit, and you no longer walk. WASD does nothing to you. Space stands you up beside the seat. E from across the pad does nothing (the reach is 2.5 m).
3. Sit again and zoom all the way in with the wheel. The view comes from the camera part and turns with it. Zoom back out and you see yourself on the seat.
4. Stand, walk into the ladder, and hold W or Space. You climb. S climbs down. At the bottom, S steps off.
5. Spawn a loose block (one that is not anchored) and walk into it. It slides. A heavy one barely moves. Your body does not kick it through the physics solver. Standing on it presses it down.

## Build 5 — the example car

1. Press F11. `example-car` loads: a plastic chassis, a wood seat, four rubber wheels, four steel motors, two steel servos. Enter.
2. Stand next to the seat and press E. You sit. WASD no longer walks.
3. Hold W. All four wheels drive and the car rolls forward, toward the nose (the end with the servos). It should stay on its wheels on the flat apron.
4. Release W. The motors hold still and the car stops. S rolls it backward.
5. Hold A. The front wheels steer one way. D steers the other way. Release both and they return to centre. The car can turn a circle without flipping.
6. Space stands you up. WASD walks again, and the car does not respond to W until you sit down.

### Build that car yourself

The pad’s X is to your right as you face the pad, Z runs away from you, Y is up. A motor’s shaft is its top face and turns about the motor’s own Y. A solid wheel (Config: **Spins freely** off) bolts to whatever that shaft touches.

1. Place a plastic block, size about 2 × 0.5 × 5, as the chassis. Put a wood seat on top. The seat must not overlap the chassis, only sit on it.
2. Place four rubber wheels, size 1 × 2 × 2, two at the front corners and two at the rear. In Config, turn **Spins freely** off on each.
3. Place a steel motor against the inner face of each wheel, turned so the shaft (the top of the motor) touches the wheel and the housing touches toward the chassis. R or the rotation `[0, 0, 90]` and `[0, 0, -90]` aim the shaft along X. The left and right shafts point opposite ways, so they need opposite key values (next step). Rear motors can touch the chassis. Front motors must not.
4. Place two steel servos on the chassis, one for each front wheel, standing upright so only the lower part of the servo touches the chassis. On each servo set positive target 25°, negative target −25°, speed 90°/s, max torque 50, and **With no input** to “Return to default angle”.
5. Put a small steel plate on the top of each servo, overlapping that top only, and overlapping the front motor’s housing only. The plate must not touch the servo’s base, the chassis, or the other plate. That plate is what the servo turns.
6. Place three input blocks (they can sit in empty space above the chassis):
   - Throttle for the **right** motors: Output “Number from two keys”, Key `W`, Second key `S`.
   - Throttle for the **left** motors: Output “Number from two keys”, Key `S`, Second key `W`. W then commands −1, which is forward for a shaft that points the other way.
   - Steer: one block with Key `A` (Boolean), one with Key `D`.
7. Link each right motor’s Speed to the W/S block’s Value. Link each left motor’s Speed to the S/W block’s Value. Link both servos’ “Go to positive target” to the D block’s Pressed, and “Go to negative target” to the A block’s Pressed.
8. Set every motor to max torque 25 N·m, max speed 160 rpm, acceleration 80 rpm/s, and **With no input** to “Hold still”.
9. Enter, sit with E, and drive with W A S D. Space stands you up.

Gears that mesh (parallel, rims touching) are held at the tooth ratio. A piston’s Extend input runs it out to its target length. A spring pulls toward its rest length. Those do not need the seat.

## Build 5.1 — menus

The pictures are `docs/reference/menus-and-screens-build39.pdf`. The panels sit where those pictures put them, and use the same names and keys. They are drawn cleaner than Godot: rounded corners, a translucent fill, a light blur only behind a modal, and a hover and a press state. Fleet, Weather, Missions, Birds, Photos, the map, the inspector, stress view, failure log, replay and the test stand stay for their own builds. Their buttons answer with that, instead of opening an empty window.

1. Press Play. A panel on the left reads IDEAL WORLD, the Flathead Lake line, and Play, Parts guide, Settings, Quit. The world is behind it and paused. The version line is at the bottom of the panel.
2. Settings. Display: VSync, a resolution slider, smoothing (Off, TAA, TSR), shadows, Laptop (fast) and Desktop (best). Desktop is the 3070 Ti choice: VSync, 100% resolution, TAA, shadows, High quality. Close or Esc returns to the title.
3. Parts guide. A search box, a list of pages and every part, and the page on the right. Close or Esc returns to the title.
4. Play. Three slot cards. An empty slot has New game. Continue on a used slot. New game on a used slot asks Start over? Delete asks Sure? Back returns to the title.
5. New game. The title goes away. You are on the apron. The left edge has the nine category tabs. Place (1) opens that category’s parts, with Brush under the list. The bottom bar has Spawn, 1–6, Undo, Redo, Sub-assemblies (7) and Saves. The top bar has Respawn, Settings, Guide, and the later-build buttons. The bottom-right reads Parts, Speed, g, Altitude, Time, FPS and Build 5.1.
6. Press 1 again. The tool goes away and the parts list closes. Press 5. Paint is a list of the 32 materials with a colour chip. Press 3, click a part. Config shows red, green and blue size buttons, Copy config, Paste config, settings and signals. Press 4. Transform lists Move X/Y/Z, Turn, Copy, Cut, Paste, Delete and Select all. Press 6. Scale is the instruction panel. Press 2. Delete says to click a part.
7. Press 7. Sub-assemblies opens in the middle, with a name box and Close. Press Esc. It closes and the game does not pause. Press Esc again. Pause opens in the middle: Resume, Parts guide, Settings, Back to the build pad, Take the build to a runway, Switch save slot, Title screen, Quit game. Resume or Esc returns to the game.
8. F1 opens the guide over the game. Esc closes it. F3 toggles the performance box in the top-right: fps, frame time, part count, body count. F3 again hides it.
9. P puts you back on the apron.

## Build 5.2 — placement

The corner reads **Build 5.2**. Play starts with no tool panel. The bottom bar, the corner readouts and the build line are the whole interface.

1. Press 1. The category tabs and the parts list appear. Press 1 again. They go away.
2. Press 1, click the grey pad. A block appears on a green ghost. If it does not, press F4. The yellow line says whether the click was eaten as UI, a menu was open, or the pad refused the part. Press F4 again to hide it.
3. Press 3 and click the block. The Config panel appears and nothing else. Press 5. Config goes and Paint appears. Press 5 again. The screen is clean apart from the bottom bar.
4. Press 7. Sub-assemblies opens. Esc closes it and does not pause. Esc again pauses.

## Build 5.3 — island, sky, character

The corner reads **Build 5.3**. The island was already in the previous build. The opening view looks along the pad, and that pad is a flat 64 m slab, so the ground in front of you is flat on purpose. The mesh past the pad was shaded as if every triangle faced straight up, with one flat colour, and auto exposure was off, so the hills disappeared into a white sky and the ground read as one teal plane.

1. Press Play. The sky is blue with clouds, not a white band. The pad is grey concrete. The grid covers the pad only, and the lines fade at the edges. A status line names the height range (about -30 m to 220 m). If it instead says the height map did not load, the island mesh was skipped.
2. Scroll the wheel out. The character is a person, not a white capsule. Walk. The legs swing. Scroll back in. The body hides.
3. Look past the far side of the pad. The ground rises into grass, then rock. Turn around, past the hangar. The shore is sand and the lake is translucent water, not another grey slab.
4. Press 1 and place a block. It takes the material’s colour, roughness and metal. Press Enter to spawn. The grid disappears.
5. Sit in a seat and scroll out. The figure’s legs fold. Space stands you up.

## Build 5.3.2 — machines push on every physics step

The corner reads **Build 5.3.2**. Motors, servos, pistons, solenoids, springs, clutches, brakes and gear meshes used to push once per rendered frame. They now push inside Chaos on every 240 Hz physics step, so a machine should behave the same at 30 FPS and at 144 FPS. The console variable `iw.DriveOnPhysicsStep 0` puts back the old once-per-frame path on the next spawn, for comparison.

1. Compile. If the compile stops in `IWDrive.cpp`, paste the first error back. The likeliest spot is the four `GetX()`, `GetR()`, `GetV()`, `GetW()` lines in `FHandleIO::Read`.
2. F11 loads the example car. Enter spawns it. Sit (E) and drive with the keys. It should drive and steer as it did in Build 5.3.
3. Open the console (`~`) and type `t.MaxFPS 30`. Drive again. The car should feel the same as at full frame rate, not weaker or shakier. Type `t.MaxFPS 0` to undo.
4. Build a spring between two blocks, with a high stiffness. Spawn. It should bounce and settle, not shake apart.
5. Enter to return to the pad, then Enter to spawn again, a few times. No crash, and the car still drives each time.
6. Optional: `iw.DriveOnPhysicsStep 0`, respawn, and repeat step 3. At 30 FPS the old path should feel softer or shakier. That difference is the fix.
