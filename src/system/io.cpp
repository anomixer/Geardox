/*
 * Geardox - MS-DOS PC/AT Emulator
 * Copyright (C) 2026  Ignacio Sanchez

 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * any later version.

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see http://www.gnu.org/licenses/
 *
 */

#include "io.h"
#include "debug_console.h"
#include "dev_port.h"
#include "dma.h"
#include "firmware_config.h"
#include "../audio/audio.h"
#include "../drive/fdc.h"
#include "mc146818.h"
#include "../input/i8042.h"
#include "memory.h"
#include "pic.h"
#include "pit.h"
#include "parallel_port.h"
#include "pci_bus.h"
#include "piix.h"
#include "scheduler.h"
#include "serial_ports.h"
#include "system_control.h"
#include "../input/game_port.h"
#include "../network/ne2000.h"
#include "../video/video.h"

IO::IO()
{
    InitPointer(m_scheduler);
    InitPointer(m_audio);
    InitPointer(m_pic);
    InitPointer(m_pit);
    InitPointer(m_video);
    InitPointer(m_memory);
    InitPointer(m_fdc);
    InitPointer(m_ide);
    InitPointer(m_system_control);
    InitPointer(m_rtc);
    InitPointer(m_firmware_config);
    InitPointer(m_debug_console);
    InitPointer(m_i8042);
    InitPointer(m_dma);
    InitPointer(m_serial_ports);
    InitPointer(m_parallel_port);
    InitPointer(m_game_port);
    InitPointer(m_pci_bus);
    InitPointer(m_piix);
    InitPointer(m_dev_port);
    InitPointer(m_ne2000);
    memset(m_decoded_ports, 0xFF, sizeof(m_decoded_ports));
}

IO::~IO()
{
}

void IO::Init(Scheduler* scheduler, Audio* audio, PIC* pic, PIT* pit, Video* video, Memory* memory, FDC* fdc,
    IdeController* ide, SystemControl* system_control, MC146818* rtc, FirmwareConfig* firmware_config,
    DebugConsole* debug_console, I8042* i8042, DMA* dma, SerialPorts* serial_ports, ParallelPort* parallel_port,
    GamePort* game_port, PciBus* pci_bus, Piix* piix, DevPort* dev_port, NE2000* ne2000)
{
    m_scheduler = scheduler;
    m_audio = audio;
    m_pic = pic;
    m_pit = pit;
    m_video = video;
    m_memory = memory;
    m_fdc = fdc;
    m_ide = ide;
    m_system_control = system_control;
    m_rtc = rtc;
    m_firmware_config = firmware_config;
    m_debug_console = debug_console;
    m_i8042 = i8042;
    m_dma = dma;
    m_serial_ports = serial_ports;
    m_parallel_port = parallel_port;
    m_game_port = game_port;
    m_pci_bus = pci_bus;
    m_piix = piix;
    m_dev_port = dev_port;
    m_ne2000 = ne2000;
    Reset();
}

void IO::Reset()
{
}

INLINE bool IO::EventsChanged(u64 next_event, bool interrupt) const
{
    return (m_scheduler->GetNextEventClocks() != next_event) || (m_pic->IsInterruptPending() != interrupt);
}

u8 IO::Read8(u16 port, GDOX_Bus_Access_Context& context)
{
    u64 next_event = m_scheduler->GetNextEventClocks();
    bool interrupt = m_pic->IsInterruptPending();
    u8 value = ReadPort(port, context);

    if (EventsChanged(next_event, interrupt))
        context.end_batch = true;

    return value;
}

u16 IO::ReadIDEData(u16 port, GDOX_Bus_Access_Context& context)
{
    u64 next_event = m_scheduler->GetNextEventClocks();
    bool interrupt = m_pic->IsInterruptPending();
    u16 value = m_ide->ReadData(port, context.clocks);

    if (EventsChanged(next_event, interrupt))
        context.end_batch = true;

    return value;
}

void IO::WriteIDEData(u16 port, u16 value, GDOX_Bus_Access_Context& context)
{
    u64 next_event = m_scheduler->GetNextEventClocks();
    bool interrupt = m_pic->IsInterruptPending();
    m_ide->WriteData(port, value, context.clocks);

    if (EventsChanged(next_event, interrupt))
        context.end_batch = true;
}

u16 IO::ReadNetworkData(GDOX_Bus_Access_Context& context)
{
    bool interrupt = m_pic->IsInterruptPending();
    u16 value = m_ne2000->ReadData16(context.clocks);

    if (m_pic->IsInterruptPending() != interrupt)
        context.end_batch = true;

    return value;
}

