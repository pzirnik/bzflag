# BZFlag VR for Meta Quest – installation

BZFlag is a free multiplayer tank game. This version runs natively on a
Meta Quest headset in VR. It was developed and tested on a **Quest 3**.

The game is not in the Meta store. You install it yourself as an APK file
("sideloading"). That takes about 15 minutes once. Updates later are a single
step.

## What you need

- the file `bzflag-quest-<version>.apk`
- a PC (Windows, macOS or Linux) and a USB‑C cable for the headset
- the **Meta Horizon** app on your phone, where the headset is set up

## 1. Turn on developer mode (once)

Installing APK files needs the headset's developer mode.

1. Create a free Meta developer account at <https://developers.meta.com/horizon/>
   and an "organization" there. The name doesn't matter. Meta asks for this
   before developer mode can be turned on.
2. In the **Meta Horizon** app on your phone: **Devices** → select your
   headset → **Headset settings** → **Developer mode** → on.
3. Restart the headset.

## 2. Install the game

The easiest way is **SideQuest** ("Advanced Installer", free, from
<https://sidequestvr.com/setup-howto>):

1. Install SideQuest on the PC, connect the headset with the USB cable.
2. In the headset, confirm **"Allow USB debugging"** and tick **"Always
   allow from this computer"**.
3. In SideQuest the dot at the top left turns green. Drag the APK file onto
   the SideQuest window, or use the "Install APK" button.

If you have the Android tools installed (`adb`), this works too:

```
adb install bzflag-quest-<version>.apk
```

## 3. Start

In the headset: **Library** → filter at the top right **"Unknown sources"**
→ **BZFlag**.

On the first start the game unpacks its data, which takes a few seconds.

## Playing

The menu floats in front of you. Point at it with the controller (a ray
and a dot show where you point) and press the trigger to select. **B** (or Y) goes back. The thumbsticks move through
menus too, and **A** confirms.

Join a game with **Join Game**:

1. Enter a **Callsign** (your name in the game).
2. Choose **Find Server** and pick a server from the list.
3. Choose **Connect**.

Once you're in the game, press the **right thumbstick** to start (spawn).

### Controls

| Button | Action |
|---|---|
| Left thumbstick | drive and turn |
| Right thumbstick left/right | turn (with *Turret* steering: turn the turret) |
| Trigger (either hand) | fire |
| A | jump |
| X | drop flag |
| Right thumbstick press | start / respawn, identify (lock on) |
| Both thumbs on the thumbrests (briefly) | chat (opens a keyboard) |
| Right grip | radar: zoom out |
| Left grip | radar: zoom in |
| B / Y / Menu | open the menu |
| **Meta button, hold** | recenter the view (panels and forward direction) |

Look around freely: the tank keeps driving in its own direction. Turning is
done with the thumbstick.

**Tank steering:** under **Options → VR Settings → Steering** you can
choose **Tank Treads**: then each thumbstick's up/down drives the tread on its
side, like a real tank. Both forward: straight ahead; one stick only: a curve;
both in opposite directions: turning on the spot (fastest).

**Turret steering:** with **Steering → Turret**, the left thumbstick drives
and turns the tank, and the right one turns only the turret, like a real
tank: you can drive one way and shoot another. You sit in the turret, so the
view, crosshair and radar turn with it; your own treads stay visible and show
where the tank is driving. **Right thumbstick up** turns the turret back to the
front. Other players see your turret turn if they also have version 0.7 or
newer.

### Chatting

Rest both thumbs on the thumbrests for a moment: a keyboard opens below the
radar and chat panel. Point at the keys and press the trigger to type, choose
who gets the message with the buttons on the keyboard, and send it with the
keyboard's **Enter** key. **B** (or Y) closes the keyboard.

While the keyboard is open you can keep driving: the thumbsticks, A (jump),
X (drop flag) and the grips work as usual, and the trigger fires when you
point away from the keyboard.

### Slopes

On maps with ramps, hills or flat-topped pyramids you can drive up slopes up
to 40° steep; steeper ones block you like walls. The tank lies on the slope,
and your view and the barrel tilt with it, so your shots go up or down the
slope. Driving onto a ramp, the nose rises as the tank gets onto it; over the
top edge it tips once its middle is past the edge.

Players need version 0.8 or newer to drive on slopes; for older versions
slopes are walls. Server admins can change the limit with
`-set _maxSlope <degrees>`, or turn slope driving off with
`-set _maxSlope 0`.

### Against motion sickness

All VR options are under **Options → VR Settings** (version 0.9 and newer;
older versions have them under Display Settings). Against motion sickness
there are:

- **Comfort Vignette**: darkens the edges of the view while turning
  (default: Light; also Strong or Off).
- **Turning View**: the view turns in steps of 30° or 45° instead of
  smoothly. Aiming takes a bit more getting used to.
- **Look Lock**: helps when looking to one side while the tank turns
  the other way makes you feel sick (default: Off).
  - *Tank Follows Look*: the tank turns to where you look.
  - *No Turn Looking Away*: the thumbstick doesn't turn the tank while you
    look far to the side.
  - *Vignette Looking Away*: the edges darken when you turn while looking
    to the side.

If you feel unwell, take a break. It usually gets better with practice.

### Other settings

- **Panel Layout** (VR Settings): radar and chat on separate panels in front of you
  (default) or classic inside the view.
- **Show FPS** (VR Settings): shows the frame rate.
- **Refresh Rate** (VR Settings): 72 Hz (default), 90 Hz or 120 Hz. Higher is smoother,
  but on busy maps the game may not keep up; check with Show FPS.
- Radar size, chat panel height and opacity: **Options → GUI Settings**.
- For a steady frame rate with many players, **Shadows** (Options → Display Settings)
  and **Animated Treads** (Options → Effects Settings) are off by default on the Quest.
  You can turn them on; check the frame rate with Show FPS.

## Updates

Install the newer APK the same way. Settings are kept. Uninstalling first is
not necessary.

## Known limitations

- Looking around freely in VR is an advantage over normal clients. To keep
  public games fair, this version uses its own network protocol (`BZVR`): it
  only shows and joins servers built for it, not the public BZFlag servers.
  PC players need a client built with the same protocol to join.
- Starting your own server on the headset is not possible yet.
- Some maps with many decorative objects can lower the frame rate.
