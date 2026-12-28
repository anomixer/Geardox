# Pentium, Pentium MMX and Pentium II on PCI Boards — What MS-DOS Software Relies On

## 1. Overview

Twelve models sit on a PCI board: six with a Pentium (P54C), three with a Pentium MMX (P55C) and three with a Pentium II. The CPU is the 486 core with a few new instructions and its own timing model, so the `i386_cpu` resource still applies. The board is the AT board of `pc_at_board` (PICs, PIT, DMA, CMOS, 8042, floppy, ISA cards, A20) with a chipset added: an Intel 430FX (82437FX host bridge) and a PIIX (82371FB) for the Pentium and Pentium MMX, or a 440FX (82441FX) and a PIIX3 (82371SB) for the Pentium II. The video card is by default a PCI Cirrus GD5446, a 2 MB sibling of the GD5428 in `pc_video`.

| Model key | CPU clock | Bus clock | Ratio | EDX at reset, CPUID signature |
|---|---:|---:|---:|---|
| `pentium_75` | 75 MHz | 50 MHz | 1.5 | 0521h (stepping B1) |
| `pentium_90` | 90 MHz | 60 MHz | 1.5 | 0521h |
| `pentium_100` | 100 MHz | 66.67 MHz | 1.5 | 0521h |
| `pentium_133` | 133.33 MHz | 66.67 MHz | 2 | 0525h (C2) |
| `pentium_166` | 166.67 MHz | 66.67 MHz | 2.5 | 052Ch (cC0) |
| `pentium_200` | 200 MHz | 66.67 MHz | 3 | 052Ch |
| `pentium_mmx_166` | 166.67 MHz | 66.67 MHz | 2.5 | 0543h |
| `pentium_mmx_200` | 200 MHz | 66.67 MHz | 3 | 0543h |
| `pentium_mmx_233` | 233.33 MHz | 66.67 MHz | 3.5 | 0543h |
| `pentium_ii_233` | 233.33 MHz | 66.67 MHz | 3.5 | 0634h (C1) |
| `pentium_ii_266` | 266.67 MHz | 66.67 MHz | 4 | 0634h |
| `pentium_ii_300` | 300 MHz | 66.67 MHz | 4.5 | 0634h |

- **The board is "Generic Pentium 430FX",** or "Generic Pentium II 440FX" for the Pentium II. RAM is 8, 16, 32, 64 or 128 MB. The default setting is 8 MB, as on the AT boards. The PCI clock is half the bus clock (25, 30 or 33.33 MHz); ISA stays at 8.33 MHz.
- **Selecting it:** `--model pentium_133`, `--video gd5446`, or `model =` and `video =` in a `.gdox` descriptor. `--cpu-mhz` changes the CPU clock only; the bus clock and the signature follow the model.
- **Video fallbacks:** Auto picks the GD5446. The VL-Bus card falls back to the ISA GD5428 here ("This machine has no VL-Bus slot"), and the GD5446 on an AT model does too ("This machine has no PCI slot"). ISA cards work in both. On the AT models CF8h–CFFh, 4D0h–4D1h and CF9h read FFh and drop writes.
- **The PCI board runs the CPU looser:** a compiled block may run past the end of a slice, software interrupts don't end a batch, and a slice is 40,000 machine clocks, not 20,000, so device events can come a few hundred clocks late.

---

## 2. The Pentium Core

The 486's instructions and behaviour stay (BSWAP, XADD, CMPXCHG, INVD, WBINVD, INVLPG, EFLAGS.AC, CR0.NE/WP/AM/NW/CD, #AC, the on-chip x87, without the FDIV flaw). CR0 resets to 60000010h. The Pentium MMX adds MMX and RDPMC (§2.5), and the Pentium II adds the family 6 instructions and registers (§2.6). Not implemented: SMM and RSM, the APIC, SYSENTER and SYSEXIT, FXSAVE and FXRSTOR.

### 2.1 CPUID

CPUID exists on all twelve models and EFLAGS.ID (bit 21) toggles. The DX4 has it too; the 386s and other 486s raise #UD.