void IO::WriteNetworkData(u16 value, GDOX_Bus_Access_Context& context)
{
    bool interrupt = m_pic->IsInterruptPending();
    m_ne2000->WriteData16(value, context.clocks);

    if (m_pic->IsInterruptPending() != interrupt)
        context.end_batch = true;
}

u16 IO::ReadWavetable(u16 port, GDOX_Bus_Access_Context& context)
{
    u64 next_event = m_scheduler->GetNextEventClocks();
    bool interrupt = m_pic->IsInterruptPending();
    u32 wait_clocks = 0;
    u16 value = m_audio->ReadWavetable(port, context.clocks, wait_clocks);
    AddWait(wait_clocks, context);

    if (EventsChanged(next_event, interrupt))
        context.end_batch = true;

    return value;
}

void IO::WriteWavetable(u16 port, u16 value, GDOX_Bus_Access_Context& context)
{
    u64 next_event = m_scheduler->GetNextEventClocks();
    bool interrupt = m_pic->IsInterruptPending();
    u32 wait_clocks = 0;
    m_audio->WriteWavetable(port, value, context.clocks, wait_clocks);
    AddWait(wait_clocks, context);

    if (EventsChanged(next_event, interrupt))
        context.end_batch = true;
}

void IO::AddWait(u32 clocks, GDOX_Bus_Access_Context& context)
{
    if (clocks == 0)
        return;

    context.wait_cycles += m_scheduler->GetSliceCycles(clocks);
    context.end_batch = true;
}

u8 IO::ReadParallelPort(u16 port, u64 clocks) const
{
    u8 value = m_parallel_port->Read(port);

    if (!m_audio->HasDSS() || (port != k_parallel_port_bases[0] + 1))
        return value;

    bool ack = ((m_parallel_port->GetState()->ports[0].control & k_parallel_port_init) != 0) && m_audio->IsDSSBusy(clocks);
    return ack ? value : (u8)(value & ~k_parallel_port_ack);
}

void IO::WriteParallelPort(u16 port, u8 value, u64 clocks)
{
    m_parallel_port->Write(port, value);

    if (m_audio->HasDSS() && (port == k_parallel_port_bases[0] + 2))
        m_audio->WriteDSS(value, m_parallel_port->GetState()->ports[0].data, clocks);
}

// Board ports decode all 16 address lines, ISA cards only the low 10, so they repeat every 400h
u8 IO::ReadPort(u16 port, GDOX_Bus_Access_Context& context)
{
    switch (port)
    {
        case 0x0020:
            // PIC master command
        case 0x0021:
            // PIC master data
        case 0x00A0:
            // PIC slave command
        case 0x00A1:
            // PIC slave data
            return m_pic->Read(port);
        case 0x0040:
            // PIT counter 0
        case 0x0041:
            // PIT counter 1
        case 0x0042:
            // PIT counter 2
        case 0x0043:
            // PIT control
            return m_pit->Read(port, context.clocks);
        case 0x0060:
            // Keyboard controller data
        case 0x0064:
            // Keyboard controller status
            return m_i8042->Read(port, context.clocks);
        case 0x0061:
            // Speaker, refresh toggle and NMI sources
        case 0x0080:
            // POST code
        case 0x0092:
            // Fast A20 and reset
            return m_system_control->Read(port, context.clocks);
        case 0x0070:
            // CMOS index, write only
        case 0x0071:
            // CMOS data
            return m_rtc->Read(port, context.clocks);
        case 0x0402:
            // Debug console
            if (m_debug_console->Decodes(port))
                return m_debug_console->Read();
            break;
        case 0x00E9:
            // Program console
        case 0x0520:
            // Development control
        case 0x0521:
            // Development command stream
            if (m_dev_port->Decodes(port))
                return m_dev_port->Read(port);
            break;
        case 0x04D0:
        case 0x04D1:
        case 0x0CF9:
            if (m_piix->Decodes(port))
                return m_piix->ReadPort(port);
            break;
        case 0x0CFC:
        case 0x0CFD:
        case 0x0CFE:
        case 0x0CFF:
            if (m_pci_bus->Decodes(port))
                return m_pci_bus->ReadData(port);
            break;
        case 0x0404:
        case 0x0405:
        case 0x0406:
        case 0x0407:
            // Shadow register for SeaBIOS
        case 0x0408:
            // APM power off for SeaBIOS
            if (m_system_control->Decodes(port))
                return m_system_control->Read(port, context.clocks);
            break;
        case 0x0409:
            // EGA register readback for the EGA BIOS
            if (m_video->DecodesEGARegister(port))
                return m_video->PeekEGARegister();
            break;
        case 0x0511:
            // Firmware config data
            if (m_firmware_config->Decodes(port))
                return m_firmware_config->Read(port);
            break;
        default:
            if (m_video->Decodes(port & k_io_isa_mask))
                return m_video->Read(port & k_io_isa_mask, context.clocks);

            if (m_fdc->Decodes(port & k_io_isa_mask))
                return m_fdc->Read(port & k_io_isa_mask, context.clocks);

            if (m_ide->Decodes(port & k_io_isa_mask))
                return m_ide->Read(port & k_io_isa_mask, context.clocks);

            if (m_dma->Decodes(port))
            {
                m_audio->SynchronizeDMA(context.clocks);
                return m_dma->Read(port);
            }

            if (m_audio->DecodesWavetable(port))
                return (u8)ReadWavetable(port, context);

            if (m_audio->Decodes(port & k_io_isa_mask))
                return m_audio->Read(port & k_io_isa_mask, context.clocks);

            if (m_serial_ports->Decodes(port & k_io_isa_mask))
                return m_serial_ports->Read(port & k_io_isa_mask, context.clocks);

            if (m_game_port->Decodes(port & k_io_isa_mask))
                return m_game_port->Read(context.clocks);

            if (m_parallel_port->Decodes(port & k_io_isa_mask))
                return ReadParallelPort(port & k_io_isa_mask, context.clocks);

            if (m_ne2000->Decodes(port & k_io_isa_mask))
                return m_ne2000->Read(port & k_io_isa_mask, context.clocks);
            break;
    }

    Debug("Unknown IO read at %04X", port);
    return 0xFF;
}

