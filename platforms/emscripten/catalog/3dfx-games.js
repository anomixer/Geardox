// 3dfx / Glide game catalog data (DOS only).
//
// Curated from public lists (MobyGames 3dfx platform listings, DOSBox-X Glide
// notes, soggi's 3dfx patch index, PureDOS/DAT Glide OVL archive, and Geardox's
// own game database). DOS only: many famous Voodoo2-era titles (Quake II,
// Unreal, Forsaken, Heretic II, Half-Life, GTA2, Tomb Raider II/III) were
// Windows 9x releases and are deliberately excluded. The catalog stores
// metadata only: no game images, no 3dfx drivers.
//
// Availability is derived by 3dfx-catalog.js, not stored per entry:
//   "online demo"  -> id present in sources (freely redistributable)
//   "own files"    -> DOS title; supply your own 3dfx build / retail files
//   "reference"    -> ref: 1, Windows-only 3dfx release, not runnable here
// api: "glide" = ships a Glide renderer, "patch" = needs a 3dfx build or the
// official 3dfx patch. Many of these were also sold as separate "3dfx" SKUs,
// so check the notes before assuming a given copy will run in Glide mode.
// v2: 1 = has explicit Voodoo2 support or a dedicated Voodoo2 patch.
// v2ready: 1 = Glide 2.x demo with no bundled Voodoo1-only overlay, so it uses
// whichever GLIDE2X.OVL the core injects (great for testing the Glide 2.56
// Voodoo2 driver).
// 37 DOS entries + 6 Windows-only reference entries = 43 total.
window.VOODOO_DATA = {
    source: "Curated from MobyGames 3dfx listings, DOSBox-X Glide notes, soggi 3dfx patches and Geardox gamedb",
    sourceUrl: "https://www.mobygames.com/platform/3dfx-voodoo/",
    count: 43,
    // Only freely redistributable demos are listed here. archive.org does not
    // send CORS headers, so the page fetches through proxy.corsfix.com.
    sources: {
        "tomb-raider-3dfx-demo": {
            url: "https://archive.org/download/tomb3dem/tomb3dem.zip",
            size: 2310970, dir: "tomb3dem", exe: "TOMB.EXE", proxy: "corsfix",
            memory: "ems", ems_kb: 8192
        },
        "asteroids-3dfx": {
            url: "https://archive.org/download/astr-3-dfx/ASTR3DFX.ZIP",
            size: 1474581, exe: "GAME.EXE", proxy: "corsfix",
            memory: "ems", ems_kb: 8192
        },
        "gta-3dfx-demo": {
            url: "https://image.dosgamesarchive.com/games/gta3dfx.zip",
            size: 9534974, dir: "GTA3DFX", exe: "GTADOS/DEMOFX.EXE", proxy: "corsfix",
            memory: "ems", ems_kb: 8192
        },
        "battle-arena-toshinden-3dfx": {
            url: "https://image.dosgamesarchive.com/games/tsddem3d.zip",
            size: 4584364, exe: "TSD.EXE", args: "-fx", proxy: "corsfix",
            memory: "ems", ems_kb: 8192
        }
    },
    games: [
        { id: "quake-glquake", t: "Quake (GLQuake)", y: 1996, dev: "id Software", genre: "FPS", api: "glide", ref: 1, exe: "GLQUAKE.EXE",
          note: "GLQuake is the Win32 build; the DOS release has no Glide renderer. Listed for reference only.",
          tip: "The original Glide showcase, but the DOS shareware runs in software mode only." },
        { id: "quake-scourge-of-armagon", t: "Quake: Scourge of Armagon", y: 1997, dev: "Rogue Entertainment", genre: "FPS", api: "glide", ref: 1, exe: "GLQUAKE.EXE",
          note: "Mission pack 1; launches through GLQuake.",
          tip: "Needs the base GLQuake install; the mission pack data alone will not start." },
        { id: "quake-dissolution-of-eternity", t: "Quake: Dissolution of Eternity", y: 1997, dev: "Rogue Entertainment", genre: "FPS", api: "glide", ref: 1, exe: "GLQUAKE.EXE",
          note: "Mission pack 2; launches through GLQuake.",
          tip: "Same as the other mission pack: base GLQuake must be present." },
        { id: "hexen-ii", t: "Hexen II", y: 1997, dev: "Raven Software", genre: "FPS", api: "glide", ref: 1,
          note: "Windows and Mac OS only (3dfx MiniGL/OpenGL); no DOS build. Listed for reference only.",
          tip: "A landmark 3dfx title, but this MS-DOS emulator cannot run the Win32 executable." },
        { id: "hexen-ii-portal-of-praevus", t: "Hexen II: Portal of Praevus", y: 1998, dev: "Raven Software", genre: "FPS", api: "glide", ref: 1,
          note: "Expansion pack for the Windows/Mac game; reference only, no DOS build.",
          tip: "Needs the base Hexen II Win32 install." },
        { id: "shadow-warrior", t: "Shadow Warrior", y: 1997, dev: "3D Realms", genre: "FPS", api: "glide", star: 1,
          note: "Retail build includes a Glide renderer.",
          tip: "Build-engine game; Glide mode is selected in the setup utility." },
        { id: "blood", t: "Blood", y: 1997, dev: "Monolith Productions", genre: "FPS", api: "patch", v2: 1,
          note: "Needs the retail 3dfx build or the official 3dfx patch (3DFX.EXE); Voodoo2 works with the SST clock variables.",
          tip: "The Build engine original is software-only; only the 3dfx SKU/patch adds Glide." },
        { id: "redneck-rampage", t: "Redneck Rampage", y: 1997, dev: "Xatrix Entertainment", genre: "FPS", api: "patch",
          note: "Official 3dfx patch adds a Glide renderer.",
          tip: "Same Build-engine caveat as Blood: the base game is software-only." },
        { id: "redneck-rampage-rides-again", t: "Redneck Rampage Rides Again", y: 1998, dev: "Xatrix Entertainment", genre: "FPS", api: "patch",
          note: "Standalone expansion with a 3dfx patch.",
          tip: "Runs on the Redneck Rampage engine; apply the matching patch version." },
        { id: "turok-dinosaur-hunter", t: "Turok: Dinosaur Hunter", y: 1997, dev: "Iguana Entertainment", genre: "FPS", api: "glide", ref: 1,
          note: "PC port is Windows 95 only (the console original is N64); no DOS build. Listed for reference only.",
          tip: "Famous Voodoo2 SLI benchmark, but not runnable in this MS-DOS core." },
        { id: "carmageddon", t: "Carmageddon", y: 1997, dev: "Stainless Games", genre: "Racing", api: "patch", v2: 1, star: 1,
          note: "DOS 3dfx patch adds Glide and Voodoo2 support; a separate Voodoo2 patch (Carmageddon_3dfxV2) also exists.",
          tip: "One of the few DOS games with an explicit Voodoo2 patch; needs Voodoo2 selected in Machine settings." },
        { id: "carmageddon-splat-pack", t: "Carmageddon: Splat Pack", y: 1997, dev: "Stainless Games", genre: "Racing", api: "patch", v2: 1,
          note: "Expansion; use the matching 3dfx + Voodoo2 patches.",
          tip: "Install over the base game before patching." },
        { id: "whiplash", t: "Whiplash (Fatal Racing)", y: 1995, dev: "Gremlin Interactive", genre: "Racing", api: "glide", star: 1,
          note: "Released as Fatal Racing in Europe; the 3dfx build is the Glide version.",
          tip: "Early Glide title; track geometry looks dramatically better than the software build." },
        { id: "screamer-2", t: "Screamer 2", y: 1996, dev: "Graffiti", genre: "Racing", api: "glide",
          note: "Ships a Glide renderer.",
          tip: "Arcade rally racing; Glide mode is picked in the launcher." },
        { id: "hi-octane", t: "Hi-Octane", y: 1995, dev: "Bullfrog Productions", genre: "Racing", api: "glide",
          note: "Ships a Glide renderer.",
          tip: "Very early Voodoo title from the Magic Carpet engine." },
        { id: "nascar-racing-2", t: "NASCAR Racing 2", y: 1996, dev: "Papyrus Design Group", genre: "Racing", api: "glide",
          note: "Ships a Glide renderer.",
          tip: "Papyrus sim; Glide mode removes most of the software-mode frame drops." },
        { id: "indycar-racing-ii", t: "IndyCar Racing II", y: 1996, dev: "Papyrus Design Group", genre: "Racing", api: "glide",
          note: "Ships a Glide renderer.",
          tip: "Same engine family as NASCAR Racing 2." },
        { id: "terminal-velocity", t: "Terminal Velocity", y: 1995, dev: "Terminal Reality", genre: "Space sim", api: "glide", star: 1,
          note: "Ships a Glide renderer.",
          tip: "Fast 6DoF shooter; one of the earliest games built around Glide." },
        { id: "fury3", t: "Fury3", y: 1995, dev: "Terminal Reality", genre: "Space sim", api: "patch",
          note: "3dfx build or patch required.",
          tip: "Windows-era sibling of Terminal Velocity; the DOS 3dfx build is the one to look for." },
        { id: "hellbender", t: "Hellbender", y: 1996, dev: "Terminal Reality", genre: "Space sim", api: "glide",
          note: "Ships a Glide renderer.",
          tip: "Sequel to Fury3 with co-op support." },
        { id: "descent", t: "Descent", y: 1995, dev: "Parallax Software", genre: "Space sim", api: "patch",
          note: "Needs the 3dfx build or the official 3dfx patch.",
          tip: "The original shipped software-only; the 3dfx patch is a separate download." },
        { id: "descent-ii", t: "Descent II", y: 1996, dev: "Parallax Software", genre: "Space sim", api: "glide", v2: 1, star: 1,
          note: "3dfx release ships a Glide renderer (D2_3DFX.EXE); DOS patch 1.2 + 3dfx patch R6 explicitly add Voodoo2 support.",
          tip: "One of the best-documented Voodoo2 DOS paths; Glide mode makes the coloured lighting and smoke much clearer." },
        { id: "mechwarrior-2-31st-century-combat", t: "MechWarrior 2: 31st Century Combat", y: 1995, dev: "Activision", genre: "Mech sim", api: "glide", star: 1,
          note: "Ships a Glide renderer in the 3dfx release.",
          tip: "The DOS 3dfx build is the one with Glide; the plain release is software-only." },
        { id: "mechwarrior-2-ghost-bears-legacy", t: "MechWarrior 2: Ghost Bear's Legacy", y: 1996, dev: "Activision", genre: "Mech sim", api: "glide",
          note: "Expansion with Glide support in the 3dfx release.",
          tip: "Install over the base game and use the matching executable." },
        { id: "mechwarrior-2-mercenaries", t: "MechWarrior 2: Mercenaries", y: 1996, dev: "Activision", genre: "Mech sim", api: "glide",
          note: "Standalone expansion with Glide support.",
          tip: "Same engine as MechWarrior 2; Glide path is identical." },
        { id: "earthsiege-2", t: "Earthsiege 2", y: 1996, dev: "Dynamix", genre: "Mech sim", api: "glide",
          note: "Ships a Glide renderer.",
          tip: "Dynamix mech sim; Glide mode is much smoother than software." },
        { id: "ef2000", t: "EF2000", y: 1995, dev: "Digital Image Design", genre: "Flight sim", api: "patch", star: 1,
          note: "Needs the 3dfx build or the official 3dfx patch.",
          tip: "One of the most demanding DOS flight sims; the 3dfx patch is the only way to get Glide." },
        { id: "super-ef2000", t: "Super EF2000", y: 1996, dev: "Digital Image Design", genre: "Flight sim", api: "patch",
          note: "3dfx build or patch required.",
          tip: "Enhanced EF2000 release; match the patch to the installed version." },
        { id: "tomb-raider", t: "Tomb Raider", y: 1996, dev: "Core Design", genre: "Action adventure", api: "patch", star: 1,
          note: "DOS release plus the official 3dfx patch.",
          tip: "The 3dfx patch adds the accelerated renderer seen in the Voodoo-era screenshots." },
        { id: "tomb-raider-unfinished-business", t: "Tomb Raider: Unfinished Business", y: 1997, dev: "Core Design", genre: "Action adventure", api: "patch",
          note: "Expansion; uses the patched Tomb Raider engine.",
          tip: "Install after patching the base game." },
        { id: "battle-arena-toshinden", t: "Battle Arena Toshinden", y: 1996, dev: "Tamsoft", genre: "Fighting", api: "glide",
          note: "DOS port with Glide support.",
          tip: "One of the few 3D fighting games on DOS with a Glide path." },
        { id: "vr-soccer-96", t: "VR Soccer '96", y: 1996, dev: "Gremlin Interactive", genre: "Sports", api: "glide",
          note: "Ships a Glide renderer.",
          tip: "Also sold as Actua Soccer in some regions." },
        { id: "magic-carpet-2", t: "Magic Carpet 2: The Netherworlds", y: 1995, dev: "Bullfrog Productions", genre: "Action", api: "patch",
          note: "3dfx build or patch required.",
          tip: "The Glide patch transforms the terrain view compared with software mode." },
        { id: "extreme-assault", t: "Extreme Assault", y: 1997, dev: "Blue Byte", genre: "Action", api: "glide",
          note: "Ships a Glide renderer; official patch 1.2.3 adds 3dfx support (XA_DEMO also ships GLIDE2X.OVL).",
          tip: "Helicopter action; Glide mode is the intended way to play." },
        { id: "incoming", t: "Incoming", y: 1998, dev: "Rage Software", genre: "Space sim", api: "glide", v2: 1,
          note: "Late MS-DOS 3D shooter; a 1998 OEM/bundle edition was explicitly optimised for 3dfx Voodoo2 and NVIDIA Riva 128.",
          tip: "Bring your own files (the Voodoo2-optimised disc is not freely redistributable). Select Voodoo2 and press Use on the Glide 2.56 driver." },
        { id: "asteroids-3dfx", t: "Asteroids 3DFX (demo)", y: 1997, dev: "Moopy / GPF", genre: "Shooter", api: "glide", v2ready: 1, star: 1,
          note: "Public-domain demo that requires a Voodoo card and Glide; run GAME.EXE. No bundled GLIDE2X.OVL, so the core injects the driver you installed.",
          tip: "Tiny Glide-only demo and the fastest smoke test for Voodoo2: select Voodoo2, press Use on the Glide 2.56 driver, then Online import." },
        { id: "tomb-raider-3dfx-demo", t: "Tomb Raider Demo (3Dfx version)", y: 1997, dev: "Core Design", genre: "Action adventure", api: "glide", v2ready: 1, star: 1,
          note: "Official 3dfx demo. Run SETUP.EXE once if the renderer is not already set to 3dfx; no bundled GLIDE2X.OVL, so the core injects the installed driver.",
          tip: "Small official demo that also works as a Voodoo2 + Glide 2.56 test: select Voodoo2, press Use on the 2.56 driver, then Online import." },
        { id: "battle-arena-toshinden-3dfx", t: "Battle Arena Toshinden Demo (3Dfx)", y: 1997, dev: "Playmates Interactive", genre: "Fighting", api: "glide", v2ready: 1, star: 1,
          exe: "TSD.EXE",
          note: "DOS/4GW 3dfx demo v2.5 (TSD.EXE -fx, from tsddem3d.zip); no bundled GLIDE2X.OVL, so the core injects the installed Glide driver.",
          tip: "Fourth online-importable Glide demo and a good Voodoo2 test: select Voodoo2, press Use on the Glide 2.56 driver, then Online import (auto-runs TSD.EXE -fx)." },
        { id: "redguard", t: "The Elder Scrolls Adventures: Redguard", y: 1998, dev: "Bethesda Softworks", genre: "Action adventure", api: "glide", v2: 1, star: 1, exe: "REDGUARD/RGFX.EXE",
          note: "MS-DOS-only release with a dedicated Glide renderer (RGFX.EXE); Geardox's own game database flags it voodoo = on.",
          tip: "A true late-era DOS Glide title that suits Voodoo2 (12 MB, dual TMU). Press Apply 3dfx profile, then Use the Glide 2.56 driver." },
        { id: "archimedean-dynasty", t: "Archimedean Dynasty", y: 1996, dev: "Blue Byte", genre: "Space sim", api: "patch",
          note: "MS-DOS and Windows; official patch 1.120 plus the 3dfx patch adds a Glide renderer.",
          tip: "Apply patch 1.120 before the 3dfx patch; the DOS build is the one this emulator can run." },
        { id: "screamer-rally", t: "Screamer Rally", y: 1997, dev: "Graffiti", genre: "Racing", api: "glide",
          note: "MS-DOS release built around the 3dfx Voodoo Graphics chipset.",
          tip: "Follow-up to Screamer 2; select Glide in the launcher and press Use on the Voodoo Graphics driver." },
        { id: "grand-theft-auto-3dfx", t: "Grand Theft Auto (3dfx build)", y: 1997, dev: "DMA Design", genre: "Action", api: "patch", exe: "GTADOS/GTAFX.EXE",
          note: "DOS 3dfx build (GTAFX.EXE) shipped with the retail GTA 1 PC CD and is recognised in Geardox's game database; the standard DOS executable is software-only.",
          tip: "Supply your own retail GTA 1 files: GTADOS/GTAFX.EXE is the 3dfx build. The free gta3dfx demo below uses DEMOFX.EXE instead." },
        { id: "gta-3dfx-demo", t: "Grand Theft Auto 3dfx Demo", y: 1997, dev: "DMA Design", genre: "Action", api: "glide", star: 1, exe: "GTADOS/DEMOFX.EXE",
          note: "Freely redistributable DOS 3dfx demo built for Voodoo Graphics (Glide 2.3); ships GLIDE2X.OVL and DEMOFX.EXE inside GTA3DFX/GTADOS/.",
          tip: "Third online-importable Glide demo. Select Voodoo Graphics (not Voodoo2) and press Use on the Glide 2.42 driver. Use Online import." }
    ]
};
