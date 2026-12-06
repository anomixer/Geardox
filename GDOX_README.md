# Running DOS Games with GDOX Files

A **game descriptor** (`.gdox`) tells Geardox where to find a game's files, what to run and which settings to use.
For a game in a folder or ZIP, Geardox prepares a C: drive with the game and a copy of DOS. It uses the included
FreeDOS or [your imported MS-DOS](#use-your-own-ms-dos). A descriptor can also
[boot an existing hard disk image](#use-a-hard-disk-image).

- [Start with a game folder](#start-with-a-game-folder)
- [Create a GDOX file by hand](#create-a-gdox-file-by-hand)
- [Use a ZIP or CD image](#use-a-zip-or-cd-image)
- [Use a hard disk image](#use-a-hard-disk-image)
- [Run setup or use the DOS prompt](#run-setup-or-use-the-dos-prompt)
- [Find your saves](#find-your-saves)
- [Adjust a game's settings](#adjust-a-games-settings)
- [Remap keys](#remap-keys)
- [Use a gamepad](#use-a-gamepad)
- [Use your own MS-DOS](#use-your-own-ms-dos)
- [Use a Gravis UltraSound](#use-a-gravis-ultrasound)
- [Use a 3dfx Voodoo](#use-a-3dfx-voodoo)
- [Play over a network](#play-over-a-network)
- [Troubleshooting](#troubleshooting)
- [Other ways to open a game](#other-ways-to-open-a-game)
- [Settings reference](#settings-reference)
- [Advanced DOS details](#advanced-dos-details)

## Start with a Game Folder

Choose **Game > Open Game Folder...** on desktop or drop the folder onto Geardox. For a ZIP, use **Game > Open Game...**.
Geardox looks for a descriptor at the top level, then checks its built-in database for games in the folder or ZIP,
including subfolders. A match loads the database's settings and shows **Recognised from the game database**.
Use **Game > Use Game Database** to turn off recognition.

If Geardox finds neither a descriptor nor a database match, it opens a DOS prompt in the game's folder on C:.
To launch the game automatically next time, save a descriptor.

1. Choose **Game > Game Files > Save Descriptor...** with the game open.
2. Select the program that starts the game, such as `ORION.EXE` or `PLAY.BAT`.
3. Save where Geardox suggests. It reopens the game using the new descriptor and adds it to **Game > Recent Games**.

For a writable game folder, Geardox usually suggests saving the descriptor alongside the game files, so it can find
it when you reopen the folder. If the game is in a ZIP or read-only folder, or uses **The Save Files Folder** for
saves, Geardox suggests that game's folder in Save Files. Use **Recent Games** to reopen the descriptor from there.

You can also use **Save Descriptor...** to write out a recognised game's settings or update an existing descriptor.
Geardox skips step 2 when the game already has a program. The file includes your per-game menu changes and key
mappings. Reopening it keeps the game's saves.

## Create a GDOX File by Hand

Save this example as `Master of Orion.gdox` alongside `ORION.EXE` in the game folder.

```ini
[geardox]
version = 1

[game]
name = Master of Orion
folder = C:\ORION

[run]
exe = ORION.EXE
```

Open the descriptor with **Game > Open Game...** or drop it onto Geardox. Geardox displays **Master of Orion**,
puts the game files in `C:\ORION` and runs `C:\ORION\ORION.EXE`. If you omit `exe`, Geardox opens the DOS prompt.

### Game Location: `source` and `folder`

| Setting | Meaning | Example |
| --- | --- | --- |
| `source` | Where to find the game files on your computer | `source = ../Games/Master of Orion` |
| `folder` | Where to put the game files on the emulated C: drive | `folder = C:\ORION` |

If you omit `source`, Geardox uses the folder or ZIP containing the descriptor. Set it to keep the descriptor
somewhere else or to point to a [hard disk image](#use-a-hard-disk-image).

Geardox creates the DOS folder for you. Use a short DOS name such as `C:\ORION`, or a path such as `C:\GAMES\ORION`
for nested folders. To put the game files in the root of C:, use `folder = C:\`. See [`[game]`](#game) for the full
naming rules.

Relative paths in `source` and `[drives]` start from the descriptor's folder. For example, `source = Orion` in
`Games/Orion.gdox` points to `Games/Orion`. If the descriptor is inside a ZIP, relative paths start from the folder
beside the ZIP. For floppy and CD images, Geardox also checks inside the game's ZIP if it can't find the file
outside it. Write paths with spaces without surrounding quotes.

Paths in `exe`, `voodoo_exe`, `setup_exe` and `cwd` start from the game's DOS folder. For example,
`exe = GAME\ORION.EXE` with `folder = C:\ORION` runs `C:\ORION\GAME\ORION.EXE`. To run a program from another drive,
include the drive letter, as in `exe = D:\WC3.EXE`.

## Use a ZIP or CD Image

### A Game in a ZIP

Keep the descriptor beside the ZIP and point `source` to the archive.

```text
Games/
    Master of Orion.gdox
    Orion.zip
```

```ini
[geardox]
version = 1

[game]
name = Master of Orion
source = Orion.zip
folder = C:\ORION

[run]
exe = ORION.EXE
```

Here, `ORION.EXE` is at the top level of the ZIP. Geardox preserves the archive's folder structure. If the program
is stored as `ORION/ORION.EXE`, set `exe = ORION\ORION.EXE`.

You can also put the descriptor at the top level of the ZIP, leave out `source` and open the ZIP. Geardox unpacks
the archive to a temporary folder and keeps the game's changes in Save Files.

### A Game That Needs a CD

Add `cdrom` under `[drives]`. Geardox accepts `.cue`, `.iso` and `.chd`. It can identify CUE sheets and disc
images by their contents even if they have names such as `.ins` or `.gog`. You can also use a folder as a data CD,
for example `cdrom = DATA/`. On desktop, set `cdrom_label` if the game checks the volume label.

This example uses an installed copy of Warcraft II in `WAR2.zip` and keeps the CD image beside it.

```text
Games/
    Warcraft II.gdox
    WAR2.zip
    Discs/
        WAR2.cue
        WAR2.bin
```

```ini
[geardox]
version = 1

[game]
name = Warcraft II
source = WAR2.zip
folder = C:\WAR2

[drives]
cdrom = Discs/WAR2.cue

[run]
exe = WAR2.EXE
```

A CUE sheet needs all the track files it references, including `WAR2.bin` here. Geardox handles backslashes and
differences in letter case in CUE paths. The generated DOS drive loads the CD driver automatically. DOS sees the
CD as D: by default, or the next available letter if the descriptor adds more hard disks.

If `Discs/WAR2.cue` and its tracks are inside the game's ZIP, use the same path in the descriptor. For multiple
discs, list their paths separated by commas. In RetroArch, you can also use one `.m3u` playlist.

## Use a Hard Disk Image

Set `source` to a bootable hard disk image to use it as the game's C: drive. Omit `folder`. Use a `.hdd`,
fixed-size `.vhd`, hard disk `.chd` or a raw disk image with a supported hard disk extension (`.h0` to `.h3`,
or `.img` or `.hdm` larger than 8 MB). The image can't be inside a ZIP.

```ini
[geardox]
version = 1

[game]
name = Master of Orion
source = Orion.hdd

[machine]
model = 386dx_33
```

The descriptor configures the emulated hardware, input and attached drives. The image provides its own DOS and
startup files. Geardox leaves those files as they are and skips the generated DOS setup from `[dos]`, `[env]`,
`[config_sys]` and `[autoexec]`. The image's `AUTOEXEC.BAT` determines which program runs. You can still select
the boot drive with `boot` under `[run]`.

To export a game's current C: drive, choose **Game > Game Files > Save Hard Disk Image...**. Geardox saves the drive
with its DOS and saves, plus a matching `.gdox` with the game's settings. It skips the companion descriptor if one
already exists or if the game's CDs or floppies are inside its ZIP. An exported image retains Geardox's startup
commands and supports **Boot To > Setup** when a setup program is configured, and **Boot To > DOS Prompt**.
If you change the hardware in the companion descriptor, update the image's drivers and startup settings to match.

Changes normally go into the image. A CHD image always uses a working copy named `C.hdd` in the game's
`<name>.<id>` folder. Other images use one when saves go to the save folder, which is **The Save Files Folder** on
desktop and the default in RetroArch. To start over from the original image, close the game and remove that working
copy. This discards the changes made to the copy.

## Run Setup or Use the DOS Prompt

Many games have a setup program for choosing sound or controls. Add its filename to the existing `[run]` section
with `setup_exe`. Use `setup_args` if it takes command-line arguments.

```ini
[run]
exe = ORION.EXE
setup_exe = INSTALL.EXE
setup_args = -S
```

Typical setup filenames include `SETUP.EXE`, `INSTALL.EXE` and `SETSOUND.EXE`. Choose **Game > Boot To > Setup**
to run it. When it finishes, Geardox returns to the DOS prompt. Choose **Game > Boot To > Game** to start the game
with the saved setup choices.

Use **Game > Boot To > DOS Prompt** to start DOS in the game's folder. From there you can run a setup program or
other DOS commands without editing the descriptor. **Boot To** restarts the emulated PC. Switching between **Game**
and **3dfx Voodoo** reopens the game to change its startup program.

By default, exiting a game returns to DOS. To power off the emulated PC on exit, set `on_exit = poweroff` under
`[run]`. Use `on_exit = quit` to close Geardox as well on desktop. **Game > On Exit** can override the descriptor
for every game. Choose **Auto** to follow each game's descriptor.

## Find Your Saves

Geardox writes game files and setup changes back when you close the game, open another game, quit Geardox or the
game powers off the PC in software. **Geardox > Power Off** leaves the game open, with its changes pending.
If Geardox stops unexpectedly, it tries to recover the changes the next time you open the game.

| How you play | Where changed game files go |
| --- | --- |
| Desktop, writable game folder | Back into that folder by default |
| Desktop, ZIP or read-only folder | The game's `Saves` subfolder in Save Files |
| RetroArch | The game's `Saves` subfolder in RetroArch's save directory by default |

On desktop, **Game > Save Games To > The Save Files Folder** keeps changes in `Saves` even for writable game folders.
RetroArch offers the same choice through **Game Saves (restart)**. These settings apply the next time you open a game.
A ZIP always uses the save directory. Geardox applies the saved changes when it next loads the game.

On desktop, the default is `Save Files` in [Geardox's settings folder](INSTRUCTIONS.md#where-geardox-keeps-its-files).
**Emulator > Directories > Save Files** shows or changes the location. Each game has a `Games/<name>.<id>` folder
there, or a `geardox/Games/<name>.<id>` folder under RetroArch's save directory.

| In `<name>.<id>` | What it holds |
| --- | --- |
| `Saves` | Changes to game files when Geardox uses the save folder |
| `C` | Files written elsewhere on C: |
| `C.hdd` | Working copy of a [hard disk image](#use-a-hard-disk-image) |
| `FreeDOS`, `MS-DOS` | Changes to DOS files, including [startup files](#files-on-the-dos-c-drive) |
| `Disk` | The drive's layout and the writes not yet saved |
| `Settings.ini`, `Keys.ini` | Per-game settings and keyboard mappings on desktop |

**Game > Game Files > Show Saves Folder** opens the game's save folder. **Show Game Folder** opens the source
location. **Game > Last Save Report...** shows which files Geardox saved when the last game closed.

Desktop save states go to `Save States` by default. To store them in the game's `<name>.<id>` folder, choose
**Emulator > Directories > Save States > With the Game or Disk**. On desktop, a state of a game from a folder or ZIP
carries what it needs of the drive: the files DOS wrote, and the names, sizes and dates of the game's own files. It
loads wherever the game is, on this computer or another, as long as those files are the same; when one isn't,
Geardox names it and doesn't load the state. Before a state loads, what the game saved since goes to its folder, so a
save made after the state is still there. A state made with other hardware restarts the game with that hardware
until the game closes, without changing the game's settings.

In RetroArch, states hold no disk. A state from the same session, or from the end of the last one, finds the drive
as it was; any other loads with a notice, and until the game closes Geardox writes back only the files DOS saved.

## Adjust a Game's Settings

On desktop, Geardox remembers certain changes for the open game and confirms them with **Saved for** and the
game's name. These include **Emulator > Machine**, **Video > CGA Output**, **Input > Emulated Joystick**,
**Input > Host Gamepad**, **Audio > MIDI Out > Game Music**, **Audio > Built-in Synths > MT-32 > Model**,
audio levels and mutes, and **DOS > Game**.

You can set the same options in a descriptor. For example, use a 386DX at 33 MHz for an older game that runs too
fast on the default machine.

```ini
[machine]
model = 386dx_33
```

Geardox looks up settings in this order.

1. Your saved menu changes for this game.
2. The descriptor or the game's database entry.
3. Your general Geardox settings.
4. Built-in defaults.

In the menus, orange marks a change you saved for the game, violet marks a descriptor setting, and blue marks a
database setting. Hover over the setting to see its source. Choose **Game Default** to undo one saved change, or
**Game > Game Files > Forget This Game's Changes** to reset all per-game settings and discard the game's saved
`CONFIG.SYS` and `AUTOEXEC.BAT` edits on the next launch. Keyboard mappings are stored separately.

If a menu change overrides a setting you've since edited in the descriptor, Geardox reports it the next time the
game opens. Use **Game > Game Files > Save Descriptor...** to include your menu changes in the descriptor.

The default PC is a 486DX2 at 66 MHz with 8 MB of RAM, Cirrus VL-Bus video, a Sound Blaster 16 (IRQ 5, DMA 1),
a PS/2 mouse and a 4x CD-ROM drive.

### Sound Setup

Match the game's sound setup to Geardox's emulated hardware. With the defaults, choose **Sound Blaster 16**,
port `220`, IRQ `5`, DMA `1`, and high DMA `5` if asked.

If the game expects IRQ 7, change its setup to IRQ 5 or set Geardox to match it.

```ini
[sound]
irq = 7
```

For a game configured for a Gravis UltraSound, set `gus = on` under `[sound]`.
See [Use a Gravis UltraSound](#use-a-gravis-ultrasound).

### Memory

Use `ram_mb` under `[machine]` to set the PC's RAM in MB.

```ini
[machine]
ram_mb = 16
```

For a game that needs expanded memory (EMS), request the amount in KB. This example requests 1 MB.

```ini
[dos]
ems_kb = 1024
```

This enables EMS when `memory` is omitted. If you also omit `ram_mb`, Geardox can increase RAM to meet the request.
See [Memory modes](#memory-modes) for the DOS memory manager and page frame settings.

## Remap Keys

Use `[keys]` to map a key on your keyboard to a key on the emulated PC. For example, send movement commands to
a game that uses the numeric keypad.

```ini
[keys]
up = kp_8
down = kp_2
left = kp_4
right = kp_6
w = kp_8
s = kp_2
a = kp_4
d = kp_6
q = kp_7
e = kp_9
```

Keys you omit keep their normal mapping, so the keypad still works. Join up to four keys with `+` to send a
combination, such as `f13 = left_ctrl + left_alt + delete`. Use `grave = none` to disable a key.

On desktop, press **Ctrl+F1** (**Cmd+F1** on macOS) to open the keyboard mapper. Click a key on the emulated PC
keyboard, then press the key you want to use for it. Changes go into the game's `Keys.ini` and override matching
descriptor entries. **Save Descriptor...** writes the combined mapping to `[keys]`. Use **All Games** in the mapper
to change the default mapping for your keyboard. Geardox stores that mapping in `PC.keys`.

Press **Ctrl+F2** (**Cmd+F2** on macOS) to toggle the game's mappings while playing. This lets you type a character
or save name with the usual keys. **All Games** mappings still apply.

## Use a Gamepad

On desktop, gamepads can press PC keys and move the mouse. By default, the D-pad sends arrow keys, the left stick
moves the mouse, and A and B click. X sends Space, Y sends Left Ctrl, L1 sends Left Alt, R1 sends Left Shift,
Back sends Esc and Start sends Enter. Use `[pad1]` to change the first gamepad's bindings for a game.

```ini
[pad1]
dpad_up = kp_8
dpad_down = kp_2
dpad_left = kp_4
dpad_right = kp_6
l1 = kp_7
r1 = kp_9
```

Buttons you omit keep your normal bindings. Use `[pad2]` to configure a second gamepad for games where two players
share the keyboard. For a joystick game, set `use = joystick` under `[pad1]` to control the PC's emulated joystick.

To change bindings while playing, choose **Input > Host Gamepad 1 > Key Mapping**. Click a button's row and press
the desired key or select a mouse button. Geardox saves the changes for this game. **Save Descriptor...** can
include them in `[pad1]` and `[pad2]`.

In RetroArch, choose **Keyboard and Mouse** in **Quick Menu > Controls > Port 1 Controls**, assign keys to buttons
and save a game remap file. The keys also go through the descriptor's `[keys]` mappings. Use **Gamepad 1 Moves
Mouse With** and **Gamepad 1 Mouse Buttons** for the mouse. For a joystick game, choose **PC Joystick**.

## Use Your Own MS-DOS

Geardox includes FreeDOS. You can import the setup disks for MS-DOS 5.0, 6.0, 6.2, 6.21 or 6.22 in any language.

1. Choose **DOS > MS-DOS > Import Setup Disks...**.
2. Select a ZIP of the setup disks or one of the disk images. If you select an image, Geardox checks the other
   images in the same folder. It accepts supported floppy image formats in any order.

Geardox expands the same files MS-DOS Setup installs and keeps them as `MS-DOS.zip` in its `System` folder.
The original images stay intact. The **DOS > MS-DOS** menu shows which version is installed. If a disk or file is
missing, unreadable or cannot be decompressed, Geardox reports which disk it expects.

MS-DOS becomes the default for newly opened games and for [the built-in disk](INSTRUCTIONS.md#the-built-in-disk).
Geardox generates startup files for the selected DOS. Game saves are shared, while changes to DOS files are stored
separately under `FreeDOS` or `MS-DOS`.

- To switch a game to FreeDOS, choose **DOS > Game > FreeDOS** while it is open. Geardox saves the game's changes
  and reopens it. Choose the imported MS-DOS version to switch back, or **Game Default** to clear the override.
- To set the DOS in a descriptor, use `system = freedos` or `system = msdos` under `[dos]`. If a game requires
  MS-DOS, import it before opening the game.
- To remove the import, choose **DOS > MS-DOS > Remove MS-DOS**. FreeDOS becomes the default again. Geardox keeps
  `MS-DOS.hdd` and the files you installed on it.

MS-DOS 5.0 uses FreeDOS's SHSUCDX for CD support. Its EMM386 reserves all available extended memory for EMS
unless you specify a smaller amount with `ems_kb`. The `cache` setting requires SMARTDRV.EXE, which ships with
the supported MS-DOS 6 releases.

In RetroArch, put the setup disk images or a ZIP of them in `geardox/msdos` inside RetroArch's system folder.
Geardox imports them on the next content load and checks for changes on later loads. Remove the images to return
to FreeDOS, or set **Game DOS (restart)** to **FreeDOS** to run every game on it. Save that as a per-game option to
switch only one game. **Built-in DOS Disk (restart)** chooses which disk boots when the content supplies no hard
disk. RetroArch stores `MS-DOS.hdd` and `FreeDOS.hdd` in `geardox/System` in its save directory.

## Use a Gravis UltraSound

Enable the UltraSound for one game with `gus = on` under `[sound]`, or for all games through
**Emulator > Machine > Sound Card > Gravis UltraSound**. The card has 1 MB of memory and uses port 240.
With the default Sound Blaster, it uses IRQ 7 and DMA 3. It uses IRQ 5 when the Sound Blaster leaves it free,
and DMA 1 if the Sound Blaster uses DMA 3. Geardox sets `ULTRASND` and `ULTRADIR` and initialises the card
before the game starts.

Trackers, demos and games that load their own sounds can use the card immediately. Games that use Gravis's
instrument patches, including those that use ULTRAMID, require the UltraSound software.

1. Choose **Audio > Gravis UltraSound > Import Software...**.
2. Select a ZIP of the Gravis UltraSound 4.11 install disks or any file on those disks. To import an existing
   installation, select a file in the folder containing `ULTRASND.INI` and the `MIDI` subfolder.

Geardox verifies the files and saves an import as `UltraSound.zip` in its `System` folder. It makes the software
available in `C:\ULTRASND` for games with the card enabled. The **Audio > Gravis UltraSound** menu shows the
import and patch count. **Remove Software** deletes Geardox's copy.

In RetroArch, use **Gravis UltraSound (restart)** and put the install disks or ZIP in `geardox/ultrasnd` inside
RetroArch's system folder. Geardox imports the software next time content loads.

## Use a 3dfx Voodoo

Geardox emulates a 4 MB 3dfx Voodoo Graphics card on Pentium models. It uses the Voodoo's display while a game
draws with it and the main video card's display the rest of the time.

For a game with a separate 3dfx executable, set `voodoo_exe` and, if needed, `voodoo_args` under `[run]`.
**Game > Boot To > 3dfx Voodoo** reopens the game with that program and enables the card. Geardox remembers the
choice until you select **Boot To > Game** or reset the game's settings. Set `program = voodoo` to make the 3dfx
program the descriptor's default.

To enable the card while running the normal `exe`, set `voodoo = on` under `[machine]` or use
**Emulator > Machine > Video Card > 3dfx Voodoo Graphics**. The game database can fill in `voodoo_exe` when it
recognises the 3dfx program. For games that require a Voodoo, the database enables the card for their normal program.

Some games include Glide in the executable. Games that load it separately need `GLIDE2X.OVL`.

1. Choose **Video > 3dfx Voodoo Driver > Import Driver...**.
2. Select a ZIP or folder containing a Voodoo Graphics DOS driver, or select `GLIDE2X.OVL` itself.

Use driver version 2.43, such as the one in Orchid's Righteous 3D 3.00 package. Versions 2.46 and 2.48 require
processor features from the Pentium Pro or Pentium II. Geardox saves a copy of the imported driver in its
`System` folder and supplies it on the DOS `PATH` when the card is enabled. A compatible copy in the game's folder
takes priority. Geardox skips the small emulator-specific drivers bundled with some digital releases.

If a separate 3dfx program needs a driver and Geardox cannot find one, **Boot To > 3dfx Voodoo** is unavailable.
A game set to start that program falls back to `exe` and reports why. When the main executable requires Glide,
Geardox reports the missing driver at startup. **Remove Driver** in the import menu removes Geardox's copy.

In RetroArch, choose **3dfx Voodoo** in **Game Runs (restart)** to run the separate program. Use
**3dfx Voodoo Graphics (restart)** to enable the card on its own. Put the driver ZIP or `GLIDE2X.OVL` in
`geardox/3dfx` inside RetroArch's system folder.

## Play over a Network

A Geardox network session links PCs running in separate windows or on different computers. For IPX or TCP/IP, set
`card = ne2000` under `[network]` or enable the card in **Emulator > Machine > Network Card**. It uses port 300
and IRQ 10 by default. The game database enables it for games it recognises as supporting network play.

With the card enabled, Geardox's generated DOS startup loads the NE2000 packet driver at INT 60h and the
GDXIPX driver. In a game like Doom, Duke Nukem 3D or Warcraft II, choose its IPX network option. Programs with
their own TCP/IP stack, such as mTCP, use the packet driver. The session's DHCP server assigns addresses from
10.68.0.100 and answers pings at 10.68.0.1. The emulated network is local to the session.

For serial games, set `com1` or `com2` under `[network]`, or use **Emulator > Machine > Serial Ports**.

- `null_modem` connects the same serial port on both machines in a two-machine session.
- `modem` provides a Hayes modem. `ATDT2` calls machine 2. In a two-machine session, `ATDT` with no number
  or with `0` calls the other machine. Answer with `ATA` or the game's answer option.
- With a serial mouse on COM1, use COM2 for the link.

To connect the machines, follow these steps.

1. Choose **Network > Host Session** on one computer. **Network > Host > Addresses** lets you copy an address.
   For play over the internet, forward the host port (28183 by default) for TCP and UDP to that computer.
2. On each guest, enter the host's address in **Network > Join** and enter the password if the host set one.
   Choose **Network > Join Session**.
3. Start the game on each machine and choose its network, modem or serial mode.

**Network > Machines** lists the machines and their latency. If the network card is missing, Geardox offers
to enable it and reset when you host or join. You can also host with `--host [PORT]` and join with
`--join HOST[:PORT]`. In games that keep all players in step, the slowest machine or connection can limit the
speed. Some games fail to start at delays above roughly 100 ms each way.

On macOS, use **Network > New Geardox Window** to run another instance on the same computer. Up to eight
instances of a game can run locally. The second keeps its changes in `Machine 2` inside the game's save folder,
leaving the first player's files available to the first instance.

In RetroArch, start a session through the **Netplay** menu. If Geardox needs to enable a network device, it
restarts a game that has just started. For a game that's been running longer, restart the content when prompted.
**Serial Link (restart)** sets up a null modem or modem on COM1, or COM2 when COM1 has a serial mouse.
The descriptor can override that port's setting.

## Troubleshooting

| Problem | What to check |
| --- | --- |
| The descriptor will not open | Read Geardox's error message. Every descriptor needs `version = 1` under `[geardox]`. A folder or ZIP also needs a DOS path such as `folder = C:\ORION` under `[game]`. |
| The database settings do not suit your copy | Adjust the settings in the menus or save a descriptor with **Game > Game Files > Save Descriptor...**. Geardox checks for a descriptor before searching the database. |
| Geardox cannot find the game folder or ZIP | Check `source` under `[game]`. Relative paths start from the descriptor's folder. Remove surrounding quotes. |
| DOS reports "Bad command or filename" | Check the `exe` path under `[run]`. Include any subfolders under the game's DOS folder. |
| The game asks for setup or a configuration file | Use **Game > Boot To > Setup**, or start the setup program from **Game > Boot To > DOS Prompt**. |
| The game runs too fast, reports "Runtime error 200" or "Divide error", or hangs at startup | Try `model = 386dx_33` or `turbo = off` under `[machine]`. |
| The game asks for more RAM | Set `ram_mb` under `[machine]` to a supported size that meets the game's requirements. |
| The game asks for EMS | Set `ems_kb` under `[dos]` to the required amount in KB. Check [Memory modes](#memory-modes) if you also set `memory` or `ram_mb`. |
| Sound is missing or freezes the game | Run the game's sound setup and match the card, port, IRQ and DMA to Geardox. |
| The game asks you to insert its CD | Check `cdrom` under `[drives]`, the CUE's track files if applicable, and the drive letter expected by the game. |
| The menus override the descriptor | Choose **Game Default** on the orange setting or use **Game > Game Files > Forget This Game's Changes**, then reopen the game. |
| Saves are missing from the game folder | Use **Game > Game Files > Show Saves Folder** to find the game's save folder. Check **Game > Last Save Report...** after closing the game. |
| Geardox says the game needs MS-DOS | [Import MS-DOS](#use-your-own-ms-dos), or change `system` to `freedos` under `[dos]` if the game supports it. |
| The game runs on one DOS and fails on the other | Switch the DOS through **DOS > Game**. See [Memory modes](#memory-modes) for the differences in conventional memory. |
| The game misbehaves after setup edits its startup files | Edit the DOS files at the prompt, for example with `EDIT C:\AUTOEXEC.BAT`. To discard saved startup edits and reset the game's menu overrides, use **Game > Game Files > Forget This Game's Changes** and reopen the game. |

## Other Ways to Open a Game

From the command line, pass a descriptor, game folder, ZIP or DOS program.

```sh
geardox "Master of Orion.gdox"
geardox --target setup "Master of Orion.gdox"
geardox --target prompt "Master of Orion.gdox"
```

`--target` accepts `game` (default), `voodoo`, `setup`, `prompt` or `debug`. The `debug` target runs the game
through GDXDBG. See [DEV_README.md](DEV_README.md).

Opening an `.EXE`, `.COM` or `.BAT` checks its folder for a descriptor or a database match. If neither is found,
Geardox runs the selected program with the default settings.

In RetroArch, load the descriptor or game archive and use **Game Runs (restart)** to select a startup target.
Restart the content after changing the option. The core hides machine options supplied by the descriptor.
**Game Database (restart)** controls recognition. **Game Descriptors (restart)** controls whether the core uses
descriptors and prepares a game's C: drive from a folder or archive. With descriptors disabled, the core attaches
the folder or archive as a data disk alongside the built-in disk, if enabled. Changes go back to a writable folder.
A ZIP or read-only folder keeps its changes in `geardox/Disks` under RetroArch's save directory.

If a folder or ZIP has several top-level descriptors or several database matches, Geardox on desktop asks which
game to open. RetroArch uses the first by name unless you choose another with **Game In Folder (restart)**.
With descriptors enabled, a folder or ZIP with no descriptor or match opens at a DOS prompt in its game folder.

## Settings Reference

A descriptor needs `version = 1` under `[geardox]` and, for a game in a folder or ZIP, `folder` under `[game]`.
A descriptor that uses a hard disk image needs `source` in place of `folder`. All other settings are optional.

The **Default** column shows what happens when you omit a setting. **Your setting** means Geardox uses your current
menu setting or RetroArch core option. The value in parentheses is the factory default. Saved per-game settings
can override the descriptor on desktop. See [Adjust a game's settings](#adjust-a-games-settings).

| Section | Settings |
| --- | --- |
| [`[geardox]`](#geardox) | Descriptor format |
| [`[game]`](#game) | Game name, files and free disk space |
| [`[run]`](#run) | Startup program, setup and exit behaviour |
| [`[drives]`](#drives) | CDs, floppies and extra hard disks |
| [`[machine]`](#machine) | PC model, processor, RAM, drives and video |
| [`[sound]`](#sound) | Sound cards, MIDI and audio levels |
| [`[network]`](#network) | Network card and serial ports |
| [`[input]`](#input) | Emulated mouse and joystick |
| [`[keys]`](#keys) | Keyboard mappings |
| [`[pad1]` and `[pad2]`](#pad1-and-pad2) | Host gamepad mappings |
| [`[dos]`](#dos) | DOS version, memory, keyboard layout and disk cache |
| [`[env]`](#env) | DOS environment variables |
| [`[config_sys]` and `[autoexec]`](#config_sys-and-autoexec) | DOS startup lines |

### Editing Rules

- Use `[section]` headings followed by `key = value` lines. Sections can appear in any order. Geardox ignores case
  in section names, keys and choices such as `on` or `sb16`.
- Write paths without quotes. See [Game location](#game-location-source-and-folder) for how Geardox resolves paths.
- Geardox trims spaces from the ends of values and preserves spaces inside them. Use commas to list disk images.
- Omit a setting to use its default. Only `ems_frame`, `cga_output` and `mt32_model` offer an `auto` choice.
- Put comments on their own lines starting with `;` or `#`. Text after a value on the same line becomes part of that
  value. Use `REM` for comments in `[config_sys]` and `[autoexec]`.
- Geardox warns about unknown sections and keys and skips them. It rejects duplicate settings, invalid values,
  missing required settings, unsupported format versions, `key = value` lines outside a section, and other lines
  without `=` except in the two DOS startup sections. See [`[keys]`](#keys) and
  [`[pad1]` and `[pad2]`](#pad1-and-pad2) for how invalid mappings are handled.
- Save as UTF-8 plain text, with Windows or Unix line endings. The maximum file size is 64 KB.

### `[geardox]`

| Key | Values and effects | Default |
| --- | --- | --- |
| `version` | `1` sets the GDOX file format version. | Required |

### `[game]`

| Key | Values and effects | Default |
| --- | --- | --- |
| `name` | A title, such as `Master of Orion`. Sets the window title and is used in the C: volume label, save state names and save folder. | Descriptor filename without `.gdox` |
| `source` | A path to a folder, ZIP or folder inside a ZIP (such as `Collection.zip/ORION`) supplies the game files. A path to a [hard disk image](#use-a-hard-disk-image) supplies the entire C: drive. | Folder or ZIP containing the descriptor |
| `folder` | `C:\` puts the game files in the root. A path such as `C:\GAMES\ORION` puts them in a separate DOS folder. | Required for a folder or ZIP |
| `free_mb` | `16` to `1024` sets how much free space, in MB, to leave on the generated C: drive. | `64` |

For `folder`, use DOS names of up to eight characters with an optional three-character extension. Use letters, digits
and these characters: ``$ % ' - _ @ ~ ` ! ( ) { } ^ # &``. The part after `C:\` can be up to 48 characters including
separators. The first folder name must differ from the reserved names `FREEDOS`, `DOS`, `GEARDOX` and `TEMP`.
See [Files on the DOS C: drive](#files-on-the-dos-c-drive).

Changing `name` changes the save folder Geardox looks for. See [Find your saves](#find-your-saves).

### `[run]`

Program paths start from `folder` unless they name another drive. For example, `exe = D:\WC3.EXE` runs from the CD
when it is mounted as D:. You can put arguments after the program path if you leave its matching `args` setting out.

| Key | Values and effects | Default |
| --- | --- | --- |
| `exe` | A DOS program path, such as `ORION.EXE`, starts the game. | DOS prompt |
| `args` | Text passed as command-line arguments to `exe`, such as `-nosound`. | No arguments |
| `cwd` | A directory relative to `folder`, such as `DATA`, sets the working directory for `exe` and `voodoo_exe` on C:. `setup_exe` always runs from its own directory. | Directory containing the program |
| `voodoo_exe` | A DOS program path, such as `GTAFX.EXE`, supplies the 3dfx version. | No separate 3dfx program |
| `voodoo_args` | Text passed as command-line arguments to `voodoo_exe`. | No arguments |
| `program` | `game` runs `exe`.<br>`voodoo` runs `voodoo_exe` with the 3dfx Voodoo enabled. | `game` |
| `setup_exe` | A DOS program path, such as `INSTALL.EXE`, supplies the game's setup program. | No setup program |
| `setup_args` | Text passed as command-line arguments to `setup_exe`. | No arguments |
| `on_exit` | `prompt` returns to DOS.<br>`poweroff` powers off the emulated PC and closes the game.<br>`quit` also closes Geardox on desktop. | `prompt` |
| `boot` | `c` boots the game's hard disk.<br>`a` boots the floppy in A:. | `c` |

See [Run setup or use the DOS prompt](#run-setup-or-use-the-dos-prompt) for the desktop boot and exit menus.
In RetroArch, `poweroff` and `quit` both request a frontend shutdown. If DOS boots from a floppy or a
[hard disk image](#use-a-hard-disk-image), the disk's own startup files control what runs and what happens on exit.
See [Use a 3dfx Voodoo](#use-a-3dfx-voodoo) for the requirements for `program = voodoo`.

### `[drives]`

The game's C: drive is the IDE Primary Master. Extra hard disks take the next free letters, and the CD takes the
letter after them. If a hard disk uses the configured CD-ROM position, Geardox moves the CD-ROM to the Secondary
Master for that game. CD and floppy paths can also refer to files inside the game's ZIP.

| Key | Values and effects | Default |
| --- | --- | --- |
| `floppy_a`, `floppy_b` | A floppy image path, a comma-separated list or an `.m3u` playlist supplies disks for A: or B:. Geardox inserts the first disk and lets you swap in the rest. | Empty drive |
| `hdd_primary_slave` | A folder, ZIP or hard disk image path attaches an extra hard disk as D:. | No extra disk |
| `hdd_secondary_slave` | A folder, ZIP or hard disk image path attaches an extra hard disk as E:, or D: if it is the only extra hard disk. | No extra disk |
| `cdrom` | A disc image path or comma-separated list supplies discs for the CD-ROM drive. A folder path makes its files available as a data CD. In RetroArch, an `.m3u` path supplies a playlist. | No disc inserted |
| `cdrom_label` | Text sets the volume label when Geardox on desktop loads a folder as the game's first CD. | Folder name |

Floppy formats are `.img`, `.ima`, `.vfd`, `.flp`, `.dsk`, `.xdf`, `.mfm`, `.d77`, `.d88` and `.hdm`.
For CD formats and examples, see [Use a ZIP or CD image](#use-a-zip-or-cd-image). Geardox uppercases the volume
label, keeps letters, digits and underscores, and replaces other characters with `_`, up to 32 characters.
For changes to extra hard disks, see [Save recovery](#save-recovery).

### `[machine]`

On desktop, most of these settings are in **Emulator > Machine**. **Video > CGA Output** sets the CGA monitor.

| Key | Values and effects | Default |
| --- | --- | --- |
| `model` | Selects the PC model and its nominal CPU clock.<br>386 (`386sx_20`, `386dx_33`).<br>486 (`486sx_33`, `486dx2_66`, `486dx4_100`).<br>Pentium with PCI (`pentium_75`, `pentium_90`, `pentium_133`, `pentium_166`, `pentium_200`). | Your setting (`486dx2_66`) |
| `cpu_mhz` | `16`, `20`, `25`, `33`, `40`, `50`, `66`, `75`, `90`, `100`, `133`, `166`, `200` set the CPU clock in MHz on any model. | Your setting (model's nominal clock) |
| `turbo` | `on` uses the full CPU clock.<br>`off` runs at one-third of that clock. | Your setting (`on`) |
| `ram_mb` | Installed RAM in MB.<br>386: `1`, `2`, `4`, `8`, `16`.<br>486: `4`, `8`, `16`, `32`, `64`.<br>Pentium: `8`, `16`, `32`, `64`, `128`. | Your setting (8 MB), raised as needed for EMS |
| `fpu` | `none` leaves the coprocessor socket empty.<br>`80387` adds a 387 on a 386 or a 487SX on a 486SX. | Your setting (`80387`) |
| `floppy_a_type`, `floppy_b_type` | `360k`, `720k`, `1200k`, `1440k`, `2880k` select the capacity of the floppy drive in A: or B:. | Your setting (Auto detects the disk or uses `1440k` for an empty drive) |
| `cdrom_speed` | `1x`, `2x`, `4x`, `8x` set the CD-ROM drive speed. | Your setting (`4x`) |
| `drive_timing` | `real` uses full mechanical delays.<br>`fast` reduces seeks, rotational delays and CD spin-up to one-sixteenth of the time. | Your setting (Auto uses `fast` for games) |
| `video` | `cga` selects IBM CGA.<br>`ega` selects IBM EGA.<br>`vga` selects VGA.<br>`gd5428` selects Cirrus GD5428 SVGA on ISA.<br>`gd5428_vlb` selects Cirrus GD5428 SVGA on VL-Bus (486).<br>`gd5446` selects Cirrus GD5446 SVGA on PCI (Pentium). | Your setting (`gd5428` on 386, `gd5428_vlb` on 486, `gd5446` on Pentium) |
| `cga_output` | `auto` uses composite for 640×200 with colour burst enabled and RGB otherwise.<br>`rgb` uses an RGB monitor.<br>`composite` uses a composite monitor. | Your setting (`auto`) |
| `voodoo` | `on` adds a 3dfx Voodoo Graphics card on a Pentium.<br>`off` leaves it out. | Your setting (`off`) |

If a model cannot use the requested RAM size, Geardox uses the next larger supported size or the model's maximum.
The 486DX2, 486DX4 and Pentium have built-in FPUs. **Drive timing** leaves the transfer rate at the drive's normal
speed. If the machine lacks the selected video card's bus, Geardox uses `gd5428`.

### `[sound]`

| Key | Values and effects | Default |
| --- | --- | --- |
| `card` | `none` leaves out the main sound card.<br>`adlib` selects AdLib.<br>`sb15` selects Sound Blaster 1.5.<br>`sb20` selects Sound Blaster 2.0.<br>`sbpro` selects Sound Blaster Pro.<br>`sbpro2` selects Sound Blaster Pro 2.<br>`sb16` selects Sound Blaster 16. | Your setting (`sb16`) |
| `irq` | `5` or `7` sets the Sound Blaster's IRQ. | Your setting (`5`) |
| `dma` | `1` or `3` sets the Sound Blaster's 8-bit DMA channel. | Your setting (`1`) |
| `gus` | `on` adds a Gravis UltraSound at port 240.<br>`off` leaves it out. | Your setting (`off`) |
| `mpu` | `on` enables intelligent mode, which some MT-32 games require.<br>`uart` enables the MIDI port in UART mode.<br>`off` disables the MIDI port. | Your setting (`on`) |
| `midi` | `gm` uses the General MIDI output, including for GS and XG music.<br>`mt32` uses the Roland MT-32 output. | Your setting (Auto) on desktop, automatic detection in RetroArch |
| `midi_out` | `builtin` plays through Geardox's MT-32 or SoundFont synth.<br>`external` sends MIDI to the configured external port. | Your output setting, or `external` if `midi_port` is set |
| `midi_port` | A MIDI port name on your computer, such as `SC-55`, selects an external destination on desktop. | Port configured for the selected synth |
| `mt32_model` | `auto` prefers CM-32L ROMs when available, then MT-32 ROMs.<br>`mt32_old` uses the original MT-32 ROMs (1.0x).<br>`mt32_new` uses the later MT-32 ROMs (2.0x).<br>`cm32l` uses the CM-32L ROMs with extra sound effects. | Your setting (`auto`) |

The Sound Blaster uses port 220. The Sound Blaster 16 also uses high DMA 5. The MPU-401 uses port 330 and shares
the Sound Blaster 16's IRQ when that card is selected. With other sound cards it uses IRQ 2 (9). Geardox sets
`BLASTER` to match the chosen Sound Blaster, and sets `ULTRASND` and `ULTRADIR` when the UltraSound is enabled.
See [Sound setup](#sound-setup) and [Use a Gravis UltraSound](#use-a-gravis-ultrasound).

Automatic MIDI detection starts with General MIDI and switches to MT-32 on messages specific to that synth.
On desktop, use **Audio > MIDI Out** to set the output for each synth and **Audio > Built-in Synths** to supply
MT-32 ROMs or a SoundFont. Geardox can use the other synth's output if the selected one is unavailable. If the
requested MT-32 ROMs are missing, Geardox uses the ROMs it would choose in **Auto**. **Audio > MIDI Out > Game Music**
can save a port for the current game. Use `midi_out` without `midi_port` when sharing a descriptor across computers.

In RetroArch, **MIDI Out** and **Built-in MT-32 Model** supply the defaults. For **Built-in Synth**, put the ROMs
in `<system>/geardox/mt32` or `<system>` and the SoundFont in `<system>/geardox/soundfonts`. For **External Port**,
enable MIDI output and choose the port in **Settings > Audio > MIDI**. RetroArch always uses that port name.
A descriptor with `midi_port` and no `midi_out` still selects external output.

#### Audio Levels

On desktop, each volume key accepts `0` to `200` percent. `0` silences the source, `100` keeps its normal level,
and `200` doubles it. Each mute key accepts `on` to silence that source or `off` to play it at its selected level.
Omitted keys follow your settings, which start at 100 percent with muting off. RetroArch ignores these keys. Its audio
core options set the FM, digital audio, CD audio, PC speaker, built-in MT-32 and built-in General MIDI volumes, with
no master, UltraSound or mute options. External MIDI volume is controlled by the external synth.

| Source | Volume key | Mute key |
| --- | --- | --- |
| Master | `master_volume` | — |
| FM synthesis | `fm_volume` | `fm_mute` |
| Digital audio | `pcm_volume` | `pcm_mute` |
| CD audio | `cdda_volume` | `cdda_mute` |
| PC speaker | `buzzer_volume` | `buzzer_mute` |
| Gravis UltraSound | `gus_volume` | `gus_mute` |
| Built-in MT-32 | `mt32_volume` | `mt32_mute` |
| Built-in General MIDI | `gm_volume` | `gm_mute` |

### `[network]`

See [Play over a network](#play-over-a-network) for connecting machines.

| Key | Values and effects | Default |
| --- | --- | --- |
| `card` | `none` leaves out the network card.<br>`ne2000` adds an NE2000 and loads its packet driver and Geardox's IPX driver on a generated game disk. | Your setting (`none`) |
| `port` | `300`, `320`, `340`, `360` set the NE2000's base I/O port in hexadecimal. | Your setting (`300`) |
| `irq` | `3`, `4`, `5`, `9`, `10`, `11`, `12`, `15` set the NE2000's IRQ. | Your setting (`10`) |
| `com1`, `com2` | `none` leaves the port unconnected.<br>`null_modem` links to the same port on another machine in a two-machine session.<br>`modem` connects a Hayes modem for dialing machines in the session. | Your setting (`none`) |

Port `320` overlaps the MPU-401 at 330h. Port `360` overlaps IDE at 376h and LPT1 at 378h. Other devices can use
IRQs `3` (COM2), `4` (COM1), `5` (Sound Blaster), `9` (video card and MPU-401), `12` (PS/2 mouse) and `15`
(secondary IDE). A serial mouse occupies COM1.

### `[input]`

| Key | Values and effects | Default |
| --- | --- | --- |
| `mouse` | `none` leaves out the mouse and skips the DOS mouse driver.<br>`ps2` adds a PS/2 mouse.<br>`serial` adds a serial mouse on COM1. | Your setting (`ps2`) |
| `joystick` | `none` leaves out the joystick.<br>`standard` emulates a two-button joystick.<br>`gamepad` emulates a Gravis GamePad.<br>`flightstick` emulates a CH FlightStick Pro. | Your setting (`gamepad`) |

On desktop, **Input > Emulated Joystick** selects the emulated device. To drive it with the first host gamepad,
set `use = joystick` under `[pad1]`.

### `[keys]`

The key on the left names a physical key on your keyboard. The value is what the emulated PC receives.
See [Remap keys](#remap-keys) for examples and the desktop mapper.

| Values | Effect |
| --- | --- |
| One PC key, such as `kp_8` | Presses that key. |
| Two to four distinct PC keys joined by `+` | Presses them in order and releases them in reverse order. |
| `none` | Suppresses the key. |

Omit a key to keep its normal mapping. Geardox skips invalid mappings with a warning and rejects duplicate
mappings for the same host key.

**Host key names.** `a` to `z`, `0` to `9`, `f1` to `f24`, `return`, `escape`, `backspace`, `tab`, `space`,
`minus`, `equals`, `left_bracket`, `right_bracket`, `backslash`, `non_us_hash`, `semicolon`, `apostrophe`, `grave`,
`comma`, `period`, `slash`, `non_us_backslash`, `caps_lock`, `print_screen`, `scroll_lock`, `pause`, `insert`,
`home`, `page_up`, `delete`, `end`, `page_down`, `up`, `down`, `left`, `right`, `num_lock`, `kp_0` to `kp_9`,
`kp_divide`, `kp_multiply`, `kp_minus`, `kp_plus`, `kp_enter`, `kp_period`, `kp_equals`, `kp_comma`, `kp_00`,
`kp_000`, `menu`, `help`, `sysreq`, `international1` to `international5`, `lang1` to `lang5`, `left_ctrl`,
`right_ctrl`, `left_shift`, `right_shift`, `left_alt`, `right_alt`, `left_gui` and `right_gui` (Windows or Command).

**PC key names.** Use the same names for standard PC keys, including `left_gui`, `right_gui` and `menu`. Use
`backslash` for the PC key corresponding to `non_us_hash` and `sysrq` for System Request (Alt+Print Screen).
The following names are host-only: `f13` to `f24`, `kp_equals`, `kp_comma`, `kp_00`, `kp_000`, `help`, `sysreq`,
`non_us_hash`, and the `international` and `lang` keys.

### `[pad1]` and `[pad2]`

On desktop, these sections configure the first and second host gamepads. Omitted keys follow **Input > Host
Gamepad 1** or **Host Gamepad 2**. Geardox skips unknown button and target names with a warning.
See [Use a gamepad](#use-a-gamepad).

| Key | Values and effects | Default |
| --- | --- | --- |
| `use` | `keys` controls the emulated keyboard and mouse.<br>`joystick` controls the emulated joystick (`[pad1]` only).<br>`off` disables the second gamepad (`[pad2]` only). | Your setting (`keys`) |
| `mouse` | `off` disables mouse movement from the gamepad.<br>`left_stick`, `right_stick` or `dpad` moves the mouse with that control and suppresses its key bindings. | Your setting (`left_stick`) |
| Button name | A PC key name presses that key.<br>`mouse_left`, `mouse_right` or `mouse_middle` presses the corresponding mouse button.<br>`none` leaves the button unassigned. | Your binding for that button |

Button names follow the Xbox controller layout. Use `a`, `b`, `x`, `y`, `dpad_up`, `dpad_down`, `dpad_left`,
`dpad_right`, `l1`, `r1`, `l2`, `r2`, `l3`, `r3`, `back`, `start`, `left_stick_up`, `left_stick_down`,
`left_stick_left`, `left_stick_right`, `right_stick_up`, `right_stick_down`, `right_stick_left` and
`right_stick_right`.

### `[dos]`

These settings apply when Geardox builds the game's DOS drive. See [Use your own MS-DOS](#use-your-own-ms-dos),
[Memory modes](#memory-modes) and [Keyboard layout](#keyboard-layout).

| Key | Values and effects | Default |
| --- | --- | --- |
| `memory` | `xms` enables extended memory.<br>`ems` enables expanded memory, XMS and upper memory.<br>`umb` enables XMS and upper memory with EMS disabled.<br>`none` skips the memory manager. | `xms`, or `ems` when `ems_kb` is set |
| `ems_kb` | `16` to `32768` requests that much EMS in KB. This selects EMS mode if you omit `memory` and can raise RAM if you omit `ram_mb`. | No specific EMS size requested |
| `ems_frame` | `auto` lets the memory manager place the EMS page frame.<br>`none` disables the page frame.<br>A hexadecimal segment from `C000` to `E000` in steps of `0400` places it at that address. | `auto` |
| `files` | `8` to `255` sets the DOS limit on open files (`FILES=`). | `40` |
| `buffers` | `1` to `99` sets the number of DOS disk buffers (`BUFFERS=`). | `20` |
| `system` | `freedos` uses the included FreeDOS.<br>`msdos` uses your imported MS-DOS.<br>In RetroArch, **Game DOS (restart)** set to **FreeDOS** overrides it. | MS-DOS if imported, FreeDOS otherwise |
| `version` | A version from `1.00` to `9.99`, with exactly two digits after the decimal, sets the version FreeDOS reports to programs. | DOS reports its own version |
| `system_files` | `visible` leaves system entries with their usual attributes.<br>`hidden` hides the system entries in the root of C: from normal `DIR` listings. | `visible` |
| `keyboard` | Selects the DOS keyboard layout.<br>`us` United States, `uk` United Kingdom.<br>`be` Belgium, `br` Brazil, `su` Finland, `fr` France, `gr` Germany, `it` Italy, `la` Latin America.<br>`nl` Netherlands, `sp` Spain, `sv` Sweden, `sf` Swiss French, `sg` Swiss German. | Your setting (`us`) |
| `cache` | `off` skips the disk cache.<br>`on` loads a read-only cache using LBACACHE on FreeDOS or SMARTDRV on MS-DOS. | `off` |

For a different reported version on MS-DOS, use its `SETVER` utility. The cache uses 1–2 MB of extended memory.
It needs a memory manager and, on MS-DOS, an installation with `SMARTDRV.EXE`.

### `[env]`

Each line sets a DOS environment variable. For example, `DOS4G = QUIET` adds `SET DOS4G=QUIET` to `AUTOEXEC.BAT`.
Geardox uppercases variable names. Use names without spaces or `=`. These variables are set after Geardox's own
and can replace a value such as `BLASTER`.

### `[config_sys]` and `[autoexec]`

These sections contain DOS startup lines. Geardox trims outer whitespace and skips blank lines. Use `REM` for
comments. Lines starting with `;` or `#` are passed to DOS.

| Section | Where the lines go | Example |
| --- | --- | --- |
| `[config_sys]` | Into `C:\CONFIG.SYS` before `SHELL=`. | `STACKS=9,128` |
| `[autoexec]` | Into `C:\AUTOEXEC.BAT`, where they run from the game's folder before the game starts. | `LH MYDRIVER.COM` |

## Advanced DOS Details

### Keyboard Layout

Geardox sends the position of each key to the emulated PC. DOS uses a United States layout by default. On another
layout, symbols like `:`, `/` and `-` may appear on different keys until you tell DOS which layout to use.
Choose **DOS > Keyboard Layout** on desktop or **DOS Keyboard Layout (restart)** in RetroArch. Set `keyboard`
under `[dos]` to override the layout for one game. The options use code page 437, the VGA's built-in character set.

The layout affects the DOS prompt and games that accept typed text. Games that read key positions directly use
the same physical keys regardless of the DOS layout.

When you choose a layout other than United States, Geardox adds its driver to the game's `AUTOEXEC.BAT`
the next time it opens. KEYB loads into upper memory
when available. On FreeDOS with `memory = none` or `memory = xms`, Geardox uses MKEYB, which takes about 1 KB
of conventional memory. KEYB would take about 40 KB there.

MKEYB handles letters, numbers and accents, but lacks some AltGr symbols, such as `~` in Spanish and Italian
or `| @` in Swedish and Finnish. It can also substitute other characters for some accented capitals and symbols
such as `€`. If a game or setup program needs those characters, use `memory = umb` to load KEYB into upper
memory.

A built-in disk (`FreeDOS.hdd` or `MS-DOS.hdd`) takes its layout when Geardox creates it. To change it later,
edit the KEYB command in that disk's `AUTOEXEC.BAT`.

### Memory Modes

Choose a mode with `memory` under `[dos]`. Upper memory lets DOS load drivers outside the conventional memory
area that many games use. The `umb` and `ems` modes run the processor in V86 mode and provide VCPI. If a game
cannot run in V86 mode, try `xms` or `none`.

| Value | Memory made available | FreeDOS driver | MS-DOS driver |
| --- | --- | --- | --- |
| `xms` | Extended memory (XMS), suitable for many games using DOS/4GW | HIMEMX | HIMEM |
| `ems` | Expanded memory (EMS), XMS and upper memory | JEMMEX | HIMEM and EMM386 `RAM` |
| `umb` | XMS and upper memory, with EMS disabled | JEMMEX `NOEMS` | HIMEM and EMM386 `NOEMS` |
| `none` | Conventional memory only | — | — |

These are example amounts of free conventional memory with mouse and CD drivers loaded. When DOS loads high,
GDXPAD reserves memory below 32 KB so DOS extenders load above that address.

| `memory` | FreeDOS | MS-DOS 6.22 | MS-DOS 5.0 |
| --- | --- | --- | --- |
| `none` | 497 KB | 567 KB | 568 KB |
| `xms` | 598 KB | 576 KB | 598 KB |
| `umb` | 601 KB | 608 KB | 602 KB |
| `ems` | 601 KB | 608 KB | 608 KB |

Use `ems_kb` to request the game's minimum EMS. MS-DOS 5.0 asks EMM386 to reserve that amount rounded up to
a multiple of 16 KB. Other supported DOS versions can expose more. An explicit `memory` selects the mode
even when `ems_kb` is set. An explicit `ram_mb` prevents automatic RAM increases for EMS.

Available EMS is generally RAM minus about 1.5 MB. With at least 16 MB of RAM, ISA and VL-Bus Cirrus cards reserve
the 2 MB below the 16 MB boundary, or the 1 MB below it on a Pentium. MS-DOS extended memory stops at that
reservation, leaving up to about 12.5 MB of EMS, or 13.5 MB on a Pentium. The PCI Cirrus card has no such
reservation. MS-DOS 5.0 stops below 16 MB of extended memory on any model, and FreeDOS caps EMS at 32 MB.

### Files on the DOS C: Drive

With `folder = C:\ORION`, Geardox puts the game under `C:\ORION` and creates `C:\TEMP`. It generates
`C:\CONFIG.SYS` and `C:\AUTOEXEC.BAT` from the descriptor and game settings.

| DOS | Files and folders |
| --- | --- |
| FreeDOS | `C:\KERNEL.SYS` and `C:\FREEDOS\BIN`, which holds DOS commands, drivers and Geardox tools |
| MS-DOS | The imported system files, including `IO.SYS`, `MSDOS.SYS`, `COMMAND.COM` and `WINA20.386` if supplied, plus the installed programs under `C:\DOS` and Geardox's tools under `C:\GEARDOX` |
| Either DOS with imported UltraSound software | `C:\ULTRASND` when the card is enabled |

On MS-DOS, `C:\GEARDOX` contains the mouse and CD drivers, network drivers and Geardox's DOS utilities.
It includes GDXGUS for the UltraSound, GDXDBG for debugging, GDXIDLE to idle the PC while DOS waits for a key,
GDXPAD to reserve low memory for DOS extenders, and Enhanced DOSKEY for the DOS prompt.

Use `system_files = hidden` under `[dos]` to hide the system files and folders from a normal `DIR` listing.
Use `DIR /A` to see them.

When you or a game installer edits `CONFIG.SYS` or `AUTOEXEC.BAT`, Geardox saves the edited file in the
game's `FreeDOS` or `MS-DOS` save subfolder. It keeps the original generated version in `.base`. If the descriptor
or hardware settings later change the generated file, Geardox merges the changes. Your additions and removals
are preserved, your edits take priority on conflicting lines, and lines added by both appear once. Geardox
reports the merge. **Game > Game Files > Forget This Game's Changes** restores the generated startup files the
next time the game opens and resets the other per-game overrides.

With `folder = C:\`, game files share the root with DOS. Reserved DOS entries take priority over same-named
game entries, including the game's own `CONFIG.SYS` or `AUTOEXEC.BAT`. To avoid collisions, use a named
game folder. Geardox reserves the top-level folders `FREEDOS`, `DOS`, `GEARDOX` and `TEMP`, and uses
`C:\ULTRASND` for the imported UltraSound software when enabled.

For a game that boots directly from a floppy, set `floppy_a = disk.img` under `[drives]` and
`boot = a` under `[run]`.

### Save Recovery

Geardox reads game files from the source folder while the game runs. Edit that folder while the game is closed
so Geardox can pick up the changes on the next launch. If a file becomes unreadable during play, DOS gets a
disk error.

When a game closes, Geardox routes changes according to [Find your saves](#find-your-saves). Extra hard disks
made from writable folders also write back to their respective folders. Extra disks made from ZIPs or read-only
folders use their own save folders. Disk images keep changes in the image or its working copy.

In `Saves`, `FreeDOS` and `MS-DOS`, the `.deleted` list records files the game removed so they stay removed
on the next launch. New files use their DOS names. Changed files retain their names on your computer.

The game's `Disk` folder holds pending writes during play. If Geardox stops unexpectedly or a file cannot be
read or written during write-back, it keeps the pending changes and tries again the next time you open the game.

If the DOS filesystem is inconsistent at close, for example because you closed the game during a save, Geardox
keeps the drive with its pending writes and reports the problem. The next launch can resume from that drive,
including loading a save state that belongs to it. If the source files or startup files changed in the meantime,
Geardox puts the pending writes in `Disk/Changes.refused` and starts from the current source.