// What a read would return, without its side effects, for the debugger
// Returns false for ports the board does not decode
bool IO::Peek(u16 port, u64 clocks, u8& value) const
{
    value = 0xFF;

    switch (port)
    {
        case 0x0020:
        case 0x0021:
        case 0x00A0:
        case 0x00A1:
            value = m_pic->Peek(port);
            return true;
        case 0x0040:
        case 0x0041:
        case 0x0042:
        case 0x0043:
            value = m_pit->Peek(port, clocks);
            return true;
        case 0x0060:
        case 0x0064:
            value = m_i8042->Peek(port);
            return true;
        case 0x0070:
        case 0x0071:
            value = m_rtc->Peek(port, clocks);
            return true;
        case 0x0402:
            value = m_debug_console->Read();
            return m_debug_console->Decodes(port);
        case 0x00E9:
        case 0x0520:
        case 0x0521:
            value = m_dev_port->Decodes(port) ? m_dev_port->Peek(port) : 0xFF;
            return m_dev_port->Decodes(port);
        case 0x04D0:
        case 0x04D1:
        case 0x0CF9:
            value = m_piix->Decodes(port) ? m_piix->ReadPort(port) : 0xFF;
            return m_piix->Decodes(port);
        case 0x0CFC:
        case 0x0CFD:
        case 0x0CFE:
        case 0x0CFF:
            value = m_pci_bus->Decodes(port) ? m_pci_bus->PeekData(port) : 0xFF;
            return m_pci_bus->Decodes(port);
        case 0x0510:
        case 0x0511:
            value = m_firmware_config->Peek(port);
            return m_firmware_config->Decodes(port);
        case 0x0409:
            value = m_video->DecodesEGARegister(port) ? m_video->PeekEGARegister() : 0xFF;
            return m_video->DecodesEGARegister(port);
        default:
            if (m_video->Decodes(port & k_io_isa_mask))
            {
                value = m_video->Peek(port & k_io_isa_mask, clocks);
                return true;
            }

            if (m_fdc->Decodes(port & k_io_isa_mask))
            {
                value = m_fdc->Peek(port & k_io_isa_mask);
                return true;
            }

            if (m_ide->Decodes(port & k_io_isa_mask))
            {
                value = m_ide->Peek(port & k_io_isa_mask);
                return true;
            }

            if (m_dma->Decodes(port))
            {
                value = m_dma->Peek(port);
                return true;
            }

            if (m_audio->DecodesWavetable(port))
            {
                value = (u8)m_audio->PeekWavetable(port);
                return true;
            }

            if (m_audio->Decodes(port & k_io_isa_mask))
            {
                value = m_audio->Peek(port & k_io_isa_mask, clocks);
                return true;
            }

            if (m_serial_ports->Decodes(port & k_io_isa_mask))
            {
                value = m_serial_ports->Peek(port & k_io_isa_mask);
                return true;
            }

            if (m_game_port->Decodes(port & k_io_isa_mask))
            {
                value = m_game_port->Peek(clocks);
                return true;
            }

            if (m_parallel_port->Decodes(port & k_io_isa_mask))
            {
                value = ReadParallelPort(port & k_io_isa_mask, clocks);
                return true;
            }

            if (m_ne2000->Decodes(port & k_io_isa_mask))
            {
                value = m_ne2000->Peek(port & k_io_isa_mask);
                return true;
            }

            if (!m_system_control->Decodes(port))
                return false;

            value = m_system_control->Peek(port, clocks);
            return true;
    }
}