| EAX | Returns |
|---:|---|
| 0 | EAX 1 (2 on the Pentium II), EBX 756E6547h, EDX 49656E69h, ECX 6C65746Eh ("GenuineIntel") |
| 1 | EAX the model's signature (family 5 model 2, family 5 model 4 with MMX, family 6 model 3 on the Pentium II), EBX and ECX 0, EDX the features: 000001B1h, 008001B1h with MMX, 008091B1h on the Pentium II |
| 2 | Pentium II only: EAX 03020101h, EBX and ECX 0, EDX 0C040843h (16 KB instruction, 16 KB data and 512 KB L2 caches) |
| other | All registers 0 |

EDX 1B1h reports FPU (bit 0), TSC (4), MSR (5), MCE (7) and CX8 (8). 800000h (bit 23) is MMX, and the Pentium II's 9000h adds MTRR (12) and CMOV (15). VME, DE, PSE, PAE, APIC, SEP, PGE, MCA and FXSR read 0 on every model, because they aren't implemented.

### 2.2 CR4

MOV CR4 exists on these models (#UD on a 386 or 486). Bits 0–4 and 6 (5Fh) are writable, and PCE (bit 8) with MMX or on a Pentium II; a 1 in any other bit raises #GP(0). CR4 is 0 at power on and after every CPU reset. Only two bits do anything: with TSD (bit 2) RDTSC raises #GP(0) above CPL 0, so always in virtual-8086 mode, and without PCE so does RDPMC. VME, PVI, DE, PSE and MCE (bits 0, 1, 3, 4, 6) are stored with no effect: no virtual interrupts, I/O breakpoints, 4 MB pages (PDE bit 7) or exception 18.

### 2.3 Time Stamp Counter

- **RDTSC (0F 31)** returns EDX:EAX, the CPU clocks since the last CPU reset, in the model's CPU clock with the Pentium stalls and bus waits included. It starts at 0 and costs 7 clocks at CPL 0 and 12 above, or 8 and 13 with MMX and on a Pentium II.
- **Any CPU reset starts it again from 0** (port 92h bit 0, CF9h, a triple fault); WRMSR to MSR 10h sets it, on a Pentium II only from EAX: the high half becomes 0. Real mode always allows RDTSC. SeaBIOS calibrates its delays with it.

### 2.4 Model-specific registers and new instructions

RDMSR (0F 32) and WRMSR (0F 30) take the index in ECX and the value in EDX:EAX. Real mode allows them; protected and virtual-8086 mode need CPL 0 (else #GP(0)). An index outside the table is #GP(0): 03h, 0Ah, 0Fh and 14h and up. This is the table of the Pentium and Pentium MMX; the Pentium II has its own (§2.6).

| Index | Register | Behaviour |
|---:|---|---|
| 00h, 01h | Machine check address and type | Stored |
| 02h, 04h–09h, 0Bh–0Eh | Test registers TR1 to TR12 (parity, caches, TLB, BTB, feature control) | Stored, test nothing |
| 10h | Time Stamp Counter | Live |
| 11h | CESR, performance event select | Stored |
| 12h, 13h | Performance counters 0 and 1 | Stored, count nothing |

All are 64 bits and 0 after power on or a CPU reset. MOV to or from TR3–TR7 is #UD on a Pentium (the MSRs replace them). CMPXCHG8B (0F C7 /1) compares EDX:EAX with an 8-byte operand: equal stores ECX:EBX and sets ZF, else writes the operand back unchanged, clears ZF and loads EDX:EAX; a register operand or another /r is #UD. These four opcodes are #UD on the 386 and 486; the exceptions are the 486's.

### 2.5 MMX (Pentium MMX and Pentium II)

- **The 57 instructions** work on MM0–MM7, which are the significands of the x87's physical registers R0–R7. On the other models they are #UD.
- **Every MMX instruction but EMMS** sets TOP to 0 and all the tags to valid; EMMS sets TOP to 0 and the tags to empty (FFFFh). A write to an MM register sets its sign and exponent to FFFFh, so the x87 sees a NaN, an infinity or an unsupported format in it, and the tag word shows it as special (2). Code that leaves without EMMS can cause an x87 stack overflow on the next push.
- **Exceptions, in this order:** #UD with CR0.EM or for an unused /r or a memory operand of 71h–73h, #NM with CR0.TS, a pending x87 error (#MF with CR0.NE), then the faults of the memory operand.
- **RDPMC (0F 33)** returns the low 40 bits of performance counter ECX (0 or 1) in EDX:EAX. It raises #GP(0) for another ECX, and above CPL 0 unless CR4.PCE is set. The counters hold what software wrote.

### 2.6 The Pentium II's instructions and registers

- **New instructions:** CMOVcc (0F 40–4F), FCMOVcc, FCOMI, FCOMIP, FUCOMI, FUCOMIP and UD2 (0F 0B). CMOVcc always reads its memory operand, and can fault with the condition false. On the other models CMOVcc is #UD, UD2 is the same #UD, and the x87 forms are undefined encodings.
- **Model-specific registers.** Any other index is #GP(0), the Pentium's 11h–13h included. All are 0 after power on or a CPU reset except where the table says so.

| Index | Register | Behaviour |
|---:|---|---|
| 00h, 01h | Machine check address and type | Stored |
| 10h | Time Stamp Counter | Live |
| 1Bh | APIC base | Stored, reads FEE00100h at first. There is no APIC |
| 2Ah, 33h | Power on configuration, test control | Stored |
| 79h, 11Ah | Microcode update and L2 command triggers | Write only and ignored; a read is #GP(0) |
| 88h–8Bh, 116h, 118h, 119h, 11Bh, 11Eh | L2 cache data, address, ECC and control. 8Bh is the microcode update signature | Stored. CPUID leaves 8Bh alone, so 0 written there reads back as "no update" |
| C1h, C2h, 186h, 187h | Performance counters 0 and 1 and their event selectors | Stored, count nothing. A counter write takes 32 bits, sign extended to 40 |
| FEh | MTRRcap | 508h, read only: a write is #GP(0) |
| 1D9h, 1DBh–1DEh | Debug control, last branch and last exception | Stored, never updated |
| 1E0h | Fast string control | Stored, 4 at first |
| 200h–20Fh, 250h, 258h, 259h, 268h–26Fh, 2FFh | MTRRs | Stored, no effect. SeaBIOS writes them in POST |

The MTRRs matter to DOS games for the Voodoo Graphics. Its DOS drivers (`GLIDE2X.OVL`) of Glide 2.46 and 2.48 read MSR 200h without checking for it: it works on the Pentium II, and is #GP(0) on the Pentium and Pentium MMX, where the game hangs. The Voodoo2's DOS driver, Glide 2.56, runs on the Pentium.

---

## 3. Timing

Clocks are counted the same in the interpreter and the dynarec, with no bus model (no prefetch queue, DRAM rows or cache lines). On the Pentium and Pentium MMX each instruction costs the clocks of Intel's Pentium table, with these rules:

- **Pairing:** two instructions in a row issue together when the first is UV or PU and the second UV or PV, and the second neither reads nor writes a general register the first writes (two PUSHes or two POPs may share ESP; the flags aren't checked). A prefixed instruction can only be the first of a pair, instructions over 7 bytes (prefixes not counted) don't pair, a branch pairs only as the second. A pair costs its longer half; two paired read-modify-write add 2.
- **Address generation interlock:** 1 clock when an address uses a register the previous instruction or pair wrote. **Prefixes:** 1 clock each (LOCK, segment, 66h, 67h, the 0Fh of two-byte opcodes except near Jcc), so 16-bit code in a 32-bit segment pays it on nearly every instruction.
- **Branches:** static, no branch target buffer. A backward taken or forward not-taken branch costs nothing extra; any other outcome adds 3 clocks (4 for a paired Jcc). **x87:** throughput clocks, FXCH free after an FX instruction, 1 more clock for an FMUL right after another, FDIV busy time by precision, no latency. **Memory:** one fitted average per operand stands for misses and DRAM, misaligned accesses cost nothing extra, and devices keep a flat wait per access.

**The Pentium MMX** differs in a few rules: instructions of 8 to 11 bytes can be the first of a pair, a segment or LOCK prefix costs 1 clock, F2h or F3h on an MMX instruction 1 and the other prefixes 2, the 0Fh of a two-byte opcode is free, a badly predicted branch costs 1 clock more, and memory operands wait less on average. Most MMX instructions take 1 clock and pair, with one multiplier and one shifter. EMMS takes 59.

**The Pentium II** has no pairing or interlocks, and prefixes cost only on port and string I/O. Each instruction costs a fixed fraction of a clock for its micro-ops (0.56 of a clock each), whatever is around it, so moving instructions about doesn't change the time. A branch against its static direction adds 3 clocks, FDIV and FSQRT 18, and DIV and IDIV 12, 21 or 37 by operand size. Microcoded instructions keep the Pentium's clocks. The figures are averages fitted to games: the fractions add up inside, and RDTSC reads whole clocks, so a single instruction can measure as 0 or 1.

---

## 4. PCI Configuration

### 4.1 Mechanism #1

| Port | Name | Behaviour |
|---|---|---|
| CF8h | CONFADD | 32-bit access only (byte and word accesses are not decoded). Bit 31 enable, 23–16 bus, 15–11 device, 10–8 function, 7–2 register. Only bits 80FFFFFCh are kept |
| CFCh–CFFh | CONFDATA | Any width. A byte at CFC+n is register byte (CONFADD register + n); a dword is four byte accesses in order |

- **A cycle goes nowhere** (reads FFh a byte, writes dropped) when bit 31 is clear, the bus isn't 0, the device is above 20 or empty, or the function isn't one the device has.
- **Writes are byte by byte and masked per register.** Read-only and reserved bits drop writes; unlisted registers read 00h. Mechanism #2 isn't implemented.

### 4.2 Bus 0

Device numbers are the board's IDSEL wiring: host bridge 0, PIIX 7, slots 8 to 11.

| Device | Function | Dword at 00h | Class | What |
|---:|---:|---|---|---|
| 0 | 0 | 122D8086h (12378086h on a Pentium II) | 060000h | 82437FX or 82441FX host bridge |
| 7 | 0 | 122E8086h (70008086h) | 060100h | PIIX or PIIX3 ISA bridge, header type 80h (multifunction) |
| 7 | 1 | 12308086h (70108086h) | 010180h | PIIX or PIIX3 IDE |
| 8 | 0 | 00B81013h | 030000h | Cirrus GD5446, only with that card |
| 9 | 0 | 0001121Ah (0002121Ah) | 000000h (040000h) | 3dfx Voodoo Graphics (Voodoo2), only with that card |
| 10 | 0 | 0002121Ah | 040000h | Second 3dfx Voodoo2, only with Voodoo2 SLI |
| 11 | — | FFFFFFFFh | — | Empty slot. Slot 10 too, without SLI |

---

## 5. The 82437FX Host Bridge (device 0)

| Offset | Register | Reset | Notes |
|---|---|---|---|
| 04h, 07h | PCICMD, PCISTS high byte | 06h, 02h | PCICMD bit 1 (memory access) is the only writable bit; PCISTS bits 5, 4 (aborts) clear on a write of 1 |
| 0Dh, 50h, 58h, 68h | MLT, PCON, DRAMT, DRT | 00h | Stored |
| 52h | CC (cache control) | 42h | Stored; the strap reads as a 256 KB L2. No cache is modelled |
| 57h | DRAMC | 01h | Bits 7–6 hole enable, below. Others stored |
| 59h–5Fh | PAM0–PAM6 | 00h | A view of the upper memory map, §5.1 |
| 60h–64h | DRB0–DRB4 | RAM size | All five read the RAM in 4 MB units, up to 20h (128 MB). Bits 5–0 writable, change nothing |
| 72h | SMRAM | 02h | Stored. SMM isn't emulated; A0000h–BFFFFh is never remapped |

- **The hole (DRAMC bits 7–6 = 10b)** opens 15–16 MB to the bus. It resets set only with an ISA Cirrus card and 16 MB or more, for that card's aperture; it can't hold the 2 MB block at 14 MB, so the VGA BIOS gives that card no linear buffer. With the GD5446 DRAMC reads 01h and all RAM is usable. Software can change it, and the aperture moves over or under RAM. 01b (512–640 KB) is stored and does nothing.

### 5.1 Shadowing and PAM

- **SeaBIOS locks the upper memory with the shadow register at 404h–407h** (it reads "GDOX"), as on the AT boards, not through PAM. After POST the F segment and the option ROMs are read-only RAM and the free space between them is open (reads FFh, drops writes).
- **PAM is a view of that map,** kept in 4 KB pages. A PAM read gives each 16 KB segment's state from its first page: bit 0 read, bit 1 write (0 open, 1 read-only, 2 write-only, 3 read/write), bit 2 cacheable (kept as written, and reads 0 while the segment isn't readable). PAM0's segment has sixteen pages, and its state is also the first one's. After POST PAM0 reads 10h, segments holding ROMs 11h, free ones 00h.
- **A PAM write that changes a nibble sets all the pages of that segment,** so a UMB manager that makes a free segment RAM with a nibble of 3 works (UMBPCI does this on 430FX boards). The last write wins, from PAM or from 404h. PAM0 holds F0000h–FFFFFh in its upper nibble only; PAM1–PAM4 hold C0000h–DFFFFh, PAM5 and PAM6 E0000h–EFFFFh. A write-only page reads its RAM, and a disabled F segment stays readable.

### 5.2 The 82441FX (Pentium II)

The 440FX's bridge keeps the 430FX's layout. What differs:

| Offset | Register | Reset | Notes |
|---|---|---|---|
| 04h–05h, 06h, 08h | PCICMD, PCISTS low byte, revision | 06h, 80h, 02h | PCICMD bits 6 and 8 are the writable ones |
| 50h–56h, 58h, 70h–71h | PMCCFG, deturbo counter, DBC, auxiliary control, DRAM row types, DRAM timing, multi-transaction timer, CPU latency | 0204h at 50h, 80h at 53h, 10h at 58h and 71h | Stored |
| 57h | DRAMC | 01h | Stored. The memory hole isn't here |
| 59h–5Fh | PAM0–PAM6 | 00h | As in §5.1, with only the read and write bits of each nibble |
| 60h–67h | DRB0–DRB7 | RAM size | All eight read the RAM in 8 MB units |
| 68h | FDHC | 00h | Bits 7–6 are the hole of §5: 10b opens 15–16 MB |
| 90h, 93h | Error command, reset control | 00h | Stored; a reset goes through CF9h |

On both bridges, once SMRAM bit 4 (D_LCK) is set, bit 6 (D_OPEN) clears and neither can be changed.

---

## 6. The PIIX (device 7)

### 6.1 Function 0: ISA bridge

| Offset | Register | Reset | Notes |
|---|---|---|---|
| 04h, 07h | PCICMD, PCISTS high byte | 07h, 02h | PCICMD bit 3 is the only writable bit; PCISTS bits 5–3 clear on a write of 1 |
| 4Ch, 4Eh | IORT, XBCS | 4Dh, 03h | Stored |
| 60h–63h | PIRQRC A–D | 80h | IRQ (bits 3–0), and bit 7 set for no routing. Stored |
| 69h, 6Ah, 70h–71h, 76h–79h | TOM, MSTAT, MBIRQ, MBDMA, PCSC | 02h, 04h, 80h, 0Ch, 0002h | Stored; memory and DMA aren't affected |
| A0h–AEh | SMICNTL, SMIEN, SEE, FTMR, SMIREQ, timers | 08h, 0Fh at A8h | Stored; SMIREQ clears bits written 0. No SMI is raised |

No interrupt goes through the PIRQ lines, so their routing only has to read back and the PICs stay edge triggered. The video card can still raise its legacy IRQ 9.

| Port | Register | Behaviour |
|---|---|---|
| 4D0h, 4D1h | ELCR1, ELCR2 | Bits 7–3 and bits 7, 6, 4–1 stored. Changes nothing: no IRQ is level triggered |
| CF9h | Reset control | A rising bit 2 resets the CPU as port 92h bit 0 does. Bit 1 is stored and read back, bit 2 reads 0 |

A CF9h reset restarts only the CPU (§2.3). RAM, the devices and every PCI register keep their values, even with bit 1 (hard reset) set. A20 opens as in `pc_at_board` §2.1. `get_system_status` reports `board.last_reset_cause` as `port_92`. Bit 2 stays stored, so a second reset needs a write with bit 2 at 0 first.

### 6.2 Function 1: IDE

| Offset | Register | Reset | Notes |
|---|---|---|---|
| 04h, 06h–07h | PCICMD, PCISTS | 00h, 0280h | PCICMD bits 0 (I/O) and 2 writable; PCISTS bits 13–11 clear on a write of 1 |
| 09h | Class interface | 80h | Legacy-mode channels, which SeaBIOS needs |
| 20h | BMIBA | 0 | Not writable: bus master IDE isn't emulated, DOS drivers stay on PIO |
| 40h–41h, 42h–43h | IDETIM primary, secondary | 0000h | Stored except bit 14. Bit 15 decodes the channel; timing bits do nothing |

- **A channel answers only when PCICMD bit 0 and its IDETIM bit 15 are set.** SeaBIOS sets both; before that the ports read as open bus (always decoded on the AT boards). The drives, IRQ14 and IRQ15 are those of `pc_ide_cdrom`; SeaBIOS finds them through this function, not by probing the ISA ports.
- **The hard disks are faster than on the 386 and 486.** Those have a 1992 WD Caviar AC2120 (3605 rpm, 14.7 ms average seek, 32 KB read-ahead, no write cache). The PCI boards have a 1996 Quantum Fireball TM (4500 rpm, 10.5 ms to read and 12 ms to write, 76 KB cache).
- **The Fireball caches writes.** A write that fits ends about 0.3 ms after its data, while the drive goes on writing. The next command that needs the media waits for it. SET FEATURES 82h turns the cache off and 02h on; a hardware or software reset turns it on. FLUSH CACHE (E7h) is aborted, as the drive doesn't have it. Only the timing is emulated: the image has each sector before the guest sees the write end. `get_ide_status` shows `write_cache`.

### 6.3 The PIIX3 (Pentium II)

Both functions work as above. The differences are in stored bits: PCICMD bit 8 is writable, XBCS (4Eh) goes on in bit 0 of 4Fh, TOM (69h) bit 2 is writable and bit 0 isn't, MSTAT (6Ah) resets to 00h with bits 0, 6 and 7 writable, there is one MBIRQ register (70h), 80h and 82h are the APIC base and deterministic latency, IDETIM bit 14 is writable and bits 11–10 aren't, and the IDE function adds SIDETIM at 44h. The USB function isn't there: function 2 reads FFh and MSTAT bit 4, which would show it, reads 0. The IDE is PIO only, as on the PIIX.

---

## 7. The PCI GD5446

1013:00B8h at device 8, class 030000h, CR27 reads B8h, 2 MB of video memory, interrupt pin 0.

| Offset | Register | Behaviour |
|---|---|---|
| 04h | PCICMD | Bits 0 (I/O), 1 (memory) and 5 (palette snoop) writable. The VGA ports and A0000h window answer regardless |
| 10h | BAR0 | Bits 31–24 writable: 16 MB (Revision A), memory, not prefetchable. Written FFFFFFFFh it reads FF000000h |
| 14h, 18h, 30h | MMIO and BitBLT window, GPIO, expansion ROM | Read 0, unused. 3Ch (interrupt line) is read and write |

- **The linear aperture** maps BAR0's 16 MB when PCICMD bit 1 and any of SR07 bits 7–4 are set: four 4 MB apertures, plain, bytes swapped in each word, bytes swapped in each dword, and plain again, each repeating the 2 MB of video memory. With SR17 bits 6 and 2 the memory-mapped registers take the last 256 bytes of each 2 MB. The debugger shows it as "Linear VRAM"; it moves when BAR0 is written. SeaBIOS put BAR0 at FD000000h in the tested setups, so read it. There is no aperture below 16 MB and no memory hole with this card.
- **Beyond the GD5428 (`pc_video`):** video memory reads cost 16 bus clocks and writes 5 (the VL-Bus card's figures). SR0F reads 18h (2 MB), SR17 00h. VCLK0–3 (SR0B–SR0E, SR1B–SR1E) reset to 66h/3Bh, 5Bh/2Fh, 45h/30h and 7Eh/33h. CR17 bit 2 counts the vertical CRTC registers in line pairs. The rest is the 5428's: unlock, banking, hidden DAC, formats. BitBLT, the hardware cursor and the memory-mapped registers work as `pc_video` describes.
- **VBE:** the VGA BIOS is the Cirrus PCI build of SeaVGABIOS ("SeaVGABIOS CL-GD5446"), served as this card's PCI option ROM so SeaBIOS runs it with the card's bus, device and function, and VBE takes PhysBasePtr from BAR0. It adds 1152x864 at 8 and 16 bpp; the full list of both cards is in `pc_video`. 1024x768 at 24 bpp, 1280x1024 at 16 bpp and 24 bpp above 640x480 are not offered. A return to a VGA mode restores VCLK0 and VCLK1.

---

## 8. SeaBIOS on the PCI Board

- **A second system BIOS image,** "SeaBIOS PCI" (128 KB), for both boards, with the PCI BIOS (INT 1Ah function B1h) and a PCI IRQ routing table ($PIR). Small patches make it recognise the 430FX (PCI memory is placed as for an i440FX), the PIIX functions and these boards' $PIR, whose router it takes from the bridge it finds. The 386 and 486 models keep the AT image and the ISA VGA BIOS.
- **POST scans bus 0,** assigns the BARs, picks the primary VGA and starts the IDE function. `get_bios_log` shows the devices, the BARs (the GD5446's "bar 0, addr fd000000, size 01000000", 16 MB), "Using 00:08.0 for primary VGA", the PIIX init, both ATA channels at 00:07.1 and the $PIR copy.
- **$PIR:** the router is the PIIX or PIIX3 (00:07.0). Devices 8–11 are slots 1–4, and device d's INTA# goes to PIRQ (d − 1) mod 4, so the GD5446's is PIRQD, though it never fires.

---

## 9. Driving it from MCP

| Tool | What it shows here |
|---|---|
| `get_system_status` | `machine`: `model`, `key`, `cpu` (`Pentium`, `Pentium MMX` or `Pentium II`), `cpu_clock_hz`, `ram_kb`, `fpu` (`Integrated`), `video` (`card`, `id` `gd5446`, `vram_kb` 2048), `settings`, `warnings` (the video fallbacks). `board`: `cpu_resets`, `last_reset_cause`, `post_code`. `bios`: `system_bios` ("SeaBIOS PCI ..."), `vga_bios` |
| `get_i386_status`, `write_i386_register` | On a Pentium: `cr4` (hex), `tsc` (16 hex digits, high dword first), `msrs` (an object keyed by index, `"10"`, with 16-digit values for the implemented ones); `test_registers` is null. The MM registers are the last 16 digits of `raw` in the `fpu` stack entries, MMn in the entry whose `register` is n. `CR4` can be written, masked to its writable bits |
| `get_video_output_status`, `get_vga_registers` | The `cirrus` objects: `unlocked`, `extended_mode`, `format`, `aperture_base` (BAR0 once PCICMD and SR07 enable it, else null), `bank_0`, `bank_1`, `pitch_bytes`, `vclk_hz`; `sequencer` (SR00–SR1F), `graphics`, `crtc`, `hidden_dac` |
| `get_bios_log`, `get_frame_buffer` | The POST log of §8 (`text`; `max_bytes` takes the tail). Buffer `linear` decodes the 2 MB with `format`, `pitch`, `start` |
| `get_voodoo_status` | The 3dfx Voodoo Graphics or Voodoo2: its `model`, its PCI base address and command, and its registers. With Voodoo2 SLI, `second_board` describes the card in slot 10 |
| `list_memory_areas`, `read_memory` | "I/O PORTS" (side-effect free), "Linear VRAM" at BAR0, "Shadow ROMs", "Shadow BIOS", "Upper Memory" |

No tool decodes PCI configuration space (the System Control window of the desktop does). Drive the ports instead:

1. `write_io_port` `port` `CF8`, `value` `80004010`, `size` 32: an OUT as the CPU does it, selecting bus 0, device 8, function 0, register 10h (80000000h + device × 800h + function × 100h + register).
2. `read_memory` `area` `I/O PORTS`, `offset` `CFC`, `size` 4: BAR0 as bytes, lowest first. The area shows CFCh–CFFh, CF9h, 4D0h and 4D1h, but not CF8h itself.
3. To write a register, `write_io_port` to `CFC` (`size` 8, 16 or 32) after the CF8h write. To size a BAR, write FFFFFFFFh, read it back and restore the old value. `write_io_port` also reaches CF9h: 04h resets the CPU.

**Trace filters** (`set_trace_log`):

- `io.reads`, `io.writes`: every port access with size and value, so 32-bit CF8h and CFCh accesses show whole. A `breakpoints` `set` with `space` `io` on CF8h–CFFh, 4D0h, 4D1h or CF9h stops on them.
- `system.reset`: CPU resets (CF9h, port 92h, triple fault) with the cause. `system.control`: system control port writes, including the shadow lock at 404h–407h. `system.post`: POST codes.
- `cpu.exceptions`: the #GP of a bad MSR index, of reserved CR4 bits and of RDTSC under TSD, and the #UD of MOV TRn and of a Pentium opcode on a 386 or 486.
- `system.pci`: PCI configuration accesses. `cpu.msrs`: RDMSR and WRMSR with the index and value.
- `video.crtc`, `video.output`: the VGA and Cirrus register writes, SR07 included.
- `video.blt`: each BitBLT start, with its size, source, destination, mode, ROP and GR33.
