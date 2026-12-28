# VD-01: Capturing the existing picture

**Status: pending.** This is the protocol for the baseline of [gate G0](../../07-multi-agent-implementation-plan.md#g0). No run has been made, and every result below is empty. The runs need Stefan's x64 laptop (RTX 3070 Ti Laptop, 1920 by 1080). The protocol was written in a container without Windows, a GPU or PowerShell, so [CaptureRun.ps1](CaptureRun.ps1) has never been run either.

The routes were taken from the code and the deployed land. They were also walked by a stand-in: the game's own movement, orders and land, compiled with g++ on Linux and given the same keys. That gives the walking times below. It says nothing about frames.

## 1. The session in short

The session takes about 40 minutes at the PC, besides one Release build that needs nobody.

1. **Build.** Check out this branch with a clean tree. It has the game sources of `83ccd46`, and only `Design/Evidence` differs. Build and deploy Release for x64 through the solution. Start the game without a debugger.
2. **Prepare the laptop.** Use mains power, the performance mode you normally play in, and the laptop's own screen as the primary one at 1920 by 1080. Close what draws or records in the background. Set the screen to 120 Hz if Windows offers it, and otherwise to its highest rate. Keep that rate, and the setting for a variable refresh rate, for every later comparison (section 5).
3. **Run each route once** in the order of section 3. Start the script and then the game:

   ```powershell
   powershell -ExecutionPolicy Bypass -File Design\Evidence\G0\CaptureRun.ps1 -Route PrintHallExit -Notes "performance mode, G-Sync off"
   powershell -ExecutionPolicy Bypass -File Design\Evidence\G0\CaptureRun.ps1 -Route RelayFight -Notes "performance mode, G-Sync off"
   powershell -ExecutionPolicy Bypass -File Design\Evidence\G0\CaptureRun.ps1 -Route ShorelineSprint -Notes "performance mode, G-Sync off"
   ```

4. **Play the route four times without leaving the game.** The first pass is the warm-up and is filmed. The next three are the samples. **End every pass with a short tap on F9.** It writes the report and starts a new session in the hub, with all counters at zero (`VectorDawn/WinMain.cpp:721` and `:1142`). The script copies the report out before the next one replaces it.
5. **Quit** with Escape and then Quit when the PC beeps after the fourth pass. The script names any sample that has to be run again.
6. **Hand over the folder** `VectorDawn-G0` in your user folder. You do not have to fill in the tables. Whoever takes the folder does that.

If F9 does not bring the game back, quit the game and start it again for each pass. The script goes on where it was. Write that down, because the samples then start colder.

## 2. The same for every pass

| What | Value | Where it comes from |
|---|---|---|
| Start | The middle of the hub, (0, -185), facing the Print Hall, which is south | `Landscape.places:12`, `GameCommon/Arena.cpp:477`, `VectorDawn/WinMain.cpp:161` |
| Map | X grows to the east and Z to the north. The minimap has north up | `GameApp/Minimap.h:16` |
| Camera | Its default place: 2.5 m up, 0.5 m to the right, 4 m behind. Do not touch the arrow keys, Page Up or Page Down. Home puts it back | `GameApp/ChaseCamera.h:17`, `WinMain.cpp:829` |
| Pitch | Level, with the crosshair on the horizon, unless a route says otherwise | |
| Difficulty | 2, which every session starts with. Do not touch F5 or F6 | `GameLogic/SoldierAi.h:24`, `GameLogic/ServerHost.h:78` |
| Pretended network | On, 50 ms each way, as every session starts. Do not touch F2 | `WinMain.cpp:108` and `:651` |
| Sun | Fixed: 33 degrees up, in the west and a little to the south | `WinMain.cpp:86` and `:97` |
| Seed | Fixed at `0x4F5244455253`, so each new session has the same board | `GameLogic/OrderDirector.h:66` |
| Water | Its waves start anew with each session, so they are alike at the same second of a pass | `WinMain.cpp:1051` |
| Window | Borderless over the whole screen. Do not touch F11 or leave the window during a pass | ADR-012 |

**Money and modules do not matter.** The board does not depend on them, no route needs them, and no route earns money. An owned module changes a few signs on the HUD. Do not press R or F, and buy nothing. The script keeps a copy of the save before and after each pass, and never writes to the save itself.

**Warm-up.** The warm-up is one whole pass of the same route in the same process, a minute or more. It is archived as `warm-up` and never counted. After F9 the land and the pipelines are loaded again, so each sample also starts by standing still for five seconds.

**The 60 seconds.** Press F8 while standing still, at the point each route names, and count 60 seconds from there on a phone. The game does not use F8. It starts PresentMon when that is used, and otherwise only marks the moment for you. Release Shift before pressing it, because a hotkey with Shift down is another hotkey. Going on for a few seconds too long is fine and stopping early is not.

**Filming.** Film the warm-up pass only, with the Game Bar (Windows+Alt+R) or whatever is already on the PC. A recorder uses the GPU that is being measured, so the samples are not filmed. Do not start or stop a recorder with Alt+F9. The game also reads F9 with Alt held (`NeuronClient/Window.cpp:296`) and would start over. Keep the clip as it was recorded, beside the archive and not in Git.

## 3. The routes

### Print Hall exit

The hall is a solid building 26 m wide and 16 m deep, with its middle at (0, -206) and its front at Z = -198 (`GameCommon/SiteKit.cpp:51`, `GameCommon/SitePiece.cpp:35`). Nobody can walk into it. The exit is therefore the way from its front, between the two pylons at (-9, -158) and (9, -158), to the edge of the paving at Z = -151.

1. Stand for five seconds facing the hall, and press **F8**.
2. Hold **W** for about two seconds, up to the front of the hall at (0, -196).
3. Turn around to face north. Hold **W**, without Shift, between the two rows of lamps and the pylons to the edge of the paving. That is 45 m and takes 8 seconds.
4. Turn around and walk back to the front of the hall in the same way.
5. Repeat steps 3 and 4 until the 60 seconds are over. That is a little over three rounds. Then tap **F9**.

Keep to the middle. The jump gate at (14, -183) takes whoever walks into it to an island.

### Relay fight with a shield break

A new session offers no relay near the hub. Its board has a Recover order for the depot at (150, -110) on the first row, and Clear orders far away on the others. Once that Recover order is taken, the first row becomes **Clear, for the relay at (-165, -95), strength 2**: two riflemen and two runners. The order that is out has to end first. Dying is the quickest and most repeatable way, and it pays nothing. The stand-in was back in the hub 42 seconds after taking the order.

*Before the 60 seconds:*

1. Walk to the terminal at (-10, -190), 11 m to the southwest of the start. It is the box with the lime light. Press **E** and click the **first row**, Recover.
2. Sprint (**W** and **Shift**) north past the jump gate and then east-northeast to the depot, by about (4, -172) and (40, -160). The marker on the HUD shows the way. It takes 26 seconds.
3. Press **E** at the case at (150, -104.5). Stand still and do not shoot. Four runners come and kill the player in about 12 seconds. Three seconds later the player stands in the hub again.
4. Go back to the terminal and press **E**. Check that the first row is Clear with strength 2, and click it.

*The 60 seconds:*

5. Press **F8** as the panel closes, with Shift up. Press **1** for the pulse rifle.
6. Sprint west out of the hub between the depot hall at (-27, -190) and the relay house at (-19.5, -166.5), and on to the northwest. The relay's tower is at (-176, -85). It takes about 22 seconds to the low wall at (-154, -103).
7. Fight from that wall. The riflemen stand at about (-160, -92) and (-170, -92), and wake when the player is within 30 m (`GameLogic/OrderDirector.h:28`). Fire the pulse rifle at **one** rifleman until its shield breaks. Then press **2** and fight on with the autorifle.
8. When all have fallen, walk around the relay house at (-165, -87) until the 60 seconds are over. Do not press **E**, which would take the next order. Tap **F9**.

Dying within the 60 seconds spoils the sample. The script sees it, because the report then has two falls and not one. After the route, write down for each sample whether a rifleman's shield broke and whether your own did. The report does not say.

### Shoreline sprint

The nearest shore is straight west of the hub, at X = -350 (`Landscape.pack`, with the sea at -24 m). It runs almost straight north from there for 450 m, with nothing in the way.

*Before the 60 seconds:*

1. Sprint out of the hub to the west between the depot hall and the relay house, by about (-12, -177). Go on due west until the water reaches the ankles. That takes 45 seconds. The player cannot go deeper.
2. Take a few steps back up the beach, to about X = -345, and turn due north. The arrow on the minimap points straight up, and the sea is on the left. Stand for a moment and press **F8**.

*The 60 seconds:*

3. Hold **W** and **Shift** and run north, with the water's edge 3 to 6 m to the left. Keep out of the water: along its edge the player is slowed or stopped. Do not dash or jump. A sprint costs no energy (`GameCommon/Motion.cpp:108`).
4. After 60 seconds, at about Z = 268, stop and tap **F9**.

## 4. What is archived

Each route has a folder `VectorDawn-G0\<route>\<time in UTC>` with these files:

- `environment.json`: the PC's model, processor and memory, the Windows build, each graphics card with its driver and the mode of its screen, the power line and power scheme, the commit, whether the tree is dirty, how many files outside `Design/Evidence` differ from `83ccd46`, and the hash and date of the executable.
- `warm-up-report.txt` and `sample-1-report.txt` to `sample-3-report.txt`: the game's reports, unchanged.
- A `.json` for each pass with its number, times and faults, and the copies of the save.
- `sample-N-presentmon-*.csv`, when PresentMon was used.

The script refuses a report that was there before the pass, that is not whole, or whose text and file disagree about the time. It also refuses when a game ends without one. It reads both places a report can be in. The game writes to the folder for temporary files (`WinMain.cpp:373`) and keeps its save in `%LOCALAPPDATA%\VectorDawn` (`WinMain.cpp:255`). Windows keeps files that a packaged application creates under `AppData` in a private folder of the package, and opens a file that is already in the real folder there ([Microsoft's description](https://learn.microsoft.com/en-us/windows/msix/desktop/desktop-to-uwp-behind-the-scenes)). That page does not name the folder for temporary files, so the script looks in both and writes down which one it was.

The script asks for neither the user's name nor the PC's, and writes no paths. Only the reports, the `.json` files and the filled tables go to Git. The clips and the PresentMon files stay outside.

**PresentMon is optional.** Add `-PresentMonPath` only when version 2 of its console program is already on the PC, and then run PowerShell as an administrator. Do not install it for this. With it, each sample also has every frame of exactly the 60 seconds.

## 5. How to read the numbers

- **The report covers the whole session, not the 60 seconds.** For the Print Hall the two are nearly the same. The relay fight's report also holds 45 to 50 seconds of the first order, and the shoreline's holds 45 seconds of the way there. Only PresentMon separates them. Without it, compare these reports only with reports of the same route made in the same way.
- **The frame interval waits for the screen.** The game always presents with an interval of one (`NeuronClient/GraphicsDevice.cpp:414`). At 120 Hz no interval is shorter than 8.33 ms, however little the GPU has to do. At 165 Hz, a frame that takes 7 ms misses one refresh and may be shown after 12.1 ms. That is why 120 Hz is asked for. The CPU and GPU times say how much room is left.
- **Quantiles are rounded up to a tenth of a millisecond** (`GameLogic/StepRecord.cpp:61`). A steady 8.33 ms reads as 8.4, which is not a failure of the 8.33 ms goal. A quantile past 50 ms is given as the longest frame.
- **The GPU's time is given in three parts,** the shadows, the picture, and the halo with the HUD. Their means can be added. Their 99% values cannot, and the sum is only an upper guide.
- **A longest frame in the first seconds** may be loading. The report does not say when it was.
- **Compare the video memory** of the warm-up and sample 3. If it grows, F9 does not free everything, and later comparisons need the same number of passes.

## 6. Results

*Pending.* All times are in milliseconds and video memory is in megabytes. "Window" says what a row covers: `session` for the report, or `60 s` for PresentMon. Quantiles from PresentMon are taken by nearest rank.

### The machine and the build

| Field | Value |
|---|---|
| Date | pending |
| PC, processor, memory | pending |
| Windows build | pending |
| GPU and driver | pending |
| Screen mode and variable refresh rate | pending |
| Power line, scheme and performance mode | pending |
| Commit, dirty tree, files that differ from `83ccd46` | pending |
| Hash of the executable | pending |

### Frames

| Route | Sample | Window | Frame p50 | Frame p99 | Frame worst | CPU mean | CPU p99 | CPU worst | VRAM in use |
|---|---|---|---|---|---|---|---|---|---|
| Print Hall exit | 1 | | | | | | | | |
| Print Hall exit | 2 | | | | | | | | |
| Print Hall exit | 3 | | | | | | | | |
| Relay fight | 1 | | | | | | | | |
| Relay fight | 2 | | | | | | | | |
| Relay fight | 3 | | | | | | | | |
| Shoreline sprint | 1 | | | | | | | | |
| Shoreline sprint | 2 | | | | | | | | |
| Shoreline sprint | 3 | | | | | | | | |

### The GPU and the pass

| Route | Sample | Shadows mean / p99 | Picture mean / p99 | Halo and HUD mean / p99 | Whole GPU p50 / p99 / worst (PresentMon only) | Shield break: rifleman / own | Faults |
|---|---|---|---|---|---|---|---|
| Print Hall exit | 1 | | | | | does not apply | |
| Print Hall exit | 2 | | | | | does not apply | |
| Print Hall exit | 3 | | | | | does not apply | |
| Relay fight | 1 | | | | | | |
| Relay fight | 2 | | | | | | |
| Relay fight | 3 | | | | | | |
| Shoreline sprint | 1 | | | | | does not apply | |
| Shoreline sprint | 2 | | | | | does not apply | |
| Shoreline sprint | 3 | | | | | does not apply | |

### Clips

| Route | File name and length | Kept where |
|---|---|---|
| Print Hall exit | pending | |
| Relay fight | pending | |
| Shoreline sprint | pending | |

## 7. What the unchanged build does not record

`WriteRunReport` (`WinMain.cpp:368`) gives the mean, the 99% value and the longest of the frame interval and the CPU's work, the three GPU parts, and the video memory at the end. These are the gaps:

| Missing from the report | How it is covered |
|---|---|
| The median (p50) of frame, CPU and GPU. The report has a median only for the server's steps | PresentMon. **Missing without it**, and the mean does not stand in for it |
| A window of 60 seconds, apart from the warm-up and the way there | PresentMon. **Missing without it** |
| The GPU's time for a whole frame, as a quantile | PresentMon. **Missing without it** |
| The longest GPU time of the picture and of the halo with the HUD | **Missing.** PresentMon has the longest of whole frames only |
| When the slow frames were, and their order | PresentMon. **Missing without it** |
| The highest video memory during the run | **Missing.** The report has only the end |
| Driver version, Windows build and power state | The script |
| Refresh rate of the screen | The script |
| Interval and mode of presentation | The interval is fixed in the code. The mode is in PresentMon, and **missing without it** |
| Variable refresh rate | Stefan writes it in `-Notes` |
| Position and view of the camera over time | **Missing.** The report has only the camera's place behind the player. The route and the clip of the warm-up stand in for it |
| The keys and the mouse, for replay | **Missing.** The written route stands in for them |
| Shield breaks | Stefan writes them down |
| The commit of the build | The script gives the commit of the tree and the hash of the executable. Nothing proves that one was built from the other |
| Sun, seed and pretended network | Fixed in the code, except that F2 changes the network and the report does not say so |
| Heat and clock rates of the GPU | **Missing.** Reading them during a pass could itself cost frames |

Without PresentMon the card's request for p50 is not met. The runs are then still worth making, for the 99% values, the longest frames, and the GPU's and CPU's means.

## 8. When this is done

The card is accepted when each route has three samples without faults, both tables are filled in from the archive, each route has its clip, and the lead has accepted the gaps that remain in section 7. Until then VD-01 is **Needs evidence**.