// One bit per port, from what the board decodes on this model
void IO::UpdateDecodedPorts()
{
    memset(m_decoded_ports, 0, sizeof(m_decoded_ports));

    for (u32 port = 0; port < 0x10000; port++)
    {
        u8 value = 0;

        if (Peek((u16)port, 0, value))
            m_decoded_ports[port >> 3] |= (u8)(1 << (port & 7));
    }
}

const u8* IO::GetDecodedPorts() const
{
    return m_decoded_ports;
}

// Machine clock until which reads of the port repeat the last one without side effects, 0 when unknown
u64 IO::GetReadStableUntil(u16 port, int width, u64 clocks) const
{
    if (width != 8)
        return 0;

    switch (port)
    {
        case 0x0064:
            // Keyboard controller status
            return m_i8042->GetReadStableUntil(port);
        case 0x0061:
            // Refresh toggle and OUT2
        case 0x0080:
            // POST code
        case 0x0092:
            // Fast A20 and reset
            return m_system_control->GetReadStableUntil(port, clocks);
        case 0x0071:
            // CMOS data
            return m_rtc->GetReadStableUntil(port, clocks);
        case 0x0402:
            // Debug console readback
            return m_debug_console->Decodes(port) ? GDOX_NO_EVENT : 0;
        case 0x00E9:
            // Program console readback
        case 0x0520:
            // Development signature
            return m_dev_port->Decodes(port) ? GDOX_NO_EVENT : 0;
        case 0x0404:
        case 0x0405:
        case 0x0406:
        case 0x0407:
            // Shadow register for SeaBIOS
        case 0x0408:
            // APM power off for SeaBIOS
            return m_system_control->GetReadStableUntil(port, clocks);
        case 0x03BA:
            // VGA input status 1, monochrome block
        case 0x03DA:
            // VGA input status 1, color block
            return m_video->GetSyncStableUntil(clocks);
        default:
            if (m_fdc->Decodes(port & k_io_isa_mask))
                return m_fdc->GetReadStableUntil(port & k_io_isa_mask);

            if (m_ide->Decodes(port & k_io_isa_mask))
                return m_ide->GetReadStableUntil(port & k_io_isa_mask);

            if (m_audio->DecodesWavetable(port))
                return 0;

            if (m_audio->Decodes(port & k_io_isa_mask))
                return m_audio->GetReadStableUntil(port & k_io_isa_mask);

            if (m_serial_ports->Decodes(port & k_io_isa_mask))
                return m_serial_ports->GetReadStableUntil(port & k_io_isa_mask);

            if (m_game_port->Decodes(port & k_io_isa_mask))
                return m_game_port->GetReadStableUntil(clocks);

            if (m_parallel_port->Decodes(port & k_io_isa_mask))
                return m_audio->HasDSS() && ((port & k_io_isa_mask) == k_parallel_port_bases[0] + 1) ?
                    m_audio->GetDSSStableUntil(clocks) : GDOX_NO_EVENT;

            if (m_ne2000->Decodes(port & k_io_isa_mask))
                return m_ne2000->GetReadStableUntil(port & k_io_isa_mask);

            return m_dma->Decodes(port) ? m_dma->GetReadStableUntil(port) : 0;
    }
}

// A20, the fast reset and the DMA end the CPU batch after the write, a new transfer shouldn't wait for the slice
// As a read, a write ends the batch when it moved an event or the interrupt line, besides the devices that always do
void IO::Write8(u16 port, u8 value, GDOX_Bus_Access_Context& context)
{
    u32 generation = m_memory->GetMapGeneration();
    u64 next_event = m_scheduler->GetNextEventClocks();
    bool interrupt = m_pic->IsInterruptPending();

    switch (port)
    {
        case 0x0020:
            // PIC master command
        case 0x0021:
            // PIC master data
        case 0x00A0:
            // PIC slave command
        case 0x00A1:
            // PIC slave data
            m_pic->Write(port, value);
            break;
        case 0x0040:
            // PIT counter 0
        case 0x0041:
            // PIT counter 1
        case 0x0042:
            // PIT counter 2
        case 0x0043:
            // PIT control
            m_pit->Write(port, value, context.clocks);
            break;
        case 0x0060:
            // Keyboard controller data
        case 0x0064:
            // Keyboard controller command
            m_i8042->Write(port, value, context.clocks);
            context.end_batch = true;
            break;
        case 0x0070:
            // NMI mask and CMOS index
            m_rtc->Write(port, value, context.clocks);
            m_system_control->Write(port, value, context.clocks);
            break;
        case 0x0071:
            // CMOS data
            m_rtc->Write(port, value, context.clocks);
            break;
        case 0x0402:
            // Debug console
            if (m_debug_console->Decodes(port))
                m_debug_console->Write(value);
            break;
        case 0x00E9:
            // Program console
            if (m_dev_port->Decodes(port))
                m_dev_port->Write(port, value);
            break;
        case 0x0520:
            // Development hypercall
            if (m_dev_port->Decodes(port))
            {
                m_dev_port->Write(port, value);
                context.end_batch = true;
            }
            break;
        case 0x04D0:
        case 0x04D1:
        case 0x0CF9:
            if (m_piix->Decodes(port))
                m_piix->WritePort(port, value);
            break;
        case 0x0CFC:
        case 0x0CFD:
        case 0x0CFE:
        case 0x0CFF:
            if (m_pci_bus->Decodes(port))
                m_pci_bus->WriteData(port, value);
            break;
        case 0x0404:
        case 0x0405:
        case 0x0406:
        case 0x0407:
            // Shadow register for SeaBIOS
            if (m_system_control->Decodes(port))
                m_system_control->Write(port, value, context.clocks);
            break;
        case 0x0408:
            // APM power off for SeaBIOS
            if (m_system_control->Decodes(port))
                m_system_control->Write(port, value, context.clocks);

            context.end_batch = true;
            break;
        case 0x0409:
            // EGA register readback for the EGA BIOS
            if (m_video->DecodesEGARegister(port))
                m_video->SelectEGARegister(value);
            break;
        case 0x0510:
            // Firmware config selector
            m_firmware_config->Write(port, value);
            break;
        case 0x0061:
            // Speaker gate and data
        case 0x0080:
            // POST code
        case 0x0092:
            // Fast A20 and reset
        case 0x00F0:
            // FPU error clear
        case 0x00F1:
            // Coprocessor reset
            m_system_control->Write(port, value, context.clocks);
            break;
        default:
            if (m_video->Decodes(port & k_io_isa_mask))
                m_video->Write(port & k_io_isa_mask, value, context.clocks);
            else if (m_fdc->Decodes(port & k_io_isa_mask))
            {
                m_fdc->Write(port & k_io_isa_mask, value, context.clocks);
                context.end_batch = true;
            }
            else if (m_ide->Decodes(port & k_io_isa_mask))
            {
                m_ide->Write(port & k_io_isa_mask, value, context.clocks);
                context.end_batch = true;
            }
            else if (m_dma->Decodes(port))
            {
                // A change to the DSP's channel drops what it read ahead and brings its next request
                m_audio->SynchronizeDMA(context.clocks);
                m_dma->Write(port, value);
                m_audio->UpdateEvent();
                context.end_batch = true;
            }
            else if (m_audio->DecodesWavetable(port))
            {
                if ((port & 0x01) == 0)
                    WriteWavetable(port, value, context);
            }
            else if (m_audio->Decodes(port & k_io_isa_mask))
            {
                m_audio->Write(port & k_io_isa_mask, value, context.clocks);
                context.end_batch = true;
            }
            else if (m_serial_ports->Decodes(port & k_io_isa_mask))
            {
                m_serial_ports->Write(port & k_io_isa_mask, value, context.clocks);
                context.end_batch = true;
            }
            else if (m_game_port->Decodes(port & k_io_isa_mask))
                m_game_port->Write(context.clocks);
            else if (m_parallel_port->Decodes(port & k_io_isa_mask))
                WriteParallelPort(port & k_io_isa_mask, value, context.clocks);
            else if (m_ne2000->Decodes(port & k_io_isa_mask))
                m_ne2000->Write(port & k_io_isa_mask, value, context.clocks);
            else
                Debug("Unknown IO write at %04X, value=%02X", port, value);
            break;
    }

    if ((m_memory->GetMapGeneration() != generation) || m_system_control->IsCPUResetPending() ||
        m_system_control->IsNMIPending() || EventsChanged(next_event, interrupt))
        context.end_batch = true;
}
