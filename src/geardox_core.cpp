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

#include <fstream>
#include <sstream>
#include <time.h>
#include "geardox_core.h"
#include "audio/audio.h"
#include "cdrom/cdrom_audio.h"
#include "cdrom/cdrom_media.h"
#include "drive/fdc.h"
#include "drive/floppy_image.h"
#include "drive/folder_disk.h"
#include "drive/hard_disk_image.h"
#include "drive/ide_controller.h"
#include "media/firmware.h"
#include "media/media_file.h"
#include "input/input.h"
#include "input/gamepad_keys.h"
#include "input/key_map.h"
#include "input/host_keys.h"
#include "input/i8042.h"
#include "input/keyboard.h"
#include "input/ps2_mouse.h"
#include "input/game_port.h"
#include "common/memory_stream.h"
#include "common/profiler.h"
#include "common/trace_logger.h"
#include "common/state_serializer.h"
#include "media/media.h"
#include "system/memory.h"
#include "i386/i386.h"
#include "i386/x87.h"
#include "i386/x87_host.h"
#include "system/dma.h"
#include "system/io.h"
#include "system/pic.h"
#include "system/pit.h"
#include "system/scheduler.h"
#include "system/system_control.h"
#include "system/pci_bus.h"
#include "system/i82437fx.h"
#include "system/piix.h"
#include "system/mc146818.h"
#include "system/firmware_config.h"
#include "system/debug_console.h"
#include "system/dev_port.h"
#include "system/serial_ports.h"
#include "system/parallel_port.h"
#include "network/ne2000.h"
#include "network/network_port.h"
#include "network/serial_link.h"
#include "system/machine_profiles.h"
#include "video/video.h"
#include "video/voodoo.h"
#include "osd/key_mapper.h"
#include "osd/virtual_keyboard.h"
#include "common/random_utils.h"

static bool add_difference(std::string* list, bool differs, const char* name)
{
    if (!differs || !IsValidPointer(list))
        return differs;

    if (!list->empty())
        *list += ", ";

    *list += name;
    return true;
}

static bool machine_hardware_differs(const GDOX_Machine_Config& a, const GDOX_Machine_Config& b, std::string* list = NULL)
{
    bool differs = false;
    differs |= add_difference(list, a.model != b.model, "model");
    differs |= add_difference(list, a.cpu != b.cpu, "CPU");
    differs |= add_difference(list, a.ram_size != b.ram_size, "RAM");
    differs |= add_difference(list, a.floppy_drives != b.floppy_drives, "floppy drives");

    for (int i = 0; i < MIN(a.floppy_drives, b.floppy_drives); i++)
        differs |= add_difference(list, a.floppy_type[i] != b.floppy_type[i], i == 0 ? "floppy drive A" : "floppy drive B");

    differs |= add_difference(list, a.ide != b.ide, "IDE");
    differs |= add_difference(list, a.fpu != b.fpu, "FPU");
    differs |= add_difference(list, a.sound_card != b.sound_card || a.sound_irq != b.sound_irq ||
        a.sound_dma != b.sound_dma, "sound card");
    differs |= add_difference(list, a.mpu != b.mpu, "MPU-401");
    differs |= add_difference(list, a.gus != b.gus, "Gravis UltraSound");
    differs |= add_difference(list, a.dss != b.dss, "Disney Sound Source");
    differs |= add_difference(list, a.mouse != b.mouse, "mouse");
    differs |= add_difference(list, a.cdrom != b.cdrom || a.cdrom_speed != b.cdrom_speed, "CD-ROM drive");
    differs |= add_difference(list, a.drive_timing != b.drive_timing, "drive timing");
    differs |= add_difference(list, a.video_card != b.video_card, "video card");
    differs |= add_difference(list, a.voodoo != b.voodoo, "3dfx Voodoo");
    differs |= add_difference(list, a.prefetch != b.prefetch, "prefetch queue");
    differs |= add_difference(list, a.network_card != b.network_card || a.network_base != b.network_base ||
        a.network_irq != b.network_irq, "network card");
    differs |= add_difference(list, a.com_link[0] != b.com_link[0] || a.com_link[1] != b.com_link[1], "serial links");
    return differs;
}

static bool discard_state(const char* data, size_t size)
{
    UNUSED(data);
    UNUSED(size);
    return true;
}

GeardoxCore::GeardoxCore()
{
    InitPointer(m_audio);
    InitPointer(m_firmware);
    InitPointer(m_input);
    InitPointer(m_key_map);
    InitPointer(m_key_mapper);
    InitPointer(m_virtual_keyboard);
    InitPointer(m_gamepad_keys);
    InitPointer(m_media);
    InitPointer(m_memory);
    InitPointer(m_i386);
    InitPointer(m_x87);
    InitPointer(m_io);
    InitPointer(m_pic);
    InitPointer(m_pit);
    InitPointer(m_dma);
    InitPointer(m_system_control);
    InitPointer(m_pci_bus);
    InitPointer(m_i82437fx);
    InitPointer(m_piix);
    InitPointer(m_i8042);
    InitPointer(m_keyboard);
    InitPointer(m_ps2_mouse);
    InitPointer(m_serial_ports);
    InitPointer(m_parallel_port);
    InitPointer(m_game_port);
    InitPointer(m_ne2000);
    InitPointer(m_network_port);
    InitPointer(m_rtc);
    InitPointer(m_firmware_config);
    InitPointer(m_debug_console);
    InitPointer(m_dev_port);
    InitPointer(m_scheduler);
    InitPointer(m_video);
    InitPointer(m_cdrom_media);
    InitPointer(m_cdrom_audio);
    InitPointer(m_fdc);
    InitPointer(m_ide);
    InitPointer(m_trace_logger);
    InitPointer(m_profiler);
    InitPointer(m_frame_buffer);

    clear_machine_settings(&m_machine_settings);
    clear_machine_settings(&m_game_settings);
    m_machine_settings.model = k_machine_default_model;
    m_game = false;
    memset(&m_card_bus_waits, 0, sizeof(m_card_bus_waits));
    memset(&m_card_bus_timing, 0, sizeof(m_card_bus_timing));
    memset(m_card_port_waits, 0, sizeof(m_card_port_waits));

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        m_hard_disk_write_protected[i] = false;
        m_hard_disk_pending[i] = false;
        InitPointer(m_folder_disks[i]);
        InitPointer(m_pending_folder_disks[i]);
        InitPointer(m_pending_images[i]);
        m_hard_disk_results[i] = new FolderDisk_Result();
    }

    m_hard_disk_state_changes = 0;
    m_state_error[0] = 0;
    m_closed_hard_disks = 0;
    m_boot_device = GDOX_BOOT_DEVICE_AUTO;
    m_ram_size_locked = false;
    m_boot_menu = false;
    m_game_target = -1;
    m_debug_console_enabled = true;
    m_debug_console_log = false;
    m_dev_console = false;
    m_dev_control = false;
    m_dev_magic_breakpoint = false;
    m_dev_stop_at_entry = false;
    m_debug_recheck = false;
    m_trace_stopped = false;
    m_trace_frame = 0xFFFFFFFF;
    m_game_timing = GDOX_MACHINE_AUTO;
    ResolveMachineConfig();
    m_machine_config = m_pending_machine_config;
    UpdateMachineReport();
    memset(m_cmos_saved, 0, sizeof(m_cmos_saved));
    m_powered = false;
    m_paused = false;
    m_host_hotkeys = false;
    m_debug_step = GDOX_DEBUG_STEP_NONE;
    m_debug_step_resume = false;
    m_debug_interrupt_deferred = false;
    ResetFrameSlice();
}

GeardoxCore::~GeardoxCore()
{
    SafeDelete(m_audio);
    SafeDelete(m_input);
    SafeDelete(m_key_mapper);
    SafeDelete(m_virtual_keyboard);
    SafeDelete(m_gamepad_keys);
    SafeDelete(m_key_map);
    SafeDelete(m_media);
    SafeDelete(m_i386);
    SafeDelete(m_x87);
    SafeDelete(m_io);
    SafeDelete(m_pic);
    SafeDelete(m_pit);
    SafeDelete(m_dma);
    SafeDelete(m_system_control);
    SafeDelete(m_i8042);
    SafeDelete(m_keyboard);
    SafeDelete(m_ps2_mouse);
    SafeDelete(m_piix);
    SafeDelete(m_i82437fx);
    SafeDelete(m_pci_bus);
    SafeDelete(m_serial_ports);
    SafeDelete(m_parallel_port);
    SafeDelete(m_game_port);
    SafeDelete(m_ne2000);
    SafeDelete(m_network_port);
    SafeDelete(m_rtc);
    SafeDelete(m_firmware_config);
    SafeDelete(m_debug_console);
    SafeDelete(m_dev_port);
    SafeDelete(m_scheduler);
    SafeDelete(m_video);
    SafeDelete(m_cdrom_audio);
    SafeDelete(m_fdc);
    for (int i = 0; IsValidPointer(m_ide) && (i < GDOX_MAX_HARD_DISKS); i++)
    {
        CloseHardDisk(i, true);
        SafeDelete(m_pending_folder_disks[i]);
        SafeDelete(m_pending_images[i]);
        SafeDelete(m_hard_disk_results[i]);
    }

    SafeDelete(m_ide);


    SafeDelete(m_trace_logger);
    SafeDelete(m_profiler);
    SafeDelete(m_memory);
    SafeDelete(m_firmware);
    SafeDelete(m_cdrom_media);
}

void GeardoxCore::Init()
{
    if (!IsValidPointer(m_cdrom_media))
        m_cdrom_media = new CdRomMedia();

    if (!IsValidPointer(m_cdrom_audio))
        m_cdrom_audio = new CdRomAudio(m_cdrom_media);

    if (!IsValidPointer(m_audio))
        m_audio = new Audio();

    if (!IsValidPointer(m_firmware))
        m_firmware = new Firmware();

    if (!IsValidPointer(m_input))
        m_input = new Input();

    if (!IsValidPointer(m_key_map))
        m_key_map = new KeyMap();

    if (!IsValidPointer(m_key_mapper))
        m_key_mapper = new KeyMapper();

    if (!IsValidPointer(m_virtual_keyboard))
        m_virtual_keyboard = new VirtualKeyboard();

    if (!IsValidPointer(m_gamepad_keys))
        m_gamepad_keys = new GamepadKeys();

    if (!IsValidPointer(m_media))
        m_media = new Media(m_cdrom_media);

    if (!IsValidPointer(m_memory))
        m_memory = new Memory();

    if (!IsValidPointer(m_i386))
        m_i386 = new I386();

    if (!IsValidPointer(m_x87))
        m_x87 = new X87();

    if (!IsValidPointer(m_io))
        m_io = new IO();

    if (!IsValidPointer(m_pic))
        m_pic = new PIC();

    if (!IsValidPointer(m_pit))
        m_pit = new PIT();

    if (!IsValidPointer(m_dma))
        m_dma = new DMA();

    if (!IsValidPointer(m_system_control))
        m_system_control = new SystemControl();

    if (!IsValidPointer(m_i8042))
        m_i8042 = new I8042();

    if (!IsValidPointer(m_keyboard))
        m_keyboard = new Keyboard();

    if (!IsValidPointer(m_ps2_mouse))
        m_ps2_mouse = new PS2Mouse();

    if (!IsValidPointer(m_serial_ports))
        m_serial_ports = new SerialPorts();

    if (!IsValidPointer(m_parallel_port))
        m_parallel_port = new ParallelPort();

    if (!IsValidPointer(m_game_port))
        m_game_port = new GamePort();

    if (!IsValidPointer(m_network_port))
        m_network_port = new NetworkPort();

    if (!IsValidPointer(m_ne2000))
        m_ne2000 = new NE2000();

    if (!IsValidPointer(m_rtc))
        m_rtc = new MC146818();

    if (!IsValidPointer(m_pci_bus))
        m_pci_bus = new PciBus();

    if (!IsValidPointer(m_i82437fx))
        m_i82437fx = new I82437fx();

    if (!IsValidPointer(m_piix))
        m_piix = new Piix();

    if (!IsValidPointer(m_firmware_config))
        m_firmware_config = new FirmwareConfig();

    if (!IsValidPointer(m_debug_console))
        m_debug_console = new DebugConsole();

    if (!IsValidPointer(m_dev_port))
        m_dev_port = new DevPort();

    if (!IsValidPointer(m_scheduler))
        m_scheduler = new Scheduler();

    if (!IsValidPointer(m_video))
        m_video = new Video();

    if (!IsValidPointer(m_fdc))
        m_fdc = new FDC();

    if (!IsValidPointer(m_ide))
        m_ide = new IdeController();

    if (!IsValidPointer(m_trace_logger))
        m_trace_logger = new TraceLogger();

    if (!IsValidPointer(m_profiler))
        m_profiler = new Profiler();

    m_firmware->Init();
    m_scheduler->Init();
    m_memory->Init();
    m_cdrom_media->Init();
    m_cdrom_audio->Init();
    m_pic->Init();
    m_dma->Init(m_memory, m_scheduler);
    m_audio->Init(m_scheduler, m_cdrom_audio, m_pic, m_pit, m_dma, m_system_control);
    m_pit->Init(m_pic, m_scheduler, m_audio);
    m_system_control->Init(m_memory, m_pic, m_pit);
    m_keyboard->Init();
    m_i8042->Init(m_pic, m_scheduler, m_system_control, m_keyboard);
    m_ps2_mouse->Init(m_input);
    m_serial_ports->Init(m_pic, m_scheduler, m_input, m_network_port);
    m_game_port->Init(m_input);
    m_ne2000->Init(m_pic, m_scheduler, m_network_port);
    m_rtc->Init(m_pic, m_scheduler);
    m_firmware_config->Init();
    m_debug_console->Init();
    m_dev_port->Init(m_i386);
    m_dev_port->SetEventCallback(this, &GeardoxCore::DevPortEventCallback);
    m_video->Init(m_pic, m_scheduler, m_memory);
    m_fdc->Init(m_pic, m_scheduler, m_dma);
    m_ide->Init(m_pic, m_scheduler, m_cdrom_media, m_cdrom_audio, m_audio);
    m_pci_bus->Init();
    m_i82437fx->Init(m_system_control);
    m_i82437fx->SetHoleCallback(this, &GeardoxCore::MemoryHoleCallback);
    m_piix->Init(m_system_control, m_ide);
    m_pci_bus->RegisterDevice(k_pci_device_host_bridge, m_i82437fx, &I82437fx::ReadCallback, &I82437fx::WriteCallback);
    m_pci_bus->RegisterDevice(k_pci_device_piix, m_piix, &Piix::ReadCallback, &Piix::WriteCallback);
    m_io->Init(m_scheduler, m_audio, m_pic, m_pit, m_video, m_memory, m_fdc, m_ide, m_system_control, m_rtc,
        m_firmware_config, m_debug_console, m_i8042, m_dma, m_serial_ports, m_parallel_port, m_game_port, m_pci_bus,
        m_piix, m_dev_port, m_ne2000);
    m_i386->Init(m_memory, m_io);
    m_video->SetStartCycles(m_i386->GetStartCyclesPointer());
    m_i386->SetFPUErrorCallback(this, &GeardoxCore::FPUErrorCallback);
    m_i386->SetDecodedPorts(m_io->GetDecodedPorts());
    m_i386->SetTimeStampSource(m_scheduler->GetCyclesPointer());
    m_input->Init();
    m_key_map->Init(&GeardoxCore::KeyMapCallback, this);
    m_key_mapper->Init(m_key_map);
    m_virtual_keyboard->Init(m_key_map);
    m_gamepad_keys->Init(m_input, &GeardoxCore::GamepadKeyCallback, this);
    m_trace_logger->Init(&m_scheduler->GetState()->clocks);
    m_trace_logger->SetPCSource(m_i386->GetCodeBasePointer(), m_i386->GetEIPPointer());
    m_profiler->Init(&m_scheduler->GetState()->clocks);
    m_i386->SetTraceLogger(m_trace_logger);
    m_i386->SetProfiler(m_profiler);
    m_pic->SetTraceLogger(m_trace_logger);
    m_pit->SetTraceLogger(m_trace_logger);
    m_dma->SetTraceLogger(m_trace_logger);
    m_system_control->SetTraceLogger(m_trace_logger);
    m_keyboard->SetTraceLogger(m_trace_logger);
    m_i8042->SetTraceLogger(m_trace_logger);
    m_rtc->SetTraceLogger(m_trace_logger);
    m_video->SetTraceLogger(m_trace_logger);
    m_audio->SetTraceLogger(m_trace_logger);
    m_fdc->SetTraceLogger(m_trace_logger);
    m_ide->SetTraceLogger(m_trace_logger);
    m_cdrom_audio->SetTraceLogger(m_trace_logger);
    m_pci_bus->SetTraceLogger(m_trace_logger);
    m_debug_console->SetTraceLogger(m_trace_logger, 0x0402);
    m_dev_port->SetTraceLogger(m_trace_logger);
    m_input->SetTraceLogger(m_trace_logger);
    m_ps2_mouse->SetTraceLogger(m_trace_logger);
    m_serial_ports->SetTraceLogger(m_trace_logger);
    m_parallel_port->SetTraceLogger(m_trace_logger);
    m_game_port->SetTraceLogger(m_trace_logger);
    m_ne2000->SetTraceLogger(m_trace_logger);
    m_media->Init();
    Reset();
}

GDOX_Run_Result GeardoxCore::RunToFrame(u8* frame_buffer, s16* sample_buffer, int* sample_count, bool render)
{
    return RunToFrameTemplate<false>(frame_buffer, sample_buffer, sample_count, NULL, render);
}

GDOX_Run_Result GeardoxCore::RunToFrame(u8* frame_buffer, s16* sample_buffer, int* sample_count, GDOX_Debug_Run* debug,
    bool render)
{
#if defined(GDOX_DISABLE_DISASSEMBLER)
    return RunToFrameTemplate<false>(frame_buffer, sample_buffer, sample_count, debug, render);
#else
    return RunToFrameTemplate<true>(frame_buffer, sample_buffer, sample_count, debug, render);
#endif
}

GDOX_Run_Result GeardoxCore::RunToFrameSlice(u8* frame_buffer, s16* sample_buffer, int* sample_count, bool render,
    u32 slice_clocks, bool* frame_ended)
{
    *frame_ended = false;

    if (sample_count != NULL)
        *sample_count = 0;

    if (!m_slice_active)
    {
        GDOX_Run_Result result = RunToFrameTemplate<false>(frame_buffer, sample_buffer, sample_count, NULL, render,
            slice_clocks);
        *frame_ended = !m_slice_active;
        return result;
    }

    if (m_paused)
        return GDOX_RUN_PAUSED;

    if (!m_powered)
    {
        ResetFrameSlice();
        *frame_ended = true;
        return GDOX_RUN_NOT_READY;
    }

    if (m_ne2000->IsEnabled())
        m_ne2000->Poll(m_scheduler->GetClocks());

    if (m_network_port->HasSerial())
        m_serial_ports->PollLinks(m_scheduler->GetClocks());

    m_slice_limit = m_scheduler->GetClocks() + slice_clocks;
    RunFrame<false>(m_slice_frame_start);
    m_slice_limit = GDOX_NO_EVENT;
    FinishSlice(sample_buffer, sample_count);
    *frame_ended = !m_slice_active;
    return GDOX_RUN_FRAME_READY;
}

void GeardoxCore::ResetFrameSlice()
{
    m_slice_active = false;
    m_slice_frame_start = 0;
    m_slice_limit = GDOX_NO_EVENT;
}

void GeardoxCore::FinishSlice(s16* sample_buffer, int* sample_count)
{
    if (m_video->IsFrameReady() || (m_scheduler->GetClocks() >= GetFrameLimit(m_slice_frame_start)) || !m_powered)
    {
        EndFrame(m_slice_frame_start, sample_buffer, sample_count);
        ResetFrameSlice();
        return;
    }

    m_audio->Synchronize(m_scheduler->GetClocks());
    m_audio->EndFrame(sample_buffer, sample_count);
}

template<bool debugger>
GDOX_Run_Result GeardoxCore::RunToFrameTemplate(u8* frame_buffer, s16* sample_buffer, int* sample_count,
    GDOX_Debug_Run* debug, bool render, u32 slice_clocks)
{
    if (m_slice_active)
        ResetFrameSlice();

    m_frame_buffer = frame_buffer;

    if (sample_count != NULL)
        *sample_count = 0;

    if (m_key_mapper->IsOpen())
    {
        if (render)
            m_key_mapper->Render(frame_buffer);

        return GDOX_RUN_FRAME_READY;
    }

    if (m_paused)
        return GDOX_RUN_PAUSED;

    if (!m_powered || !IsValidPointer(m_firmware) || !m_firmware->IsReady())
        return GDOX_RUN_NOT_READY;

    u64 frame_start = m_scheduler->GetClocks();
    m_input->BeginMouseFrame(frame_start);

    if (m_ne2000->IsEnabled())
        m_ne2000->Poll(frame_start);

    if (m_network_port->HasSerial())
        m_serial_ports->PollLinks(frame_start);

    m_i386->BeginDynarecFrame();
    m_video->BeginFrame(frame_buffer, render);

    bool debugging = debugger && IsValidPointer(debug);
    m_trace_logger->SetActive(debugging);

    if (unlikely(m_trace_logger->IsRecording()))
    {
        if (m_trace_stopped && !debug->step_debugger && !debug->step_over)
        {
            m_trace_logger->Mark(TRACE_MARK_CONTINUE, frame_start);
            m_trace_stopped = false;
        }

        if (m_video->GetState()->frame_count != m_trace_frame)
        {
            m_trace_frame = m_video->GetState()->frame_count;
            m_trace_logger->Mark(TRACE_MARK_FRAME, m_trace_frame);
        }
    }
    m_profiler->SetActive(debugging);
    m_i386->EnableDebuggerChecks(debugging);
    m_dma->SetDebugCallback(debugging && m_i386->HasDebuggerMemoryChecks() ? &GeardoxCore::DMADebugCallback : NULL, m_i386);

    if (debugging)
    {
        RunDebuggerFrame(frame_start, debug);

        if (m_video->IsFrameReady())
        {
            m_profiler->CountFrame();
            m_i386->UpdateVBlankWatch();
        }
    }
    else if (slice_clocks != 0)
    {
        m_slice_active = true;
        m_slice_frame_start = frame_start;
        m_slice_limit = frame_start + slice_clocks;
        RunFrame<false>(frame_start);
        m_slice_limit = GDOX_NO_EVENT;
        FinishSlice(sample_buffer, sample_count);
        return GDOX_RUN_FRAME_READY;
    }
    else
        RunFrame<false>(frame_start);

    EndFrame(frame_start, sample_buffer, sample_count);

    return GDOX_RUN_FRAME_READY;
}

template<bool debugger>
bool GeardoxCore::RunFrame(u64 frame_start)
{
    if (unlikely(m_debug_interrupt_deferred))
    {
        m_debug_interrupt_deferred = false;
        GDOX_Bus_Access_Context context = BeginSlice();
        EnterPendingInterrupt(context);
    }

#if defined(X87_HOST_REGISTERS)
    X87_Host_Environment environment;
    bool restore = SetX87HostEnvironment(&environment);
#endif

    bool stopped = false;

    while (!stopped && !IsFrameDone(frame_start))
    {
        u32 slice = m_scheduler->GetSliceClocks(GetFrameLimit(frame_start));
        u64 end = m_scheduler->GetClocks() + slice;
        u32 dma = MIN(m_dma->GetAheadClocks(end), slice - 1);
        u32 cycles = m_scheduler->GetSliceCycles(slice - dma);
        GDOX_Bus_Access_Context context = BeginSlice();
        bool nmi = m_system_control->IsNMIPending();

        I386_Run_Result result = m_i386->RunFor(cycles, context, nmi, m_pic->IsInterruptPending());

        CompleteSlice(result, context, slice, debugger, result.cycles + context.wait_cycles >= cycles ? end : 0);

        if (debugger && unlikely(m_i386->IsDebuggerHitPending() || m_debug_recheck))
        {
            m_debug_recheck = false;
            stopped = true;
        }
    }

#if defined(X87_HOST_REGISTERS)
    if (restore)
        RestoreX87HostEnvironment(&environment);
#endif

    return stopped;
}

void GeardoxCore::RunDebuggerFrame(u64 frame_start, GDOX_Debug_Run* debug)
{
    if (BeginDebuggerFrame(debug))
        return;

    if (unlikely(m_debug_step != GDOX_DEBUG_STEP_NONE))
    {
        RunDebuggerSteps(frame_start, debug);
        return;
    }

    if (!m_i386->NeedsDebuggerSteps())
    {
        if (!RunFrame<true>(frame_start))
            return;

        if (m_i386->IsDebuggerHitPending())
        {
            AcceptDebuggerHit(debug);
            return;
        }
    }

    bool regular = debug->stop_on_breakpoint;
    bool run_to = debug->stop_on_run_to_breakpoint;

    while (!IsFrameDone(frame_start))
    {
        if (m_i386->CheckDebuggerBreakpoints(regular, run_to))
        {
            StopDebugger(debug, true);
            break;
        }

        u32 slice = m_scheduler->GetSliceClocks(GetFrameLimit(frame_start));
        GDOX_Bus_Access_Context context = BeginSlice();
        m_i386->RunInstruction(context);
        CompleteSlice(m_i386->GetStepInfo(), context, slice, regular);

        if (unlikely(m_i386->IsDebuggerHitPending()) && AcceptDebuggerHit(debug))
            break;
    }
}

NO_INLINE void GeardoxCore::RunDebuggerSteps(u64 frame_start, GDOX_Debug_Run* debug)
{
    bool regular = debug->stop_on_breakpoint;
    bool run_to = debug->stop_on_run_to_breakpoint;

    while (!IsFrameDone(frame_start))
    {
        if (m_i386->CheckDebuggerBreakpoints(regular, run_to) && BreakpointStopsDebugger(debug))
            break;

        if (m_debug_step == GDOX_DEBUG_STEP_INSTRUCTION)
        {
            if (RunDebuggerStep(frame_start, debug))
                break;

            continue;
        }

        u32 slice = m_scheduler->GetSliceClocks(GetFrameLimit(frame_start));
        GDOX_Bus_Access_Context context = BeginSlice();
        m_i386->RunInstruction(context);
        CompleteSlice(m_i386->GetStepInfo(), context, slice, regular);

        if (unlikely(m_i386->IsDebuggerHitPending()) && AcceptDebuggerHit(debug))
            break;
    }
}

NO_INLINE bool GeardoxCore::BeginDebuggerFrame(GDOX_Debug_Run* debug)
{
    debug->stopped = false;
    debug->breakpoint_hit = false;

    if (!debug->step_debugger && !debug->step_over)
        m_debug_step = GDOX_DEBUG_STEP_NONE;
    else if (debug->step_start || (m_debug_step == GDOX_DEBUG_STEP_NONE))
    {
        m_debug_step = GDOX_DEBUG_STEP_INSTRUCTION;
        m_debug_step_resume = false;
        m_i386->ClearRunToBreakpoint();
    }

    if (!m_debug_interrupt_deferred)
        return false;

    m_debug_interrupt_deferred = false;
    return RunDeferredInterrupt(debug);
}

// An IRQ handler that ran in the middle of the stepped instruction returned to it, so the step goes on
NO_INLINE bool GeardoxCore::BreakpointStopsDebugger(GDOX_Debug_Run* debug)
{
    if ((m_debug_step == GDOX_DEBUG_STEP_RETURN) && m_debug_step_resume && m_i386->RunToBreakpointHit())
    {
        m_i386->ClearBreakpointHit();
        m_debug_step = GDOX_DEBUG_STEP_INSTRUCTION;
        m_debug_step_resume = false;
        return false;
    }

    StopDebugger(debug, true);
    return true;
}

// One instruction of a step, returns true when the debugger stops
NO_INLINE bool GeardoxCore::RunDebuggerStep(u64 frame_start, GDOX_Debug_Run* debug)
{
    u16 stack_selector = 0;
    u32 stack_pointer = 0;

    if (debug->step_over)
        m_i386->GetStackPointer(stack_selector, stack_pointer);

    u32 slice = m_scheduler->GetSliceClocks(GetFrameLimit(frame_start));
    GDOX_Bus_Access_Context context = BeginSlice();
    m_i386->RunInstruction(context);

    u32 call_return_linear = 0;

    // Step Over runs a call or a software interrupt until it returns
    if (debug->step_over && m_i386->GetStepCall(call_return_linear))
    {
        m_i386->AddRunToBreakpoint(call_return_linear, stack_selector, stack_pointer);
        m_debug_step = GDOX_DEBUG_STEP_RETURN;
        m_debug_step_resume = false;
        CompleteSlice(m_i386->GetStepInfo(), context, slice, debug->stop_on_breakpoint);
        return unlikely(m_i386->IsDebuggerHitPending()) && AcceptDebuggerHit(debug);
    }

    u32 return_linear = m_i386->GetCurrentLinearPC();
    bool repeat = m_i386->IsRepeatActive();

    m_i386->GetStackPointer(stack_selector, stack_pointer);

    bool interrupted = CompleteSlice(m_i386->GetStepInfo(), context, slice, debug->stop_on_breakpoint);

    if (unlikely(m_i386->IsDebuggerHitPending()) && AcceptDebuggerHit(debug))
        return true;

    if (interrupted)
    {
        if (!StepInterrupt(debug, return_linear, stack_selector, stack_pointer, repeat))
            return false;
    }
    else if (m_i386->IsRepeatActive() || m_i386->Halted())
        return false;

    StopDebugger(debug, false);
    return true;
}

bool GeardoxCore::RunDeferredInterrupt(GDOX_Debug_Run* debug)
{
    u32 return_linear = m_i386->GetCurrentLinearPC();
    u16 stack_selector = 0;
    u32 stack_pointer = 0;

    m_i386->GetStackPointer(stack_selector, stack_pointer);

    GDOX_Bus_Access_Context context = BeginSlice();

    if (!EnterPendingInterrupt(context))
        return false;

    if (unlikely(m_i386->IsDebuggerHitPending()) && AcceptDebuggerHit(debug))
        return true;

    if ((m_debug_step == GDOX_DEBUG_STEP_INSTRUCTION) && StepInterrupt(debug, return_linear, stack_selector, stack_pointer, true))
    {
        StopDebugger(debug, false);
        return true;
    }

    return false;
}

bool GeardoxCore::StepInterrupt(GDOX_Debug_Run* debug, u32 return_linear, u16 stack_selector, u32 stack_pointer, bool resume)
{
    if (!debug->step_over && !debug->skip_interrupts_on_step)
        return true;

    m_i386->AddRunToBreakpoint(return_linear, stack_selector, stack_pointer);
    m_debug_step = GDOX_DEBUG_STEP_RETURN;
    m_debug_step_resume = resume;
    return false;
}

NO_INLINE bool GeardoxCore::AcceptDebuggerHit(GDOX_Debug_Run* debug)
{
    if (!debug->stop_on_breakpoint)
    {
        m_i386->DiscardDebuggerHit();
        return false;
    }

    if (!m_i386->AcceptDebuggerHit())
        return false;

    m_debug_interrupt_deferred = true;
    StopDebugger(debug, true);
    return true;
}

void GeardoxCore::StopDebugger(GDOX_Debug_Run* debug, bool breakpoint)
{
    if (breakpoint || (!debug->step_debugger && !debug->step_over))
    {
        m_trace_logger->Mark(TRACE_MARK_STOP, m_scheduler->GetClocks(), 0, breakpoint ? 1 : 0);
        m_trace_stopped = true;
    }

    debug->stopped = true;
    debug->breakpoint_hit = breakpoint;
    m_debug_step = GDOX_DEBUG_STEP_NONE;
    m_i386->ClearRunToBreakpoint();
}

void GeardoxCore::EndFrame(u64 frame_start, s16* sample_buffer, int* sample_count)
{
    m_video->EndFrame();

    // Debugger memory views refresh once per executed frame or debugger step
    if (m_scheduler->GetClocks() != frame_start)
        m_memory->InvalidateDebugSnapshot();

    m_audio->Synchronize(m_scheduler->GetClocks());
    m_audio->EndFrame(sample_buffer, sample_count);
}

INLINE bool GeardoxCore::IsFrameDone(u64 frame_start) const
{
    return m_video->IsFrameReady() || (m_scheduler->GetClocks() >= GetFrameLimit(frame_start)) || !m_powered;
}

INLINE u64 GeardoxCore::GetFrameLimit(u64 frame_start) const
{
    u64 limit = frame_start + (m_video->IsRunning() ? GDOX_MACHINE_CLOCKS_PER_FRAME * 4 : GDOX_MACHINE_CLOCKS_PER_FRAME);
    return MIN(limit, m_slice_limit);
}

INLINE GDOX_Bus_Access_Context GeardoxCore::BeginSlice()
{
    GDOX_Bus_Access_Context context = {};
    context.origin = GDOX_BUS_ORIGIN_CPU;
    context.clocks = m_scheduler->GetClocks();
    context.synchronize = &GeardoxCore::SynchronizeIOCallback;
    context.synchronize_memory = &GeardoxCore::SynchronizeMemoryCallback;
    context.poll_port = &GeardoxCore::PollPortCallback;
    context.trace_clocks = &GeardoxCore::TraceClocksCallback;
    context.synchronize_context = this;
    m_video->BeginSlice();
    return context;
}

void GeardoxCore::DMADebugCallback(void* cpu, u32 address, u32 size, bool write)
{
    ((I386*)cpu)->RecordDebuggerDMA(address, size, write);
}

void GeardoxCore::FPUErrorCallback(void* core)
{
    ((GeardoxCore*)core)->m_system_control->SetFPUError();
}

void GeardoxCore::MemoryHoleCallback(void* core, bool hole)
{
    ((GeardoxCore*)core)->m_memory->SetRegionOverlay(GDOX_DEBUG_REGION_LINEAR_VRAM, hole);
}

// A port access moves machine time up to the start of its instruction and then to the access, running the events
// due on the way. Events due by the start stop the instruction, so the CPU samples INTR before it
template <bool bus_time>
INLINE GDOX_Synchronize_Result GeardoxCore::SynchronizeIO(GDOX_Bus_Access_Context& context, u32 start_cycles,
    u32 access_cycles)
{
    GDOX_Synchronize_Result result = GDOX_SYNC_NO_EVENTS;
    m_scheduler->AddCycles(start_cycles - context.synchronized_cycles);
    context.synchronized_cycles = start_cycles;

    if (bus_time)
        AddDMABusTime(m_scheduler->GetClocks());

    if (m_scheduler->IsEventDue())
        result = GDOX_SYNC_EVENTS_AT_START;
    else
    {
        m_scheduler->AddCycles(access_cycles - start_cycles);
        context.synchronized_cycles = access_cycles;

        if (m_scheduler->IsEventDue())
            result = GDOX_SYNC_EVENTS_AT_ACCESS;
    }

    if (result != GDOX_SYNC_NO_EVENTS)
        DispatchEvents();

    context.clocks = m_scheduler->GetClocks();
    return result;
}

GDOX_Synchronize_Result GeardoxCore::SynchronizeIOCallback(void* core, GDOX_Bus_Access_Context& context, u32 start_cycles, u32 access_cycles)
{
    GeardoxCore* geardox = (GeardoxCore*)core;

    if (unlikely(geardox->m_dma->IsAheadPending()))
        return geardox->SynchronizeIOBusTime(context, start_cycles, access_cycles);

    return geardox->SynchronizeIO<false>(context, start_cycles, access_cycles);
}

NO_INLINE GDOX_Synchronize_Result GeardoxCore::SynchronizeIOBusTime(GDOX_Bus_Access_Context& context, u32 start_cycles,
    u32 access_cycles)
{
    return SynchronizeIO<true>(context, start_cycles, access_cycles);
}

// A memory access that a device must see in time moves machine time up to the start of its instruction
// Events due by then run before the access, and their IRQs wait for the end of the instruction
void GeardoxCore::SynchronizeMemoryCallback(void* core, GDOX_Bus_Access_Context& context)
{
    GeardoxCore* geardox = (GeardoxCore*)core;
    Scheduler* scheduler = geardox->m_scheduler;
    u32 start_cycles = geardox->m_i386->GetStartCycles();

    if (start_cycles <= context.synchronized_cycles)
        return;

    scheduler->AddCycles(start_cycles - context.synchronized_cycles);
    context.synchronized_cycles = start_cycles;

    if (scheduler->IsEventDue())
    {
        context.end_batch = true;
        geardox->DispatchEvents();
    }

    context.clocks = scheduler->GetClocks();
}

// CPU cycles from the read just synchronized while the port reads the same, without side effects or due events
u32 GeardoxCore::PollPortCallback(void* core, u16 port, int width)
{
    GeardoxCore* geardox = (GeardoxCore*)core;
    Scheduler* scheduler = geardox->m_scheduler;

    if (geardox->m_dma->IsAheadPending())
        return 0;

    u64 stable = geardox->m_io->GetReadStableUntil(port, width, scheduler->GetClocks());

    return scheduler->GetCyclesBefore(MIN(stable, scheduler->GetNextEventClocks()));
}

u64 GeardoxCore::TraceClocksCallback(void* core, u32 cycles)
{
    return ((GeardoxCore*)core)->m_scheduler->GetClocksAfter(cycles);
}

// A halted CPU idles through the slice
// Events due by the end of the slice run before the CPU samples INTR at its boundary
// The debugger holds the IRQ back when the slice hit a breakpoint, so it stops right after the instruction
// Returns whether an IRQ was entered
INLINE bool GeardoxCore::CompleteSlice(const I386_Run_Result& result, GDOX_Bus_Access_Context& context, u32 slice,
    bool hold_on_hit, u64 dma_until)
{
    bool idle = (result.steps == 0) && m_i386->Halted();

    if (idle)
    {
        m_scheduler->AddClocks(slice);
        m_dma->TakeAheadClocks(m_scheduler->GetClocks(), GDOX_NO_EVENT);
    }
    else
    {
        m_scheduler->AddCycles((u32)(result.cycles + context.wait_cycles - context.synchronized_cycles));
        AddDMABusTime(MAX(m_scheduler->GetClocks(), dma_until));
    }

    if (m_scheduler->IsEventDue())
        DispatchEvents();

    // The board answers a shutdown cycle by resetting the CPU
    if (unlikely(m_i386->Shutdown()))
        m_system_control->RequestCPUReset(k_system_control_reset_shutdown);

    if (unlikely(m_system_control->IsCPUResetPending()))
    {
        ResetCPU();
        return false;
    }

    if (hold_on_hit && m_i386->IsDebuggerHitPending())
        return false;

    return EnterPendingInterrupt(context);
}

INLINE void GeardoxCore::AddDMABusTime(u64 until)
{
    if (!m_dma->IsAheadDue(until))
        return;

    u64 clocks = m_scheduler->GetClocks();
    u64 next = m_scheduler->GetNextEventClocks();

    if (next <= clocks)
        return;

    u32 dma = m_dma->TakeAheadClocks(until, next - clocks);

    if (dma != 0)
        m_scheduler->AddClocks(dma);
}

INLINE bool GeardoxCore::EnterPendingInterrupt(GDOX_Bus_Access_Context& context)
{
    if (unlikely(m_system_control->IsNMIPending()) && m_i386->CanAcceptNMI())
        return EnterPendingNMI(context);

    if (!m_pic->IsInterruptPending() || !m_i386->CanAcceptMaskableInterrupt())
        return false;

    int line = 0;
    u8 vector = m_pic->AcknowledgeInterrupt(line);
    u32 interrupt_cycles = m_i386->EnterExternalInterrupt(vector, context, line);
    m_scheduler->AddCycles(interrupt_cycles);

    if (m_scheduler->IsEventDue())
        DispatchEvents();

    return true;
}

NO_INLINE bool GeardoxCore::EnterPendingNMI(GDOX_Bus_Access_Context& context)
{
    m_system_control->AcknowledgeNMI();
    m_scheduler->AddCycles(m_i386->EnterNMI(context));

    if (m_scheduler->IsEventDue())
        DispatchEvents();

    return true;
}

INLINE void GeardoxCore::DispatchEvents()
{
    m_trace_logger->SetDispatching(true);

    while (m_scheduler->IsEventDue())
    {
        u64 clocks = m_scheduler->GetClocks();

        switch (m_scheduler->PopEvent())
        {
            case SCHEDULER_EVENT_PIT:
                m_pit->HandleEvent(clocks);
                break;
            case SCHEDULER_EVENT_VIDEO:
                m_video->HandleEvent(clocks);
                break;
            case SCHEDULER_EVENT_RTC:
                m_rtc->HandleEvent(clocks);
                break;
            case SCHEDULER_EVENT_FDC:
                m_fdc->HandleEvent(clocks);
                break;
            case SCHEDULER_EVENT_IDE:
                m_ide->HandleEvent(clocks);
                break;
            case SCHEDULER_EVENT_KEYBOARD:
                m_i8042->HandleEvent(clocks);
                break;
            case SCHEDULER_EVENT_DMA:
                // The DMA owns the bus for each unit it moves, so the CPU loses that time
                m_scheduler->AddClocks(m_dma->HandleEvent(clocks));

                // A block can outlast several frames, and the frame loop only looks between slices
                if (m_video->IsFrameReady())
                {
                    m_trace_logger->SetDispatching(false);
                    return;
                }

                break;
            case SCHEDULER_EVENT_AUDIO:
                m_audio->HandleEvent(clocks);
                break;
            case SCHEDULER_EVENT_SERIAL:
                m_serial_ports->HandleEvent(clocks);
                break;
            case SCHEDULER_EVENT_NET:
                m_ne2000->HandleEvent(clocks);
                break;
            default:
                break;
        }
    }

    m_trace_logger->SetDispatching(false);
}

bool GeardoxCore::PowerOn()
{
    ResolveMachineConfig();
    ChooseNetworkAddress();
    Reset();
    m_powered = true;
    return true;
}

void GeardoxCore::PowerOff()
{
    if (IsValidPointer(m_virtual_keyboard))
        m_virtual_keyboard->Close();

    m_powered = false;
    ResetFrameSlice();
    FlushHardDisks();

    if (IsValidPointer(m_i386))
        m_i386->ResetDisassembler();
}

void GeardoxCore::SetMachineSettings(const GDOX_Machine_Settings& settings)
{
    m_machine_settings = settings;
    ResolveMachineConfig();
    UpdateMachineReport();
}

void GeardoxCore::SetGameSettings(const GDOX_Machine_Settings& settings, const char* name)
{
    m_game_settings = settings;
    m_game_name = IsValidPointer(name) ? name : "";
    m_game = true;
    ResolveMachineConfig();
    UpdateMachineReport();
}

void GeardoxCore::ClearGameSettings()
{
    clear_machine_settings(&m_game_settings);
    m_game_name.clear();
    m_game = false;
    ResolveMachineConfig();
    UpdateMachineReport();
}

void GeardoxCore::UpdateMachineReport()
{
    if (IsMachineConfigPending())
        return;

    m_machine_report = m_pending_machine_report;
    m_machine_title = m_game_name;
    m_machine_report.title = m_game ? m_machine_title.c_str() : NULL;
}

bool GeardoxCore::IsMachineConfigPending()
{
    return m_pending_machine_config.cpu_clock_rate != m_machine_config.cpu_clock_rate ||
        machine_hardware_differs(m_machine_config, m_pending_machine_config);
}

// The Turbo button: off holds the CPU two thirds of the time, as OPTi's 386 and 486 chipsets do (82C391 p11, 82C491
// p12), modelled as a third of its clock. It acts at once, no reset
void GeardoxCore::SetTurbo(bool turbo)
{
    m_machine_settings.speed_mode = turbo ? 1 : 0;

    if (m_game_settings.speed_mode >= 0)
        m_game_settings.speed_mode = turbo ? 1 : 0;

    m_machine_config.speed_mode = turbo ? 1 : 0;
    m_pending_machine_config.speed_mode = m_machine_config.speed_mode;
    ApplyCPUSpeed();
    ApplyBusTiming();
}

bool GeardoxCore::IsTurbo() const
{
    return m_machine_config.speed_mode != 0;
}

u32 GeardoxCore::GetEffectiveCPUClockRate() const
{
    u32 rate = m_machine_config.cpu_clock_rate;
    return m_machine_config.speed_mode == 0 ? rate / 3 : rate;
}

IdeCdRom* GeardoxCore::GetCDROM()
{
    return IsValidPointer(m_ide) ? m_ide->GetCdRom() : NULL;
}

// A disc going in or out is the drive's tray, never a reset
GDOX_CMOS_File_Result GeardoxCore::LoadCMOSFile(const char* path)
{
    std::vector<u8> data;
    GDOX_CMOS_File_Result result = GDOX_CMOS_FILE_NONE;
    m_rtc->ResetCMOS();

    if (IsValidPointer(path) && (path[0] != 0) && MediaFile::ReadFile(path, 0x10000, &data))
        result = m_rtc->LoadCMOSFile(data.data(), data.size()) ? GDOX_CMOS_FILE_LOADED : GDOX_CMOS_FILE_INVALID;

    memcpy(m_cmos_saved, m_rtc->GetCMOS(), GDOX_CMOS_SIZE);
    return result;
}

GDOX_CMOS_File_Result GeardoxCore::SaveCMOSFileIfChanged(const char* path)
{
    const u8* cmos = m_rtc->GetCMOS();
    u32 size = GDOX_CMOS_SIZE - k_mc146818_ram_start;

    if (memcmp(cmos + k_mc146818_ram_start, m_cmos_saved + k_mc146818_ram_start, size) == 0)
        return GDOX_CMOS_FILE_UNCHANGED;

    u8 data[GDOX_CMOS_FILE_SIZE];
    m_rtc->SaveCMOSFile(data);

    if (!MediaFile::WriteFileAtomic(path, data, GDOX_CMOS_FILE_SIZE))
        return GDOX_CMOS_FILE_FAILED;

    memcpy(m_cmos_saved, cmos, GDOX_CMOS_SIZE);
    return GDOX_CMOS_FILE_SAVED;
}

bool GeardoxCore::LoadMedia(const char* file_path, const char* label)
{
    if (!IsValidPointer(m_media))
        return false;

    if (IsValidPointer(m_ide))
        m_ide->GetCdRom()->EjectDisc(m_scheduler->GetClocks());

    bool loaded = m_media->LoadMedia(file_path, label);

    if (loaded && IsValidPointer(m_ide))
        m_ide->GetCdRom()->InsertDisc(m_scheduler->GetClocks());

    return loaded;
}

#if defined(GDOX_ENABLE_PHYSICAL_CDROM)
bool GeardoxCore::LoadPhysicalCdRom(const char* device_id)
{
    if (!IsValidPointer(m_media))
        return false;

    if (IsValidPointer(m_ide))
        m_ide->GetCdRom()->EjectDisc(m_scheduler->GetClocks());

    bool loaded = m_media->LoadPhysicalCdRom(device_id);

    if (loaded && IsValidPointer(m_ide))
        m_ide->GetCdRom()->InsertDisc(m_scheduler->GetClocks());

    return loaded;
}
#endif

void GeardoxCore::EjectMedia()
{
    if (!IsValidPointer(m_media))
        return;

    if (IsValidPointer(m_ide))
        m_ide->GetCdRom()->EjectDisc(m_scheduler->GetClocks());

    m_media->Reset();
}

void GeardoxCore::ResetMedia()
{
    ResolveFloppyTypes();
    Reset();
}

bool GeardoxCore::InsertFloppy(int drive, const u8* data, u32 size, bool write_protected, u32 base_crc, u32 data_crc, const u8* source, u32 source_size)
{
    return IsValidPointer(m_fdc) &&
        m_fdc->InsertDisk(drive, data, size, write_protected, base_crc, data_crc, source, source_size);
}

void GeardoxCore::EjectFloppy(int drive)
{
    if (IsValidPointer(m_fdc))
        m_fdc->EjectDisk(drive);
}

void GeardoxCore::SwapFloppies()
{
    if (IsValidPointer(m_fdc))
        m_fdc->SwapDisks();
}

bool GeardoxCore::ImportFloppyRaw(int drive, const u8* raw, u32 size)
{
    return IsValidPointer(m_fdc) && m_fdc->ImportDiskRaw(drive, raw, size);
}

FloppyDisk* GeardoxCore::GetFloppy(int drive)
{
    return IsValidPointer(m_fdc) ? m_fdc->GetDisk(drive) : NULL;
}

bool GeardoxCore::AttachHardDisk(int id, const char* path, bool write_protected, const char* working_path)
{
    if ((id < 0) || (id >= GDOX_MAX_HARD_DISKS) || !IsValidPointer(path) || !IsValidPointer(m_ide))
        return false;

    if (id == (int)m_pending_machine_config.cdrom - 1)
    {
        Log("Hard disk %d is the CD-ROM drive's position", id);
        return false;
    }

    if (m_powered)
    {
        HardDiskImage probe;

        if (!probe.Open(path, true))
            return false;

        const HardDiskImage* image = m_ide->GetDisk(id)->GetImage();
        SafeDelete(m_pending_folder_disks[id]);
        SafeDelete(m_pending_images[id]);
        m_hard_disk_paths[id] = path;
        m_hard_disk_working_paths[id] = IsValidPointer(working_path) ? working_path : "";
        m_hard_disk_write_protected[id] = write_protected;
        m_hard_disk_pending[id] = !image->IsOpen() || IsValidPointer(m_folder_disks[id]) ||
            (strcmp(image->GetPath(), path) != 0) || (image->IsWriteProtected() != write_protected);
    }
    else
    {
        if (!CloseHardDisk(id))
            return false;

        m_hard_disk_pending[id] = false;
        SafeDelete(m_pending_folder_disks[id]);
        SafeDelete(m_pending_images[id]);

        if (!m_ide->GetDisk(id)->Attach(path, write_protected, working_path))
            return false;

        MarkHardDisk(id);
    }

    ResolveMachineConfig();
    UpdateMachineReport();

    return true;
}

bool GeardoxCore::AttachHardDisk(int id, FolderDisk* disk)
{
    if ((id < 0) || (id >= GDOX_MAX_HARD_DISKS) || !IsValidPointer(disk) || !IsValidPointer(m_ide) ||
        (id == (int)m_pending_machine_config.cdrom - 1))
    {
        SafeDelete(disk);
        return false;
    }

    if (m_powered)
    {
        SafeDelete(m_pending_folder_disks[id]);
        SafeDelete(m_pending_images[id]);
        m_pending_folder_disks[id] = disk;
        m_hard_disk_paths[id] = disk->GetPath();
        m_hard_disk_working_paths[id].clear();
        m_hard_disk_write_protected[id] = false;
        m_hard_disk_pending[id] = true;
    }
    else
    {
        if (!CloseHardDisk(id))
        {
            SafeDelete(disk);
            return false;
        }

        m_hard_disk_pending[id] = false;
        SafeDelete(m_pending_folder_disks[id]);
        SafeDelete(m_pending_images[id]);

        if (!AttachFolderDisk(id, disk))
            return false;
    }

    ResolveMachineConfig();
    UpdateMachineReport();

    return true;
}

bool GeardoxCore::AttachHardDisk(int id, HardDiskImage* image, bool write_protected, const char* working_path)
{
    if ((id < 0) || (id >= GDOX_MAX_HARD_DISKS) || !IsValidPointer(image) || !image->IsOpen() || !IsValidPointer(m_ide) ||
        (id == (int)m_pending_machine_config.cdrom - 1))
    {
        SafeDelete(image);
        return false;
    }

    std::string path = image->GetPath();
    bool attached = false;

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        const HardDiskImage* other = m_ide->GetDisk(i)->GetImage();
        attached = attached || (other->IsOpen() && (path == other->GetPath()));
    }

    if (attached)
    {
        SafeDelete(image);
        return AttachHardDisk(id, path.c_str(), write_protected, working_path);
    }

    if (m_powered)
    {
        SafeDelete(m_pending_folder_disks[id]);
        SafeDelete(m_pending_images[id]);
        m_pending_images[id] = image;
        m_hard_disk_paths[id] = path;
        m_hard_disk_working_paths[id] = IsValidPointer(working_path) ? working_path : "";
        m_hard_disk_write_protected[id] = write_protected;
        m_hard_disk_pending[id] = true;
    }
    else
    {
        if (!CloseHardDisk(id))
        {
            SafeDelete(image);
            return false;
        }

        m_hard_disk_pending[id] = false;
        SafeDelete(m_pending_folder_disks[id]);
        SafeDelete(m_pending_images[id]);

        if (!m_ide->GetDisk(id)->Attach(image))
            return false;

        MarkHardDisk(id);
    }

    ResolveMachineConfig();
    UpdateMachineReport();

    return true;
}

FolderDisk* GeardoxCore::GetFolderDisk(int id)
{
    return (id >= 0) && (id < GDOX_MAX_HARD_DISKS) ? m_folder_disks[id] : NULL;
}

void GeardoxCore::SetHardDiskMarkFolder(const char* folder)
{
    m_hard_disk_mark_folder = IsValidPointer(folder) ? folder : "";
}

const FolderDisk_Result& GeardoxCore::GetHardDiskResult(int id) const
{
    return *m_hard_disk_results[(id >= 0) && (id < GDOX_MAX_HARD_DISKS) ? id : 0];
}

u32 GeardoxCore::TakeClosedHardDisks()
{
    u32 closed = m_closed_hard_disks;
    m_closed_hard_disks = 0;
    return closed;
}

bool GeardoxCore::AttachFolderDisk(int id, FolderDisk* disk)
{
    if (!m_ide->GetDisk(id)->Attach(disk, disk->GetPath()))
    {
        SafeDelete(disk);
        return false;
    }

    u64 session = 0;
    u64 write = 0;
    m_folder_disks[id] = disk;

    if (disk->GetEndMark(&session, &write))
        m_ide->GetDisk(id)->GetImage()->SetPrevious(session, write);

    return true;
}

bool GeardoxCore::CloseHardDisk(int id, bool force)
{
    HardDiskImage* image = m_ide->GetDisk(id)->GetImage();

    if (!image->Flush())
    {
        if (!force)
            return false;

        std::string name = format_string("Recovery-%d-%llu.hdd", id, (unsigned long long)image->GetSession());
        std::string path = path_join(m_hard_disk_mark_folder, name);

        if (!m_hard_disk_mark_folder.empty() && MediaFile::MakeDirectories(m_hard_disk_mark_folder.c_str()) &&
            !MediaFile::Exists(path.c_str()) && image->Save(path.c_str()))
            Log("Unflushed changes to %s saved in %s", image->GetPath(), path.c_str());
        else
            Error("Unable to recover unsaved changes to %s at %s", image->GetPath(), path.c_str());

        image->Discard();
    }
    else if (image->IsOpen() && IsValidPointer(m_folder_disks[id]))
    {
        m_folder_disks[id]->Close(image->GetSession(), image->GetLastWrite(), image->IsResumed(), m_hard_disk_results[id]);
        m_closed_hard_disks = SET_BIT(m_closed_hard_disks, id);
    }
    else if (image->IsOpen())
        image->SaveEndMark(m_hard_disk_mark_folder.c_str());

    if (!m_ide->GetDisk(id)->Detach())
        return false;

    SafeDelete(m_folder_disks[id]);
    return true;
}

void GeardoxCore::MarkHardDisk(int id)
{
    if (!IsValidPointer(m_folder_disks[id]))
        m_ide->GetDisk(id)->GetImage()->LoadEndMark(m_hard_disk_mark_folder.c_str());
}

bool GeardoxCore::DetachHardDisk(int id, bool force)
{
    if ((id < 0) || (id >= GDOX_MAX_HARD_DISKS) || !IsValidPointer(m_ide))
        return false;

    if (!m_powered && !CloseHardDisk(id, force))
        return false;

    SafeDelete(m_pending_folder_disks[id]);
    SafeDelete(m_pending_images[id]);

    if (m_powered)
    {
        m_hard_disk_paths[id].clear();
        m_hard_disk_pending[id] = m_ide->GetDisk(id)->IsAttached();
    }
    else
        m_hard_disk_pending[id] = false;

    ResolveMachineConfig();
    UpdateMachineReport();

    return true;
}

bool GeardoxCore::FlushHardDisks()
{
    bool ok = true;

    for (int i = 0; IsValidPointer(m_ide) && (i < GDOX_MAX_HARD_DISKS); i++)
        ok = m_ide->GetDisk(i)->GetImage()->Flush() && ok;

    return ok;
}

bool GeardoxCore::IsHardDiskPending(int id) const
{
    return (id >= 0) && (id < GDOX_MAX_HARD_DISKS) && m_hard_disk_pending[id];
}

const char* GeardoxCore::GetPendingHardDiskPath(int id) const
{
    return IsHardDiskPending(id) ? m_hard_disk_paths[id].c_str() : "";
}

bool GeardoxCore::IsPendingHardDiskWriteProtected(int id) const
{
    return IsHardDiskPending(id) && m_hard_disk_write_protected[id];
}

u32 GeardoxCore::GetHardDiskStateChanges() const
{
    return m_hard_disk_state_changes;
}

const char* GeardoxCore::GetStateError() const
{
    return m_state_error;
}

const char* GeardoxCore::GetStateMachine(GDOX_Machine_Config* config) const
{
    if (m_state_machine_differences.empty())
        return NULL;

    *config = m_state_machine;
    return m_state_machine_differences.c_str();
}

bool GeardoxCore::FailState(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(m_state_error, sizeof(m_state_error), format, args);
    va_end(args);
    Error("%s", m_state_error);
    return false;
}

void GeardoxCore::SetBootDevice(GDOX_Boot_Device device)
{
    m_boot_device = ((device >= GDOX_BOOT_DEVICE_AUTO) && (device < GDOX_BOOT_DEVICE_COUNT)) ? device : GDOX_BOOT_DEVICE_AUTO;
    ResolveMachineConfig();
    UpdateMachineReport();
}

GDOX_Boot_Device GeardoxCore::GetBootDevice() const
{
    return m_boot_device;
}

void GeardoxCore::LockRAMSize(bool locked)
{
    m_ram_size_locked = locked;
    ResolveMachineConfig();
    UpdateMachineReport();
}

// SeaBIOS shows its boot menu prompt for 2.5 seconds when asked to
void GeardoxCore::SetBootMenu(bool show)
{
    m_boot_menu = show;

    if (IsValidPointer(m_firmware_config))
        m_firmware_config->SetBootMenu(show, show ? k_boot_menu_wait_ms : 0);
}

void GeardoxCore::SetGameTarget(int target)
{
    m_game_target = target;

    if (IsValidPointer(m_firmware_config))
        m_firmware_config->SetGameTarget(target);
}

bool GeardoxCore::IsPowerOffRequested() const
{
    return IsValidPointer(m_system_control) && m_system_control->IsPowerOffRequested();
}

void GeardoxCore::AcknowledgePowerOff()
{
    if (IsValidPointer(m_system_control))
        m_system_control->AcknowledgePowerOff();
}

void GeardoxCore::SetGameTiming(int mask)
{
    m_game_timing = mask;
}

void GeardoxCore::DebugWritePort(u16 port, u32 value, int size)
{
    GDOX_Bus_Access_Context context = BeginSlice();

    if (unlikely(m_trace_logger->IsEventEnabled(TRACE_IO, TRACE_IO_WRITE)))
    {
        GDOX_Trace_Entry* entry = m_trace_logger->Begin(TRACE_IO, TRACE_IO_WRITE);
        entry->flags |= TRACE_ENTRY_DEBUGGER;
        entry->io.value = value;
        entry->io.port = port;
        entry->io.size = (u8)(size >> 3);
    }

    if (size == 8)
        m_io->Write8(port, (u8)value, context);
    else if (size == 16)
        m_io->Write16(port, (u16)value, context);
    else
        m_io->Write32(port, value, context);

    m_memory->InvalidateDebugSnapshot();
}

void GeardoxCore::SetDebugConsole(bool enabled, bool log)
{
    m_debug_console_enabled = enabled;
    m_debug_console_log = log;
    ApplyFirmwareDevices();
}

void GeardoxCore::SetDevelopment(bool console, bool control, bool magic_breakpoint)
{
#if defined(GDOX_DISABLE_DISASSEMBLER)
    console = false;
    control = false;
    magic_breakpoint = false;
#endif

    m_dev_console = console;
    m_dev_control = control;
    m_dev_magic_breakpoint = magic_breakpoint;
    ApplyFirmwareDevices();
}

void GeardoxCore::SetStopAtEntry(bool stop)
{
    m_dev_stop_at_entry = stop;
}

void GeardoxCore::SetRunCommand(const char* command)
{
    m_dev_port->SetRunCommand(command);
}

void GeardoxCore::DevPortEventCallback(void* core, u8 type)
{
    GeardoxCore* self = static_cast<GeardoxCore*>(core);
    DevPort::DevPort_State* state = self->m_dev_port->GetState();

    if ((type == DEV_PORT_EVENT_BREAK) || ((type == DEV_PORT_EVENT_BASED) && (state->load_flags & DEV_PORT_LOAD_STOP_BASED)))
        self->m_i386->RequestDebuggerBreak(I386_HIT_REQUEST_PROGRAM);
    else if ((type == DEV_PORT_EVENT_LOADED) && (self->m_dev_stop_at_entry || (state->load_flags & DEV_PORT_LOAD_STOP)))
    {
        self->m_i386->AddRunToBreakpoint(((u32)state->entry_cs << 4) + state->entry_ip);
        self->m_debug_recheck = true;
    }
}

void GeardoxCore::ApplyBootDevice()
{
    m_boot_device = GDOX_BOOT_DEVICE_AUTO;
}

HardDiskImage* GeardoxCore::GetHardDisk(int id)
{
    return (IsValidPointer(m_ide) && (id >= 0) && (id < GDOX_MAX_HARD_DISKS)) ? m_ide->GetDisk(id)->GetImage() : NULL;
}

bool GeardoxCore::HasHardDisks()
{
    for (int i = 0; IsValidPointer(m_ide) && (i < GDOX_MAX_HARD_DISKS); i++)
    {
        if (i == (int)m_pending_machine_config.cdrom - 1)
            continue;

        if (m_hard_disk_pending[i] ? !m_hard_disk_paths[i].empty() : m_ide->GetDisk(i)->IsAttached())
            return true;
    }

    return false;
}

void GeardoxCore::ApplyHardDisks()
{
    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
        ApplyHardDisk(i);
}

void GeardoxCore::ApplyHardDisk(int id)
{
    if (!IsValidPointer(m_ide) || !IsHardDiskPending(id))
        return;

    if (!CloseHardDisk(id))
    {
        Error("Hard disk %d stays attached until its changes are saved", id);
        return;
    }

    m_hard_disk_pending[id] = false;

    if (IsValidPointer(m_pending_folder_disks[id]))
    {
        FolderDisk* disk = m_pending_folder_disks[id];
        InitPointer(m_pending_folder_disks[id]);
        AttachFolderDisk(id, disk);
    }
    else if (IsValidPointer(m_pending_images[id]))
    {
        HardDiskImage* image = m_pending_images[id];
        InitPointer(m_pending_images[id]);

        if (m_ide->GetDisk(id)->Attach(image))
            MarkHardDisk(id);
    }
    else if (!m_hard_disk_paths[id].empty() && m_ide->GetDisk(id)->Attach(m_hard_disk_paths[id].c_str(),
        m_hard_disk_write_protected[id], m_hard_disk_working_paths[id].c_str()))
        MarkHardDisk(id);
}

bool GeardoxCore::KeyPressed(GDOX_Keys key)
{
    return m_i8042->KeyPressed(key);
}

void GeardoxCore::KeyReleased(GDOX_Keys key)
{
    m_i8042->KeyReleased(key);
}

void GeardoxCore::ReleaseAllKeys()
{
    m_i8042->ReleaseAllKeys();
}

void GeardoxCore::HostKeyPressed(u16 usage)
{
    bool mod = m_key_map->IsHostKeyDown(k_host_key_left_hotkey_mod) || m_key_map->IsHostKeyDown(k_host_key_right_hotkey_mod);

    if (m_host_hotkeys && mod && ((usage == k_host_key_f1) || (usage == k_host_key_f2) || (usage == k_host_key_f4)))
    {
        if (usage == k_host_key_f2)
            m_key_map->SetEnabled(!m_key_map->IsEnabled());
        else if (usage == k_host_key_f4)
            m_virtual_keyboard->Toggle(0);
        else if (m_key_mapper->IsOpen())
            m_key_mapper->Close();
        else
        {
            m_virtual_keyboard->Close();
            m_key_mapper->Open();
        }

        m_key_map->IgnoreHostKey(usage);
        m_key_map->DiscardDeferredHostKeys();
        return;
    }

    m_key_map->HostKeyPressed(usage);

    if (m_key_mapper->IsOpen())
        m_key_mapper->HostKey(usage, true);
}

void GeardoxCore::HostKeyReleased(u16 usage)
{
    m_key_map->HostKeyReleased(usage);

    if (m_key_mapper->IsOpen())
        m_key_mapper->HostKey(usage, false);
}

void GeardoxCore::ReleaseAllHostKeys()
{
    m_virtual_keyboard->ReleaseAll();
    m_key_map->ReleaseAll();
    m_gamepad_keys->ReleaseAll();
    m_key_mapper->ReleaseHostKeys();
}

void GeardoxCore::DiscardDeferredHostKeys()
{
    m_key_map->DiscardDeferredHostKeys();
}

void GeardoxCore::EnableHostHotkeys(bool enable)
{
    m_host_hotkeys = enable;
}

void GeardoxCore::KeyMapCallback(void* core, GDOX_Keys key, bool pressed)
{
    GeardoxCore* geardox = static_cast<GeardoxCore*>(core);

    if (pressed)
        geardox->KeyPressed(key);
    else
        geardox->KeyReleased(key);
}

void GeardoxCore::GamepadKeyCallback(void* core, GDOX_Keys key, bool pressed)
{
    GeardoxCore* geardox = static_cast<GeardoxCore*>(core);

    if (pressed)
        geardox->m_key_map->PadKeyPressed(key);
    else
        geardox->m_key_map->PadKeyReleased(key);
}

bool GeardoxCore::SaveState(const char* path, int index, bool screenshot)
{
    using namespace std;
    m_state_error[0] = 0;

    if (!m_powered)
        return FailState("Machine is not powered on when trying to save state");

    string full_path = GetSaveStatePath(path, index);
    string temp_path;

    if (!MediaFile::CreateTemporary(full_path, &temp_path))
        return FailState("Unable to create a temporary file for %s", full_path.c_str());

    Debug("Saving state to %s...", full_path.c_str());

    ofstream stream;
    open_ofstream_utf8(stream, temp_path.c_str(), ios::out | ios::binary);

    if (!stream.is_open())
    {
        remove_file_utf8(temp_path.c_str());
        return FailState("Failed to open save state file for writing: %s", full_path.c_str());
    }

    size_t size = 0;

    if (!SaveState(stream, size, screenshot, true))
    {
        stream.close();
        remove_file_utf8(temp_path.c_str());
        return FailState("Failed to save state to file: %s", full_path.c_str());
    }

    stream.close();

    if (!stream.good() || !MediaFile::MoveIntoPlace(temp_path.c_str(), full_path.c_str()))
    {
        remove_file_utf8(temp_path.c_str());
        return FailState("Failed to write save state file: %s", full_path.c_str());
    }

    Log("Saved state to %s", full_path.c_str());
    return true;
}

bool GeardoxCore::SaveState(u8* buffer, size_t& size, bool screenshot, bool media)
{
    using namespace std;

    Debug("Saving state to buffer [%zu bytes]...", size);

    if (!m_powered)
    {
        Error("Machine is not powered on when trying to save state");
        return false;
    }

    if (!IsValidPointer(buffer))
    {
        callback_stream stream(discard_state);

        if (!SaveState(stream, size, screenshot, media))
        {
            Error("Failed to save state to stream to calculate size");
            return false;
        }

        return true;
    }

    m_state_error[0] = 0;
    memory_stream direct_stream(reinterpret_cast<char*>(buffer), size);

    if (!SaveState(direct_stream, size, screenshot, media))
    {
        Error("Failed to save state to buffer");
        return false;
    }

    if (!direct_stream.good())
    {
        Error("Failed to save state to buffer: output buffer is too small");
        return false;
    }

    size = direct_stream.size();
    return true;
}

bool GeardoxCore::GetMaxSaveStateSize(size_t& size)
{
    return SaveState(NULL, size, false);
}

bool GeardoxCore::SaveState(std::ostream& stream, size_t& size, bool screenshot, bool media)
{
    if (!m_powered)
    {
        Error("Machine is not powered on when trying to save state");
        return false;
    }

    std::string parts[GDOX_MAX_HARD_DISKS];

    for (int i = 0; media && (i < GDOX_MAX_HARD_DISKS); i++)
    {
        FolderDisk* disk = m_folder_disks[i];
        HardDiskImage* image = m_ide->GetDisk(i)->GetImage();
        FolderDisk_Result result;
        std::string reason;

        if (!IsValidPointer(disk))
            continue;

        if (!image->Flush())
        {
            Error("Unable to write the disk of %s, the state isn't saved", disk->GetPath());
            return false;
        }

        if (disk->NeedsCheckpoint() && !disk->Checkpoint(image->GetSession(), image->GetLastWrite(), &result))
            Log("The disk of %s can't be written back now, the state carries its changes", disk->GetPath());

        if (!disk->SavePoint(image->GetSession(), image->GetLastWrite(), &parts[i], &reason))
        {
            Error("The state can't carry the disk of %s: %s", disk->GetPath(), reason.c_str());
            return false;
        }
    }

    Debug("Serializing save state...");

    StateSerializer serializer(stream);
    Serialize(serializer, m_machine_config, GDOX_SAVESTATE_VERSION);

    GDOX_SaveState_Media state_media = {};

    for (int i = 0; i < FDC_DRIVES; i++)
    {
        state_media.floppy_inserted[i] = m_fdc->GetDisk(i)->IsInserted();
        state_media.floppy_crc[i] = m_fdc->GetDisk(i)->GetBaseCRC();
    }

    state_media.cdrom_inserted = m_media->IsReady();
    if (state_media.cdrom_inserted && !m_media->GetStateCRC(&state_media.cdrom_crc))
        return FailState("Unable to identify the CD-ROM disc");

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        const HardDiskImage* image = m_ide->GetDisk(i)->GetImage();
        state_media.hard_disk_attached[i] = m_ide->GetDisk(i)->IsAttached();
        state_media.hard_disk_folder[i] = IsValidPointer(m_folder_disks[i]);
        state_media.hard_disk_blocks[i] = image->GetBlocks();
        state_media.hard_disk_session[i] = image->GetSession();
        state_media.hard_disk_write[i] = image->GetLastWrite();
    }

    SerializeMedia(serializer, state_media, GDOX_SAVESTATE_VERSION);

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        u32 part_size = (u32)parts[i].size();
        G_SERIALIZE(serializer, part_size);
        stream.write(parts[i].data(), part_size);
    }

    m_scheduler->SaveState(stream);
    m_memory->SaveState(stream, media);
    m_i386->SaveState(stream);
    m_audio->SaveState(stream);
    m_input->SaveState(stream);
    m_pic->SaveState(stream);
    m_pit->SaveState(stream);
    m_dma->SaveState(stream);
    m_system_control->SaveState(stream);
    m_rtc->SaveState(stream);
    m_firmware_config->SaveState(stream);
    m_keyboard->SaveState(stream);
    m_ps2_mouse->SaveState(stream);
    m_i8042->SaveState(stream);
    m_serial_ports->SaveState(stream);
    m_parallel_port->SaveState(stream);
    m_game_port->SaveState(stream);
    m_ne2000->SaveState(stream);
    m_video->SaveState(stream);
    m_cdrom_audio->SaveState(stream);
    m_fdc->SaveState(stream, media);
    m_ide->SaveState(stream);
    m_x87->SaveState(stream);
    m_dev_port->SaveState(stream);

    if (HasPCIBus())
    {
        m_pci_bus->SaveState(stream);
        m_i82437fx->SaveState(stream);
        m_piix->SaveState(stream);
    }

    if (stream.fail())
    {
        Error("Failed to serialize save state");
        return false;
    }

#if defined(__LIBRETRO__)
    GDOX_SaveState_Header_Libretro header;
    header.magic = GDOX_SAVESTATE_MAGIC;
    header.version = GDOX_SAVESTATE_VERSION;
    Debug("Save state header magic: 0x%08X", header.magic);
    Debug("Save state header version: %u", header.version);
#else
    GDOX_SaveState_Header header;
    memset(&header, 0, sizeof(header));
    header.magic = GDOX_SAVESTATE_MAGIC;
    header.version = GDOX_SAVESTATE_VERSION;
    header.timestamp = (s64)time(NULL);
    strncpy_fit(header.rom_name, m_media->GetFileName(), sizeof(header.rom_name));
    header.rom_crc = state_media.cdrom_crc;
    strncpy_fit(header.emu_build, GDOX_VERSION, sizeof(header.emu_build));

    Debug("Save state header magic: 0x%08X", header.magic);
    Debug("Save state header version: %u", header.version);
    Debug("Save state header timestamp: %lld", (long long)header.timestamp);
    Debug("Save state header rom name: %s", header.rom_name);
    Debug("Save state header rom crc: 0x%08X", header.rom_crc);
    Debug("Save state header emu build: %s", header.emu_build);

    if (screenshot && IsValidPointer(m_frame_buffer) && !m_key_mapper->IsOpen())
    {
        header.screenshot_width = (u16)m_video->GetFrameWidth();
        header.screenshot_height = (u16)m_video->GetFrameHeight();
        header.screenshot_size = header.screenshot_width * header.screenshot_height * 4;
        stream.write(reinterpret_cast<const char*>(m_frame_buffer), header.screenshot_size);
    }
    else
    {
        header.screenshot_size = 0;
        header.screenshot_width = 0;
        header.screenshot_height = 0;
    }

    Debug("Save state header screenshot size: %u", header.screenshot_size);
    Debug("Save state header screenshot width: %u", header.screenshot_width);
    Debug("Save state header screenshot height: %u", header.screenshot_height);
#endif

    std::streampos position = stream.tellp();

    if (position == std::streampos(-1))
    {
        Error("Failed to calculate save state size");
        return false;
    }

    size = static_cast<size_t>(position) + sizeof(header);

#if !defined(__LIBRETRO__)
    header.size = static_cast<u32>(size);
    Debug("Save state header size: %u", header.size);
#endif

    stream.write(reinterpret_cast<const char*>(&header), sizeof(header));

    if (stream.fail())
    {
        Error("Failed to write save state header");
        return false;
    }

    return true;
}

bool GeardoxCore::LoadState(const char* path, int index)
{
    using namespace std;

    bool ret = false;
    m_state_error[0] = 0;
    string full_path = GetSaveStatePath(path, index);
    Debug("Loading state from %s...", full_path.c_str());

    ifstream stream;
    open_ifstream_utf8(stream, full_path.c_str(), ios::in | ios::binary);

    if (!stream.fail())
    {
        ret = LoadState(stream);

        if (ret)
            Log("Loaded state from %s", full_path.c_str());
        else
            Error("Failed to load state from %s", full_path.c_str());
    }
    else
        FailState("Save state file doesn't exist: %s", full_path.c_str());

    stream.close();
    return ret;
}

bool GeardoxCore::LoadState(const u8* buffer, size_t size, GDOX_SaveState_Media* media, bool secondary)
{
    Debug("Loading state from buffer [%zu bytes]...", size);

    if (!m_powered)
        return FailState("Machine is not powered on when trying to load state");

    if (!IsValidPointer(buffer) || size == 0)
        return FailState("Invalid load state buffer");

    memory_input_stream direct_stream(reinterpret_cast<const char*>(buffer), size);
    return LoadState(direct_stream, media, secondary);
}

bool GeardoxCore::LoadState(std::istream& stream, GDOX_SaveState_Media* media, bool secondary)
{
    using namespace std;
    m_state_error[0] = 0;
    m_state_machine_differences.clear();

    if (!m_powered)
        return FailState("Machine is not powered on when trying to load state");

    GDOX_SaveState_Header_Libretro header = {};

    stream.seekg(0, ios::end);
    size_t size = static_cast<size_t>(stream.tellg());

#if !defined(__LIBRETRO__)
    bool is_desktop_savestate = false;
    GDOX_SaveState_Header desktop_header = {};

    if (ReadSaveStateHeader(stream, size, &desktop_header))
    {
        header.magic = desktop_header.magic;
        header.version = desktop_header.version;
        is_desktop_savestate = true;
        Debug("Loading desktop save state");
    }
#endif

    if (header.magic != GDOX_SAVESTATE_MAGIC && size >= sizeof(header))
    {
        stream.seekg(size - sizeof(header), ios::beg);
        stream.read(reinterpret_cast<char*>(&header), sizeof(header));
    }

    stream.clear();
    stream.seekg(0, ios::beg);

    Debug("Load state header magic: 0x%08X", header.magic);
    Debug("Load state header version: %u", header.version);

    if (header.magic != GDOX_SAVESTATE_MAGIC)
        return FailState("Not a save state file");

    if ((header.version < GDOX_SAVESTATE_MIN_VERSION) || (header.version > GDOX_SAVESTATE_VERSION))
        return FailState("Invalid save state version: %u", header.version);

    u32 disc_crc = 0;

    if (m_media->IsReady() && !m_media->GetStateCRC(&disc_crc))
        return FailState("Unable to identify the CD-ROM disc");

#if !defined(__LIBRETRO__)
    if (is_desktop_savestate)
    {
        Debug("Load state header size: %u", desktop_header.size);
        Debug("Load state header timestamp: %lld", (long long)desktop_header.timestamp);
        Debug("Load state header rom name: %s", desktop_header.rom_name);
        Debug("Load state header rom crc: 0x%08X", desktop_header.rom_crc);
        Debug("Load state header screenshot size: %u", desktop_header.screenshot_size);
        Debug("Load state header screenshot width: %u", desktop_header.screenshot_width);
        Debug("Load state header screenshot height: %u", desktop_header.screenshot_height);
        Debug("Load state header emu build: %s", desktop_header.emu_build);

        if (desktop_header.size != size)
            return FailState("Invalid save state size: %u", desktop_header.size);

        if (desktop_header.rom_crc != disc_crc)
            return FailState("Invalid save state media crc: 0x%08X", desktop_header.rom_crc);
    }
#endif

    Debug("Unserializing save state...");

    GDOX_Machine_Config machine_config = m_machine_config;
    StateSerializer serializer(stream);
    Serialize(serializer, machine_config, header.version);
    SanitizeMachineConfig(machine_config);

    // The CPU speed may differ, the hardware may not
    // The running machine keeps its own configuration either way
    std::string differences;

    if (machine_hardware_differs(m_machine_config, machine_config, &differences))
    {
        m_state_machine = machine_config;
        m_state_machine_differences = differences;
        return FailState("Save state is for another machine, it differs in: %s", differences.c_str());
    }

    GDOX_SaveState_Media state_media = {};
    SerializeMedia(serializer, state_media, header.version);
    std::string parts[GDOX_MAX_HARD_DISKS];

    for (int i = 0; !stream.fail() && (i < GDOX_MAX_HARD_DISKS); i++)
    {
        u32 part_size = 0;
        G_SERIALIZE(serializer, part_size);
        std::streamoff position = stream.tellg();

        if (stream.fail() || (position < 0) || ((u64)part_size > (u64)size - (u64)position))
            return FailState("Failed to unserialize save state");

        parts[i].resize(part_size);

        if (part_size > 0)
            stream.read(&parts[i][0], part_size);
    }

    if (stream.fail())
        return FailState("Failed to unserialize save state");

    state_media.valid = true;
    FolderDisk* restore[GDOX_MAX_HARD_DISKS] = {};
    bool restore_disks = false;

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        HardDiskImage* image = m_ide->GetDisk(i)->GetImage();
        bool folder = IsValidPointer(m_folder_disks[i]);

        if (state_media.hard_disk_attached[i] && image->IsOpen() && (state_media.hard_disk_folder[i] != folder))
            return FailState("Save state is for another hard disk in slot %d", i);

        if (folder && !parts[i].empty() && ((image->GetSession() != state_media.hard_disk_session[i]) ||
            (image->GetLastWrite() != state_media.hard_disk_write[i])))
        {
            restore[i] = m_folder_disks[i];
            restore_disks = true;
        }

        if ((state_media.hard_disk_attached[i] != image->IsOpen()) ||
            (image->IsOpen() && !IsValidPointer(restore[i]) && (state_media.hard_disk_blocks[i] != image->GetBlocks())))
        {
            return FailState("Save state is for another hard disk in slot %d", i);
        }
    }

    bool mount = IsValidPointer(media);

    if (mount)
        *media = state_media;

    for (int i = 0; i < FDC_DRIVES; i++)
    {
        FloppyDisk* disk = m_fdc->GetDisk(i);
        bool other_disk = state_media.floppy_inserted[i] ?
            (disk->IsInserted() ? state_media.floppy_crc[i] != disk->GetBaseCRC() : mount) :
            (mount && disk->IsInserted());

        if (other_disk)
            return FailState("Save state is for another disk in floppy drive %d", i + 1);
    }

    if ((state_media.cdrom_inserted != m_media->IsReady()) ||
        (state_media.cdrom_inserted && (state_media.cdrom_crc != disc_crc)))
        return FailState("Save state is for another CD-ROM disc");

    if (restore_disks)
    {
        std::string reason;

        for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
        {
            if (!IsValidPointer(restore[i]))
                continue;

            HardDiskImage* image = m_ide->GetDisk(i)->GetImage();

            if (!image->Flush())
                return FailState("Unable to save the changes to %s", image->GetPath());

            if (!restore[i]->FlushForRestore(image->GetSession(), image->GetLastWrite(), &reason))
                return FailState("%s", reason.c_str());
        }

        if (!FolderDisk::LoadPoints(restore, parts, &reason))
            return FailState("%s", reason.c_str());

        for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
        {
            if (!IsValidPointer(restore[i]))
                continue;

            m_ide->GetDisk(i)->Attach(restore[i], restore[i]->GetPath());
            m_ide->GetDisk(i)->GetImage()->SetPrevious(state_media.hard_disk_session[i], state_media.hard_disk_write[i]);
        }
    }

    // Turbo is the board's button: the state keeps it. The scheduler's remainder belongs to the state's clock rate
    m_machine_config.speed_mode = machine_config.speed_mode;
    m_pending_machine_config.speed_mode = machine_config.speed_mode;
    ApplyCPUSpeed();
    m_scheduler->LoadState(stream);
    m_memory->LoadState(stream, header.version);
    m_i386->LoadState(stream, header.version);
    m_audio->LoadState(stream, header.version);
    m_input->LoadState(stream);
    m_pic->LoadState(stream);
    m_pit->LoadState(stream, header.version);
    m_dma->LoadState(stream, header.version);
    m_system_control->LoadState(stream, header.version);
    m_rtc->LoadState(stream, header.version);
    m_firmware_config->LoadState(stream, header.version);
    m_keyboard->LoadState(stream, header.version);
    m_ps2_mouse->LoadState(stream, header.version);
    m_i8042->LoadState(stream, header.version);
    m_serial_ports->LoadState(stream, header.version);
    m_parallel_port->LoadState(stream, header.version);
    m_game_port->LoadState(stream, header.version);
    m_ne2000->LoadState(stream, header.version);
    m_video->LoadState(stream, header.version);
    m_cdrom_audio->LoadState(stream);
    m_fdc->LoadState(stream, header.version);
    m_ide->LoadState(stream, header.version);
    m_x87->LoadState(stream);
    m_dev_port->LoadState(stream, header.version);

    if (HasPCIBus())
    {
        m_pci_bus->LoadState(stream, header.version);
        m_i82437fx->LoadState(stream, header.version);
        m_piix->LoadState(stream, header.version);
    }

    if (stream.fail())
        return FailState("Failed to unserialize save state");

    m_hard_disk_state_changes = 0;

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        HardDiskImage* image = m_ide->GetDisk(i)->GetImage();

        if (!secondary && state_media.hard_disk_attached[i] &&
            !image->Restore(state_media.hard_disk_session[i], state_media.hard_disk_write[i]))
        {
            m_hard_disk_state_changes = SET_BIT(m_hard_disk_state_changes, i);

            if (IsValidPointer(m_folder_disks[i]))
            {
                FolderDisk_Result result;

                if (!m_folder_disks[i]->IsGuarded() && image->Flush())
                    m_folder_disks[i]->Checkpoint(image->GetSession(), image->GetLastWrite(), &result);

                m_folder_disks[i]->SetGuarded();
            }
        }
    }

    ApplyBusTiming();
    ResetFrameSlice();
    m_trace_logger->Mark(TRACE_MARK_STATE_LOAD, m_scheduler->GetClocks());
    return true;
}

bool GeardoxCore::GetSaveStateHeader(int index, const char* path, GDOX_SaveState_Header* header)
{
    using namespace std;

    if (!IsValidPointer(header))
        return false;

    string full_path = GetSaveStatePath(path, index);
    Debug("Loading state header from %s...", full_path.c_str());

    ifstream stream;
    open_ifstream_utf8(stream, full_path.c_str(), ios::in | ios::binary);

    if (stream.fail())
    {
        Debug("Save state file doesn't exist: %s", full_path.c_str());
        stream.close();
        return false;
    }

    stream.seekg(0, ios::end);
    size_t savestate_size = static_cast<size_t>(stream.tellg());
    bool valid = ReadSaveStateHeader(stream, savestate_size, header);
    stream.close();

    if (!valid)
    {
        Error("Invalid save state header in %s", full_path.c_str());
        return false;
    }

    if (header->size != savestate_size)
    {
        Error("Invalid save state size: %u", header->size);
        return false;
    }

    return true;
}

bool GeardoxCore::GetSaveStateScreenshot(int index, const char* path, GDOX_SaveState_Screenshot* screenshot)
{
    using namespace std;

    if (!IsValidPointer(screenshot) || !IsValidPointer(screenshot->data) || screenshot->size == 0)
    {
        Error("Invalid save state screenshot buffer");
        return false;
    }

    string full_path = GetSaveStatePath(path, index);
    Debug("Loading state screenshot from %s...", full_path.c_str());

    ifstream stream;
    open_ifstream_utf8(stream, full_path.c_str(), ios::in | ios::binary);

    if (stream.fail())
    {
        Error("Save state file doesn't exist: %s", full_path.c_str());
        stream.close();
        return false;
    }

    stream.seekg(0, ios::end);
    size_t savestate_size = static_cast<size_t>(stream.tellg());
    GDOX_SaveState_Header header;

    if (!ReadSaveStateHeader(stream, savestate_size, &header) || (header.size != savestate_size))
    {
        Error("Invalid save state header");
        stream.close();
        return false;
    }

    if (header.screenshot_size == 0)
    {
        Debug("No screenshot data");
        stream.close();
        return false;
    }

    if ((header.screenshot_width == 0) || (header.screenshot_height == 0) ||
        (header.screenshot_width > GDOX_MAX_FRAME_BUFFER_WIDTH) || (header.screenshot_height > GDOX_MAX_FRAME_BUFFER_HEIGHT) ||
        (header.screenshot_size != (u32)header.screenshot_width * header.screenshot_height * 4))
    {
        Error("Invalid screenshot dimensions %ux%u for %u bytes", header.screenshot_width, header.screenshot_height, header.screenshot_size);
        stream.close();
        return false;
    }

    if (screenshot->size < header.screenshot_size)
    {
        Error("Invalid screenshot buffer size %u < %u", screenshot->size, header.screenshot_size);
        stream.close();
        return false;
    }

    if (header.size < sizeof(header) + header.screenshot_size)
    {
        Error("Invalid screenshot offset");
        stream.close();
        return false;
    }

    screenshot->size = header.screenshot_size;
    screenshot->width = header.screenshot_width;
    screenshot->height = header.screenshot_height;

    stream.seekg(header.size - sizeof(header) - screenshot->size, ios::beg);
    stream.read(reinterpret_cast<char*>(screenshot->data), screenshot->size);
    bool success = !stream.fail();
    stream.close();
    return success;
}

void GeardoxCore::Serialize(StateSerializer& serializer, GDOX_Machine_Config& config, int version)
{
    G_SERIALIZE(serializer, config.model);
    G_SERIALIZE(serializer, config.cpu);
    G_SERIALIZE(serializer, config.ram_size);
    G_SERIALIZE(serializer, config.floppy_drives);
    G_SERIALIZE_ARRAY(serializer, config.floppy_type, GDOX_MAX_FLOPPY_DRIVES);
    G_SERIALIZE(serializer, config.cpu_clock_rate);
    G_SERIALIZE(serializer, config.speed_mode);
    G_SERIALIZE(serializer, config.ide);
    G_SERIALIZE(serializer, config.fpu);
    G_SERIALIZE(serializer, config.sound_card);
    G_SERIALIZE(serializer, config.sound_irq);
    G_SERIALIZE(serializer, config.sound_dma);
    G_SERIALIZE(serializer, config.mpu);
    G_SERIALIZE(serializer, config.gus);
    G_SERIALIZE(serializer, config.mouse);
    G_SERIALIZE(serializer, config.cdrom);
    G_SERIALIZE(serializer, config.cdrom_speed);
    G_SERIALIZE(serializer, config.video_card);
    G_SERIALIZE(serializer, config.drive_timing);
    G_SERIALIZE(serializer, config.voodoo);
    G_SERIALIZE(serializer, config.network_card);
    G_SERIALIZE(serializer, config.network_base);
    G_SERIALIZE(serializer, config.network_irq);
    G_SERIALIZE_ARRAY(serializer, config.com_link, 2);

    if (version >= GDOX_SAVESTATE_PREFETCH_VERSION)
        G_SERIALIZE(serializer, config.prefetch);

    if (version >= GDOX_SAVESTATE_DSS_VERSION)
        G_SERIALIZE(serializer, config.dss);
    else
        config.dss = 0;
}

void GeardoxCore::SerializeMedia(StateSerializer& serializer, GDOX_SaveState_Media& media, u32 version)
{
    UNUSED(version);

    for (int i = 0; i < FDC_DRIVES; i++)
    {
        G_SERIALIZE(serializer, media.floppy_inserted[i]);
        G_SERIALIZE(serializer, media.floppy_crc[i]);
    }

    G_SERIALIZE(serializer, media.cdrom_inserted);
    G_SERIALIZE(serializer, media.cdrom_crc);

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        G_SERIALIZE(serializer, media.hard_disk_attached[i]);
        G_SERIALIZE(serializer, media.hard_disk_folder[i]);
        G_SERIALIZE(serializer, media.hard_disk_blocks[i]);
        G_SERIALIZE(serializer, media.hard_disk_session[i]);
        G_SERIALIZE(serializer, media.hard_disk_write[i]);
    }
}

void GeardoxCore::SanitizeMachineConfig(GDOX_Machine_Config& config)
{
    bool known_model = ((int)config.model >= 0) && ((int)config.model < GDOX_MACHINE_COUNT);

    if (!known_model || !k_machine_profiles[config.model].emulated)
        config.model = k_machine_default_model;

    const GDOX_Machine_Profile& profile = k_machine_profiles[config.model];
    const u8* sizes = profile.ram_sizes_mb;
    u64 megabyte = 1024 * 1024;
    u64 ram_mb = config.ram_size == 0 ? (u64)k_machine_default_ram_mb : ((u64)config.ram_size + megabyte - 1) / megabyte;
    int size = 0;

    while ((sizes[size + 1] != 0) && (sizes[size] < ram_mb))
        size++;

    config.cpu = profile.cpu;
    config.ram_size = (u32)(sizes[size] * megabyte);
    config.floppy_drives = profile.floppy_drives;
    config.fpu = (profile.fpu == GDOX_MACHINE_FPU_INTEGRATED) || (config.fpu && (profile.fpu != GDOX_MACHINE_FPU_NONE));
    config.speed_mode = config.speed_mode == 0 ? 0 : 1;
    config.sound_card = config.sound_card < GDOX_SOUND_CARD_COUNT ? config.sound_card : (u8)GDOX_SOUND_CARD_SB16;
    config.sound_irq = config.sound_irq == k_sound_card_irqs[1] ? k_sound_card_irqs[1] : k_sound_card_irqs[0];
    config.sound_dma = config.sound_dma == k_sound_card_dmas[1] ? k_sound_card_dmas[1] : k_sound_card_dmas[0];
    config.mpu = config.mpu < GDOX_MPU_MODE_COUNT ? config.mpu : (u8)GDOX_MPU_INTELLIGENT;
    config.gus = config.gus != 0 ? 1 : 0;
    config.voodoo = config.voodoo < GDOX_VOODOO_COUNT ? config.voodoo : (u8)GDOX_VOODOO_1;
    config.voodoo = (profile.features & GDOX_MACHINE_FEATURE_PCI) != 0 ? config.voodoo : (u8)GDOX_VOODOO_NONE;
    config.dss = config.dss != 0 ? 1 : 0;
    config.prefetch = (config.prefetch != 0) && (k_machine_cpus[profile.cpu].family < 5) ? 1 : 0;
    config.mouse = config.mouse < GDOX_MOUSE_TYPE_COUNT ? config.mouse : (u8)GDOX_MOUSE_PS2;
    config.cdrom = config.cdrom < GDOX_CDROM_POSITION_COUNT ? config.cdrom : (u8)GDOX_CDROM_SECONDARY_MASTER;
    config.cdrom_speed = config.cdrom_speed < GDOX_CDROM_SPEED_COUNT ? config.cdrom_speed : (u8)GDOX_CDROM_SPEED_4X;
    config.drive_timing = config.drive_timing < GDOX_DRIVE_TIMING_COUNT ? config.drive_timing : (u8)GDOX_DRIVE_TIMING_REAL;
    config.video_card = config.video_card < GDOX_VIDEO_CARD_COUNT ? config.video_card : (u8)GDOX_VIDEO_CARD_GD5428;
    config.network_card = config.network_card < GDOX_NETWORK_CARD_COUNT ? config.network_card : (u8)GDOX_NETWORK_CARD_NONE;
    config.network_base = find_network_base(config.network_base) >= 0 ? config.network_base : k_ne2000_default_base;
    config.network_irq = find_network_irq(config.network_irq) >= 0 ? config.network_irq : k_ne2000_default_irq;

    for (int i = 0; i < 2; i++)
        config.com_link[i] = config.com_link[i] < SERIAL_LINK_KIND_COUNT ? config.com_link[i] : (u8)SERIAL_LINK_NONE;

    if (config.mouse == GDOX_MOUSE_SERIAL)
        config.com_link[0] = SERIAL_LINK_NONE;

    config.video_card = (u8)machine_video_card(config.model, config.video_card);

    if (config.cpu_clock_rate == 0)
        config.cpu_clock_rate = profile.cpu_clock_rate;
}

std::string GeardoxCore::GetSaveStatePath(const char* path, int index)
{
    using namespace std;

    if ((index < 0) && IsValidPointer(path))
        return path;

    string full_path = m_media->GetFilePath();

    if ((index >= 0) && IsValidPointer(path))
    {
        full_path = path;
        append_path_component(full_path, m_media->GetFileName());
    }

    if (path_has_extension(full_path))
        full_path = path_strip_extension(full_path) + ".state";

    return index < 0 ? full_path : full_path + int_to_string(index);
}

bool GeardoxCore::ReadSaveStateHeader(std::istream& stream, size_t size, GDOX_SaveState_Header* header)
{
    if (size < sizeof(GDOX_SaveState_Header))
        return false;

    stream.seekg(size - sizeof(GDOX_SaveState_Header), std::ios::beg);
    stream.read(reinterpret_cast<char*>(header), sizeof(GDOX_SaveState_Header));
    header->rom_name[sizeof(header->rom_name) - 1] = 0;
    header->emu_build[sizeof(header->emu_build) - 1] = 0;
    return !stream.fail() && (header->magic == GDOX_SAVESTATE_MAGIC);
}

void GeardoxCore::GetRuntimeInfo(GDOX_Runtime_Info& runtime_info)
{
    runtime_info.screen_width = IsValidPointer(m_video) ? m_video->GetFrameWidth() : GDOX_FRAME_BUFFER_WIDTH;
    runtime_info.screen_height = IsValidPointer(m_video) ? m_video->GetFrameHeight() : GDOX_FRAME_BUFFER_HEIGHT;
    runtime_info.display_width = IsValidPointer(m_video) ? m_video->GetDisplayWidth() : GDOX_FRAME_BUFFER_WIDTH;
    runtime_info.display_height = IsValidPointer(m_video) ? m_video->GetDisplayHeight() : GDOX_FRAME_BUFFER_HEIGHT;
    runtime_info.frame_time = (float)((GDOX_MACHINE_CLOCKS_PER_FRAME * 1000.0) / GDOX_MACHINE_CLOCK_RATE);

    // A running CRTC paces frames at its VSYNC rate
    if (IsValidPointer(m_video) && m_video->IsRunning())
        runtime_info.frame_time = m_video->GetFrameTime();

    if (IsValidPointer(m_key_mapper) && m_key_mapper->IsOpen())
    {
        runtime_info.screen_width = m_key_mapper->GetWidth();
        runtime_info.screen_height = m_key_mapper->GetHeight();
        runtime_info.display_width = m_key_mapper->GetDisplayWidth();
        runtime_info.display_height = m_key_mapper->GetDisplayHeight();
    }

    runtime_info.sample_rate = GDOX_AUDIO_SAMPLE_RATE;
    runtime_info.paused = m_paused;
    runtime_info.pixel_clock = 0.0f;
    runtime_info.line_rate = 0.0f;
    runtime_info.source_lines = runtime_info.screen_height;
    runtime_info.border_color[0] = 0;
    runtime_info.border_color[1] = 0;
    runtime_info.border_color[2] = 0;
    runtime_info.border_valid = false;
    runtime_info.system_type = IsValidPointer(m_video) ? m_video->GetCard() : 0;
    runtime_info.video_mode = 0;
    runtime_info.composite = false;

    if (!IsValidPointer(m_video) || !m_video->IsRunning() || (IsValidPointer(m_key_mapper) && m_key_mapper->IsOpen()))
        return;

    Video::Video_State* video_state = m_video->GetState();
    u32 dot_clock = video_state->frame_dot_clock;
    u32 h_divider = MAX(m_video->GetCanvasHDivider(), 1U);
    bool cga = m_video->IsCGA();
    bool hercules = m_video->IsHercules();
    bool text = hercules ? !m_video->IsHerculesGraphics() : (cga ? !m_video->IsCGAGraphics() : m_video->IsTextMode());
    u32 border = hercules ? 0 : (cga ? m_video->GetCGABorderColor() : m_video->GetOverscanColor());

    runtime_info.pixel_clock = (float)((double)dot_clock / (double)h_divider / 1000000.0);

    if (video_state->frame_line_dots > 0)
        runtime_info.line_rate = (float)((double)dot_clock / (double)video_state->frame_line_dots / 1000.0);

    runtime_info.border_color[0] = (u8)((border >> 16) & 0xFF);
    runtime_info.border_color[1] = (u8)((border >> 8) & 0xFF);
    runtime_info.border_color[2] = (u8)(border & 0xFF);
    runtime_info.border_valid = true;
    runtime_info.video_mode = text ? 0 : 1;
    runtime_info.composite = m_video->IsCGAComposite();
}

void GeardoxCore::Reset()
{
    if (IsValidPointer(m_virtual_keyboard))
        m_virtual_keyboard->Close();

    m_paused = false;
    ResetFrameSlice();
    m_debug_step = GDOX_DEBUG_STEP_NONE;
    m_debug_step_resume = false;
    m_debug_interrupt_deferred = false;
    ApplyHardDisks();
    LoadMachineFirmware();
    ApplyMachineConfig();

    if (IsValidPointer(m_scheduler))
        m_scheduler->Reset();

    if (IsValidPointer(m_profiler))
        m_profiler->Reset();

    if (IsValidPointer(m_memory))
        m_memory->Reset();

    if (IsValidPointer(m_io))
        m_io->Reset();

    if (IsValidPointer(m_pic))
        m_pic->Reset();

    if (IsValidPointer(m_pit))
        m_pit->Reset();

    if (IsValidPointer(m_dma))
        m_dma->Reset();

    if (IsValidPointer(m_system_control))
        m_system_control->Reset();

    if (IsValidPointer(m_keyboard))
        m_keyboard->Reset(m_scheduler->GetClocks());

    if (IsValidPointer(m_ps2_mouse))
        m_ps2_mouse->Reset(m_scheduler->GetClocks());

    if (IsValidPointer(m_i8042))
        m_i8042->Reset();

    if (IsValidPointer(m_serial_ports))
        m_serial_ports->Reset();

    if (IsValidPointer(m_parallel_port))
        m_parallel_port->Reset();

    if (IsValidPointer(m_game_port))
        m_game_port->Reset();

    if (IsValidPointer(m_ne2000))
        m_ne2000->Reset();

    if (IsValidPointer(m_rtc))
        m_rtc->Reset(m_scheduler->GetClocks());

    if (IsValidPointer(m_firmware_config))
        m_firmware_config->Reset();

    if (IsValidPointer(m_debug_console))
        m_debug_console->Reset();

    if (IsValidPointer(m_dev_port))
        m_dev_port->Reset();

    if (IsValidPointer(m_video))
        m_video->Reset();

    if (IsValidPointer(m_cdrom_audio))
        m_cdrom_audio->Reset();

    if (IsValidPointer(m_fdc))
        m_fdc->Reset();

    if (IsValidPointer(m_ide))
        m_ide->Reset();

    if (IsValidPointer(m_pci_bus))
    {
        m_pci_bus->Reset();
        m_i82437fx->Reset(m_machine_config.ram_size, HasMemoryHole());
        m_piix->Reset();
    }

    InitCMOS();
    ApplyBootDevice();
    InitMemoryMap();

    if (IsValidPointer(m_i386))
        m_i386->Reset();

    if (IsValidPointer(m_audio))
        m_audio->Reset();

    if (IsValidPointer(m_input))
        m_input->Reset();

    ApplyBusTiming();
}

// Only the CPU restarts, memory, A20 and devices keep their state
void GeardoxCore::ResetCPU()
{
    m_trace_logger->Mark(TRACE_MARK_RESET, m_scheduler->GetClocks(), 0, 1);
    m_system_control->AcknowledgeCPUReset();
    m_i386->Reset();
}

// The smallest drive that holds the disk, and a 720K disk goes to a 1.44M drive as those read both
u8 GeardoxCore::GetAutoFloppyType(int drive)
{
    FloppyDisk* disk = GetFloppy(drive);

    if (!IsValidPointer(disk) || !disk->IsInserted())
        return GDOX_FLOPPY_1440K;

    FloppyDisk_Sector sectors[k_floppy_max_sectors];

    switch (disk->GetMedia())
    {
        case FLOPPY_MEDIA_2D:
            return GDOX_FLOPPY_360K;
        case FLOPPY_MEDIA_2HD:
            // SeaBIOS checks sector numbers against the drive, and only the 2.88M drive allows DMF's
            if (disk->GetSectors(0, sectors) > 18)
                return GDOX_FLOPPY_2880K;

            return disk->GetRPM() == 360 ? GDOX_FLOPPY_1200K : GDOX_FLOPPY_1440K;
        case FLOPPY_MEDIA_ED:
            return GDOX_FLOPPY_2880K;
        default:
            return GDOX_FLOPPY_1440K;
    }
}

static int pick_setting(int game, int user, int unset, GDOX_Machine_Source* source)
{
    *source = game > unset ? GDOX_MACHINE_SOURCE_GAME : GDOX_MACHINE_SOURCE_USER;
    return game > unset ? game : user;
}

void GeardoxCore::ResolveFloppyTypes()
{
    for (int i = 0; i < GDOX_MAX_FLOPPY_DRIVES; i++)
    {
        GDOX_Machine_Source source;
        int type = pick_setting(m_game_settings.floppy_type[i], m_machine_settings.floppy_type[i], 0, &source);
        m_pending_machine_config.floppy_type[i] = (type > 0 && type < GDOX_FLOPPY_TYPE_COUNT) ?
            (u8)type : GetAutoFloppyType(i);
    }
}

// The game's settings over the user's, then the defaults: the 486DX2-66 with 8 MB and an FPU. Only the clock, the
// video card's bus and the floppy drives follow the model or the media
void GeardoxCore::ResolveMachineConfig()
{
    GDOX_Machine_Config& config = m_pending_machine_config;
    GDOX_Machine_Report& report = m_pending_machine_report;
    const GDOX_Machine_Settings& game = m_game_settings;
    const GDOX_Machine_Settings& user = m_machine_settings;
    GDOX_Machine_Source source;
    u32 megabyte = 1024 * 1024;

    int model = pick_setting(game.model, user.model, -1, &report.model);
    int cpu_mhz = pick_setting(game.cpu_mhz, user.cpu_mhz, 0, &report.cpu_clock);
    int ram_mb = pick_setting(game.ram_mb, user.ram_mb, 0, &report.ram);
    int fpu = pick_setting(game.fpu, user.fpu, -1, &report.fpu);
    int speed_mode = pick_setting(game.speed_mode, user.speed_mode, -1, &report.speed_mode);
    bool known_model = (model >= 0) && (model < GDOX_MACHINE_COUNT);

    config.model = known_model ? (GDOX_Machine_Model)model : k_machine_default_model;
    config.cpu_clock_rate = cpu_mhz > 0 ? (u32)cpu_mhz * 1000000 : 0;
    bool pci_board = (k_machine_profiles[config.model].features & GDOX_MACHINE_FEATURE_PCI) != 0;
    config.ram_size = (u32)(ram_mb > 0 ? ram_mb : (pci_board ? k_machine_pci_default_ram_mb : k_machine_default_ram_mb)) * megabyte;
    config.fpu = fpu != 0;
    config.speed_mode = speed_mode != 0 ? 1 : 0;

    if (cpu_mhz <= 0)
        report.cpu_clock = GDOX_MACHINE_SOURCE_MODEL;

    ResolveFloppyTypes();

    int sound_card = pick_setting(game.sound_card, user.sound_card, -1, &source);
    int mouse = pick_setting(game.mouse, user.mouse, -1, &source);
    int cdrom = pick_setting(game.cdrom, user.cdrom, -1, &source);
    int cdrom_speed = pick_setting(game.cdrom_speed, user.cdrom_speed, -1, &source);
    int drive_timing = pick_setting(game.drive_timing, user.drive_timing, -1, &source);
    int video_card = pick_setting(game.video_card, user.video_card, -1, &source);

    config.sound_card = (sound_card >= 0) && (sound_card < GDOX_SOUND_CARD_COUNT) ? (u8)sound_card : (u8)GDOX_SOUND_CARD_SB16;
    config.sound_irq = (u8)pick_setting(game.sound_irq, user.sound_irq, 0, &source);
    config.sound_dma = (u8)pick_setting(game.sound_dma, user.sound_dma, 0, &source);
    int mpu = pick_setting(game.mpu, user.mpu, -1, &source);
    config.mpu = (mpu >= 0) && (mpu < GDOX_MPU_MODE_COUNT) ? (u8)mpu : (u8)GDOX_MPU_INTELLIGENT;
    config.gus = pick_setting(game.gus, user.gus, -1, &source) > 0 ? 1 : 0;
    config.dss = pick_setting(game.dss, user.dss, -1, &source) > 0 ? 1 : 0;
    int voodoo = pick_setting(game.voodoo, user.voodoo, -1, &source);
    config.voodoo = voodoo > 0 ? (u8)MIN(voodoo, GDOX_VOODOO_COUNT - 1) : (u8)GDOX_VOODOO_NONE;
    config.prefetch = pick_setting(game.prefetch, user.prefetch, -1, &source) > 0 ? 1 : 0;
    config.mouse = (mouse >= 0) && (mouse < GDOX_MOUSE_TYPE_COUNT) ? (u8)mouse : (u8)GDOX_MOUSE_PS2;
    config.cdrom = (cdrom >= 0) && (cdrom < GDOX_CDROM_POSITION_COUNT) ? (u8)cdrom : (u8)GDOX_CDROM_SECONDARY_MASTER;
    config.cdrom_speed = (cdrom_speed >= 0) && (cdrom_speed < GDOX_CDROM_SPEED_COUNT) ? (u8)cdrom_speed : (u8)GDOX_CDROM_SPEED_4X;
    config.ide = HasHardDisks();
    int network_card = pick_setting(game.network_card, user.network_card, -1, &source);
    config.network_card = network_card > 0 ? (u8)GDOX_NETWORK_CARD_NE2000 : (u8)GDOX_NETWORK_CARD_NONE;
    config.network_base = (u16)pick_setting(game.network_base, user.network_base, 0, &source);
    config.network_irq = (u8)pick_setting(game.network_irq, user.network_irq, 0, &source);

    for (int i = 0; i < 2; i++)
    {
        int link = pick_setting(game.com_link[i], user.com_link[i], -1, &source);
        config.com_link[i] = link > 0 ? (u8)link : (u8)SERIAL_LINK_NONE;
    }

    // Games load as fast as their drives' transfers allow, unless they or the user ask for the drives' mechanics
    if ((drive_timing >= 0) && (drive_timing < GDOX_DRIVE_TIMING_COUNT))
        config.drive_timing = (u8)drive_timing;
    else
        config.drive_timing = m_game ? (u8)GDOX_DRIVE_TIMING_FAST : (u8)GDOX_DRIVE_TIMING_REAL;

    config.video_card = (u8)machine_video_card(config.model, video_card);

    report.title = m_game ? m_game_name.c_str() : NULL;
    report.warning_count = 0;

    SanitizeMachineConfig(config);

    if (k_machine_profiles[config.model].fpu == GDOX_MACHINE_FPU_INTEGRATED)
        report.fpu = GDOX_MACHINE_SOURCE_MODEL;

    if (!known_model || !k_machine_profiles[model].emulated)
        snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE, "Unknown model, the %s runs",
            k_machine_profiles[config.model].name);

    if ((fpu > 0) && !config.fpu)
        snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE, "This machine has no socket for an FPU");

    if ((video_card == GDOX_VIDEO_CARD_GD5428_VLB) && (config.video_card != GDOX_VIDEO_CARD_GD5428_VLB))
        snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE, "This machine has no VL-Bus slot");

    if ((video_card == GDOX_VIDEO_CARD_GD5446) && (config.video_card != GDOX_VIDEO_CARD_GD5446))
        snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE, "This machine has no PCI slot");

    if ((voodoo > 0) && (config.voodoo == 0))
        snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE,
            "This machine has no PCI slot for the 3dfx Voodoo");

    if ((report.ram == GDOX_MACHINE_SOURCE_GAME) && ((u32)ram_mb * megabyte != config.ram_size))
        snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE,
            "The %s takes no %d MB, it has %u MB", k_machine_profiles[config.model].name, ram_mb,
            config.ram_size / megabyte);

    if (config.network_card != GDOX_NETWORK_CARD_NONE)
    {
        const char* port = ((config.network_base == 0x320) && config.mpu) ? "330h with the MPU-401" :
            (config.network_base == 0x360) ? "376h with IDE and 378h with the parallel port" : NULL;
        const char* line = NULL;
        int family = k_video_cards[config.video_card].family;
        bool video = (family != GDOX_VIDEO_FAMILY_CGA) && (family != GDOX_VIDEO_FAMILY_HERCULES);
        bool mpu = config.mpu && !k_sound_cards[config.sound_card].mpu;

        if ((config.network_irq == config.sound_irq) && has_sound_blaster_dsp(config))
            line = "the sound card";
        else if (config.gus && (config.network_irq == get_gus_irq(config)))
            line = "the UltraSound";
        else if (config.network_irq == 3)
            line = "COM2";
        else if (config.network_irq == 4)
            line = "COM1";
        else if (config.network_irq == 9)
            line = video ? (mpu ? "video and the MPU-401" : "video") : (mpu ? "the MPU-401" : NULL);
        else if ((config.network_irq == 12) && (config.mouse == GDOX_MOUSE_PS2))
            line = "the PS/2 mouse";
        else if (config.network_irq == 15)
            line = "IDE";

        if (IsValidPointer(port) && (report.warning_count < GDOX_MACHINE_WARNING_COUNT))
            snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE,
                "The network card at %03Xh shares %s", config.network_base, port);

        if (IsValidPointer(line) && (report.warning_count < GDOX_MACHINE_WARNING_COUNT))
            snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE,
                "The network card shares IRQ %u with %s", config.network_irq, line);
    }

    if (m_ram_size_locked && (config.ram_size != m_machine_config.ram_size))
    {
        snprintf(report.warnings[report.warning_count++], GDOX_MACHINE_WARNING_SIZE,
            "Restart the content to change the RAM from %u MB to %u MB", m_machine_config.ram_size / megabyte,
            config.ram_size / megabyte);
        config.ram_size = m_machine_config.ram_size;
        report.ram = m_machine_report.ram;
    }
}

// A 2 MB Cirrus card's linear aperture sits on an even MB, at 14 MB, so with 16 MB or more the AT boards leave 14-16 MB
// to it and that RAM is lost. The PCI chipsets can only leave 15-16 MB, so an ISA card there runs banked
bool GeardoxCore::HasMemoryHole() const
{
    return GetMemoryHoleStart() != 0;
}

u32 GeardoxCore::GetMemoryHoleStart() const
{
    return machine_memory_hole_start(m_machine_config.model, m_machine_config.video_card, m_machine_config.ram_size);
}

bool GeardoxCore::HasPCIBus() const
{
    return (k_machine_profiles[m_machine_config.model].features & GDOX_MACHINE_FEATURE_PCI) != 0;
}

void GeardoxCore::LoadMachineFirmware()
{
    if (!IsValidPointer(m_firmware))
        return;

    int family = k_video_cards[m_pending_machine_config.video_card].family;
    bool pci = (k_machine_profiles[m_pending_machine_config.model].features & GDOX_MACHINE_FEATURE_PCI) != 0;
    bool pci_video = k_video_cards[m_pending_machine_config.video_card].pci;

    if (m_firmware->IsReady() && (m_firmware->GetFamily() == family) && (m_firmware->IsPCI() == pci) &&
        (m_firmware->IsPCIVideo() == pci_video))
        return;

    m_firmware->Load(family, pci, pci_video);

    if (IsValidPointer(m_i386))
        m_i386->ResetDisassembler();
}

void GeardoxCore::ApplyMachineConfig()
{
    m_machine_config = m_pending_machine_config;
    UpdateMachineReport();
    const GDOX_Machine_Profile& profile = k_machine_profiles[m_machine_config.model];

    ApplyCPUSpeed();

    if (IsValidPointer(m_memory))
    {
        m_memory->SetMainRAMSize(m_machine_config.ram_size);
        m_memory->SetPhysicalAddressMask(k_machine_memory_maps[profile.map].address_mask);
    }

    if (IsValidPointer(m_i386))
    {
        const GDOX_Machine_CPU_Info& cpu = k_machine_cpus[m_machine_config.cpu];
        m_x87->Init(cpu.family >= 4 ? X87_FLAVOR_80486 : X87_FLAVOR_80387);
        m_i386->SetCPU(cpu);
        m_i386->SetPrefetchQueue(m_machine_config.prefetch != 0);

        if (profile.reset_signature != 0)
            m_i386->SetResetSignature(profile.reset_signature);
        m_i386->SetFPU(m_machine_config.fpu ? m_x87 : NULL);
        m_system_control->SetFPU(m_machine_config.fpu ? m_x87 : NULL);
    }

    if (IsValidPointer(m_audio))
    {
        m_audio->SetCard(m_machine_config.sound_card, m_machine_config.sound_irq, m_machine_config.sound_dma,
            m_machine_config.mpu);
        m_audio->SetGUS(m_machine_config.gus != 0);
        m_audio->SetDSS(m_machine_config.dss != 0);
    }

    if (IsValidPointer(m_video))
    {
        m_video->SetCard(m_machine_config.video_card);
        m_video->SetVoodoo(m_machine_config.voodoo);
    }

    if (IsValidPointer(m_parallel_port))
        m_parallel_port->SetVideoPort(k_video_cards[m_machine_config.video_card].family == GDOX_VIDEO_FAMILY_HERCULES);

    if (IsValidPointer(m_pci_bus))
    {
        bool pci_video = HasPCIBus() && k_video_cards[m_machine_config.video_card].pci;
        u32 timing = !HasPCIBus() ? 0 : m_game_timing < 0 ? GDOX_GAME_TIMING_ALL : (u32)m_game_timing;
        m_i386->SetGameTiming((timing & GDOX_GAME_TIMING_BLOCKS) != 0, (timing & GDOX_GAME_TIMING_INTERRUPTS) != 0);
        m_scheduler->SetSliceClocks((timing & GDOX_GAME_TIMING_SLICES) != 0 ? k_machine_game_slice_clocks :
            k_scheduler_slice_clocks);
        m_pci_bus->SetEnabled(HasPCIBus());
        m_pci_bus->RegisterDevice(k_pci_device_slot, pci_video ? m_video : NULL, pci_video ? &Video::ReadConfigCallback : NULL,
            pci_video ? &Video::WriteConfigCallback : NULL);
        bool voodoo = m_machine_config.voodoo != 0;
        m_pci_bus->RegisterDevice(k_pci_device_voodoo, voodoo ? m_video->GetVoodoo() : NULL,
            voodoo ? &Voodoo::ReadConfigCallback : NULL, voodoo ? &Voodoo::WriteConfigCallback : NULL);
        bool second = m_video->GetVoodooCount() > 1;
        m_pci_bus->RegisterDevice(k_pci_device_voodoo_second, second ? m_video->GetVoodoo(1) : NULL,
            second ? &Voodoo::ReadConfigCallback : NULL, second ? &Voodoo::WriteConfigCallback : NULL);
        bool i440fx = (k_machine_profiles[m_machine_config.model].features & GDOX_MACHINE_FEATURE_440FX) != 0;
        m_i82437fx->SetModel(i440fx);
        m_piix->SetModel(i440fx);
        m_piix->SetEnabled(HasPCIBus());
        m_system_control->SetPageControl(HasPCIBus());
    }

    if (IsValidPointer(m_i8042))
        m_i8042->SetMouse(m_machine_config.mouse == GDOX_MOUSE_PS2 ? m_ps2_mouse : NULL);

    if (IsValidPointer(m_serial_ports))
    {
        m_serial_ports->SetMouse(m_machine_config.mouse == GDOX_MOUSE_SERIAL);
        m_serial_ports->SetLinks(m_machine_config.com_link[0], m_machine_config.com_link[1]);
    }

    if (IsValidPointer(m_ne2000))
        m_ne2000->SetConfig(m_machine_config.network_card == GDOX_NETWORK_CARD_NE2000, m_machine_config.network_base,
            m_machine_config.network_irq);

    if (IsValidPointer(m_ide))
    {
        m_ide->SetCdRom((int)m_machine_config.cdrom - 1, k_cdrom_speed_factors[m_machine_config.cdrom_speed]);
        m_ide->SetDelayDivider(k_drive_timing_dividers[m_machine_config.drive_timing]);
        m_ide->SetDiskModel(HasPCIBus());
    }

    if (IsValidPointer(m_fdc))
    {
        m_fdc->SetInternalDrives(m_machine_config.floppy_drives);
        m_fdc->SetDelayDivider(k_drive_timing_dividers[m_machine_config.drive_timing]);

        for (int i = 0; i < FDC_DRIVES; i++)
            m_fdc->SetDriveType(i, m_machine_config.floppy_type[i]);
    }

    ApplyFirmwareDevices();
}

void GeardoxCore::ChooseNetworkAddress()
{
    u32 seed = random_u32();

    if ((seed & 0xFFFF) < 2)
        seed |= 0x8000;

    u8 address[6] = { 0x02, 0x47, 0x44, 0x58, (u8)(seed >> 8), (u8)seed };
    m_ne2000->SetAddress(address);
}

// SeaBIOS finds the VGA BIOS through the firmware config and prints to the debug console
void GeardoxCore::ApplyFirmwareDevices()
{
    if (!IsValidPointer(m_firmware) || !IsValidPointer(m_io))
        return;

    m_system_control->SetPowerOnA20(true);
    m_system_control->SetShadowControl(true);
    m_firmware_config->SetEnabled(true);
    u8 family = m_firmware->GetFamily();
    m_firmware_config->SetVGABIOS(m_firmware->GetVGARom(), (u32)m_firmware->GetInfo(GDOX_FIRMWARE_VGA_BIOS).size,
        family == GDOX_VIDEO_FAMILY_CGA || family == GDOX_VIDEO_FAMILY_HERCULES, m_firmware->IsPCIVideo());
    m_firmware_config->SetBootMenu(m_boot_menu, m_boot_menu ? k_boot_menu_wait_ms : 0);
    m_firmware_config->SetMemoryHole(m_machine_config.ram_size, HasMemoryHole() ? GetMemoryHoleStart() : 0);
    m_firmware_config->SetGameTarget(m_game_target);
    m_debug_console->SetEnabled(m_debug_console_enabled);
    m_debug_console->SetLogOutput(m_debug_console_log);
    m_dev_port->SetConsoleEnabled(m_dev_console);
    m_dev_port->SetControlEnabled(m_dev_control);
    m_i386->SetMagicBreakpoint(m_dev_magic_breakpoint);
    m_io->UpdateDecodedPorts();
}

void GeardoxCore::ApplyCPUSpeed()
{
    if (IsValidPointer(m_scheduler))
        m_scheduler->SetCPUClockRate(GetEffectiveCPUClockRate());

    if (IsValidPointer(m_profiler))
        m_profiler->SetCPUClockRate(GetEffectiveCPUClockRate());
}

void GeardoxCore::ApplyBusTiming()
{
    if (!IsValidPointer(m_i386))
        return;

    const GDOX_Machine_Profile& profile = k_machine_profiles[m_machine_config.model];
    const GDOX_Machine_Bus_Timing* timing = profile.bus_timing;
    const GDOX_Machine_Bus_Waits* waits = IsValidPointer(timing) ? timing->compatible : NULL;
    const GDOX_Video_Card_Info& card = k_video_cards[m_machine_config.video_card];
    u32 cpu_clock_rate = GetEffectiveCPUClockRate();

    const GDOX_Machine_CPU_Info& cpu = k_machine_cpus[m_machine_config.cpu];
    u32 bus_clock_rate = profile.bus_clock_rate;

    // A VL-Bus card's memory runs on the CPU's bus at its own waits, an ISA card keeps the model's
    if (IsValidPointer(waits) && (card.local_bus || card.pci))
    {
        m_card_bus_waits = *waits;
        m_card_bus_waits.vram_cycle[0] = card.local_bus_cycle[0];
        m_card_bus_waits.vram_cycle[1] = card.local_bus_cycle[1];
        waits = &m_card_bus_waits;
    }

    if (IsValidPointer(timing) && card.isa8)
    {
        m_card_bus_timing = *timing;

        for (int k = 0; k < 2; k++)
        {
            u32 wait = (u32)(((u64)card.isa8_wait_ns[k] * bus_clock_rate * 256 + 500000000) / 1000000000);
            m_card_bus_timing.isa8_byte[k] = (u16)MIN((u32)timing->isa8_byte[k] + wait, 0xFFFFU);
            m_card_bus_timing.isa8_word[k] = (u16)MIN((u32)timing->isa8_word[k] + wait * 2, 0xFFFFU);
        }

        timing = &m_card_bus_timing;
    }

    if (IsValidPointer(timing) && IsValidPointer(timing->port_waits) && IsValidPointer(m_ne2000) && m_ne2000->IsEnabled())
    {
        if (timing != &m_card_bus_timing)
        {
            m_card_bus_timing = *timing;
            timing = &m_card_bus_timing;
        }

        int slot = 0;

        for (int i = 0; i < GDOX_MACHINE_PORT_WAIT_BLOCKS; i++)
        {
            m_card_port_waits[i] = m_card_bus_timing.port_waits[i];

            if ((slot == 0) && (i > 0) && (m_card_port_waits[i].first == 0) && (m_card_port_waits[i].last == 0))
                slot = i;
        }

        if (slot > 0)
        {
            m_card_port_waits[slot].first = (u16)(m_ne2000->GetBase() + 0x10);
            m_card_port_waits[slot].last = (u16)(m_ne2000->GetBase() + 0x17);
            m_card_port_waits[slot].extra[0] = m_card_port_waits[0].extra[0];
            m_card_port_waits[slot].extra[1] = m_card_port_waits[0].extra[1];
        }

        m_card_bus_timing.port_waits = m_card_port_waits;
    }

    // The board caches DRAM and its shadow copies; the VGA window, ROMs and the ISA bus stay on the bus
    m_i386->SetBoardCache(true, 1U << GDOX_BUS_DRAM);
    m_i386->SetBusTiming(timing, waits, cpu.bus_width, cpu_clock_rate, bus_clock_rate);
    m_memory->SetHostVideoPages(!m_i386->IsI586());
}

// The board's DRAM covers the hole below 1 MB too: the BIOS runs from its copy at E0000h or F0000h, with the
// pristine image at the top of the address space for the reset vector
// SeaBIOS needs the upper memory and its copy writable
void GeardoxCore::InitMemoryMap()
{
    if (!IsValidPointer(m_memory) || !IsValidPointer(m_firmware) || !m_firmware->IsReady())
        return;

    u32 rom_flags = GDOX_DEBUG_REGION_READABLE | GDOX_DEBUG_REGION_EXECUTABLE | GDOX_DEBUG_REGION_ROM | GDOX_DEBUG_REGION_MAPPED;
    u32 ram_flags = GDOX_DEBUG_REGION_READABLE | GDOX_DEBUG_REGION_WRITABLE | GDOX_DEBUG_REGION_EXECUTABLE;
    const GDOX_Machine_Memory_Map& map = k_machine_memory_maps[k_machine_profiles[m_machine_config.model].map];
    const u8* system_rom = m_firmware->GetSystemRom();
    u32 rom_size = (u32)m_firmware->GetInfo(GDOX_FIRMWARE_SYSTEM_BIOS).size;
    u32 copy_size = MIN(rom_size, k_bios_copy_size);
    u32 copy_base = k_bios_copy_end - copy_size;
    u8* main_ram = m_memory->GetMainRAM();
    u8* bios_copy = main_ram + copy_base;

    memcpy(bios_copy, system_rom + rom_size - copy_size, copy_size);

    if (!m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_SYSTEM_ROM, "System BIOS", system_rom, NULL, rom_size,
        map.address_mask - rom_size + 1, rom_flags))
        Error("Unable to map the system BIOS");

    u32 video_flags = GDOX_DEBUG_REGION_READABLE | GDOX_DEBUG_REGION_WRITABLE | GDOX_DEBUG_REGION_VIDEO;
    u32 window_flags = video_flags | GDOX_DEBUG_REGION_EXECUTABLE | GDOX_DEBUG_REGION_MAPPED | GDOX_DEBUG_REGION_OVERLAY |
        (k_video_cards[m_machine_config.video_card].isa8 ? GDOX_DEBUG_REGION_ISA8 : 0);

    if (m_video->Uses6845())
    {
        u8* vram = m_video->GetVRAM();
        u32 base = m_video->IsHercules() ? k_video_hercules_base : k_video_cga_base;
        bool mapped;

        if (m_video->IsHercules())
            mapped = m_memory->RegisterHandlerRegion(GDOX_DEBUG_REGION_VIDEO_APERTURE, "Hercules Memory",
                VIDEO_HERCULES_VRAM_SIZE, base, window_flags, m_video, Video::ReadHerculesCallback,
                Video::WriteHerculesCallback, Video::ReadHerculesCallback) &&
                m_memory->SetRegionWideHandlers(GDOX_DEBUG_REGION_VIDEO_APERTURE, Video::WriteHercules16Callback,
                Video::WriteHercules32Callback) &&
                m_memory->SetRegionWideReadHandlers(GDOX_DEBUG_REGION_VIDEO_APERTURE, Video::ReadHercules16Callback,
                Video::ReadHercules32Callback);
        else
            mapped = m_memory->RegisterHandlerRegion(GDOX_DEBUG_REGION_VIDEO_APERTURE, "CGA Memory",
                k_video_cga_window_size, base, window_flags, m_video, Video::ReadCGACallback, Video::WriteCGACallback,
                Video::PeekCGACallback) &&
                m_memory->SetRegionWideHandlers(GDOX_DEBUG_REGION_VIDEO_APERTURE, Video::WriteCGA16Callback,
                Video::WriteCGA32Callback) &&
                m_memory->SetRegionWideReadHandlers(GDOX_DEBUG_REGION_VIDEO_APERTURE, Video::ReadCGA16Callback,
                Video::ReadCGA32Callback);

        if (!mapped || !m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_VRAM, m_video->IsHercules() ? "Hercules VRAM" :
            "CGA VRAM", vram, vram, m_video->GetVRAMSize(), 0, video_flags) ||
            !m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_OPEN_BUS, "No Video Memory", NULL, NULL,
            base - map.conventional_size, map.conventional_size, GDOX_DEBUG_REGION_MAPPED | GDOX_DEBUG_REGION_OVERLAY))
            Error("Unable to map the video memory");
    }
    else
    {
        if (!m_memory->RegisterHandlerRegion(GDOX_DEBUG_REGION_VIDEO_APERTURE, "VGA Window", k_video_max_window_size,
            map.conventional_size, window_flags, m_video, Video::ReadWindowCallback, Video::WriteWindowCallback,
            Video::PeekWindowCallback) ||
            !m_memory->SetRegionWideHandlers(GDOX_DEBUG_REGION_VIDEO_APERTURE, Video::WriteWindow16Callback,
            Video::WriteWindow32Callback) ||
            !m_memory->SetRegionWideReadHandlers(GDOX_DEBUG_REGION_VIDEO_APERTURE, Video::ReadWindow16Callback,
            Video::ReadWindow32Callback))
            Error("Unable to map the VGA window");

        if (!m_memory->RegisterHandlerRegion(GDOX_DEBUG_REGION_VGA_PLANE_0, "VGA Plane 0", VIDEO_PLANE_SIZE, 0, video_flags,
            m_video, Video::PeekPlane0Callback, Video::PokePlane0Callback, Video::PeekPlane0Callback) ||
            !m_memory->RegisterHandlerRegion(GDOX_DEBUG_REGION_VGA_PLANE_1, "VGA Plane 1", VIDEO_PLANE_SIZE, 0, video_flags,
            m_video, Video::PeekPlane1Callback, Video::PokePlane1Callback, Video::PeekPlane1Callback) ||
            !m_memory->RegisterHandlerRegion(GDOX_DEBUG_REGION_VGA_PLANE_2, "VGA Plane 2", VIDEO_PLANE_SIZE, 0, video_flags,
            m_video, Video::PeekPlane2Callback, Video::PokePlane2Callback, Video::PeekPlane2Callback) ||
            !m_memory->RegisterHandlerRegion(GDOX_DEBUG_REGION_VGA_PLANE_3, "VGA Plane 3", VIDEO_PLANE_SIZE, 0, video_flags,
            m_video, Video::PeekPlane3Callback, Video::PokePlane3Callback, Video::PeekPlane3Callback))
            Error("Unable to register the VGA planes");
    }

    if (!m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_MAIN_RAM, "Main RAM", main_ram, main_ram,
        m_memory->GetMainRAMSize(), 0, ram_flags | GDOX_DEBUG_REGION_MAPPED))
        Error("Unable to map main RAM");

    // Main RAM goes first: where it covers the linear aperture the board's DRAM answers, but for its hole at 15 MB
    if (m_video->IsCirrus() && (!m_memory->RegisterHandlerRegion(GDOX_DEBUG_REGION_LINEAR_VRAM, "Linear VRAM",
        m_video->GetApertureSize(), k_video_aperture_base, video_flags | (HasMemoryHole() ? GDOX_DEBUG_REGION_OVERLAY : 0),
        m_video, Video::ReadLinearCallback,
        Video::WriteLinearCallback, Video::PeekLinearCallback) ||
        !m_memory->SetRegionWideHandlers(GDOX_DEBUG_REGION_LINEAR_VRAM, Video::WriteLinear16Callback,
        Video::WriteLinear32Callback) ||
        !m_memory->SetRegionWideReadHandlers(GDOX_DEBUG_REGION_LINEAR_VRAM, Video::ReadLinear16Callback,
        Video::ReadLinear32Callback)))
        Error("Unable to register the linear VRAM");

    if (!m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_BIOS_COPY, "BIOS Copy", bios_copy, bios_copy,
        copy_size, copy_base, ram_flags))
        Error("Unable to register the BIOS copy");

    // The upper memory map takes the pages of these: the ROMs and the F segment read-only, nothing in the free ones
    u32 shadow_flags = GDOX_DEBUG_REGION_READABLE | GDOX_DEBUG_REGION_EXECUTABLE | GDOX_DEBUG_REGION_ROM | GDOX_DEBUG_REGION_OVERLAY;
    u32 shadow_size = k_system_control_shadow_bios - k_upper_memory_start;

    if (!m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_SHADOW_ROM, "Shadow ROMs", main_ram + k_upper_memory_start,
        NULL, shadow_size, k_upper_memory_start, shadow_flags) ||
        !m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_UPPER_MEMORY, "Upper Memory", NULL, NULL,
        shadow_size + 0x10000, k_upper_memory_start, GDOX_DEBUG_REGION_OVERLAY) ||
        !m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_SHADOW_BIOS, "Shadow BIOS", main_ram + k_system_control_shadow_bios,
        NULL, 0x10000, k_system_control_shadow_bios, shadow_flags))
        Error("Unable to register the shadow regions");

    m_system_control->ApplyShadow();

    u8* cmos = m_rtc->GetCMOS();

    if (!m_memory->RegisterDebugRegion(GDOX_DEBUG_REGION_CMOS, "CMOS RAM", cmos, cmos, GDOX_CMOS_SIZE, 0,
        GDOX_DEBUG_REGION_READABLE | GDOX_DEBUG_REGION_WRITABLE))
        Error("Unable to register CMOS RAM");

    for (int i = 0; i < m_video->GetVoodooCount(); i++)
    {
        Voodoo* voodoo = m_video->GetVoodoo(i);
        int region = i == 0 ? GDOX_DEBUG_REGION_VOODOO : GDOX_DEBUG_REGION_VOODOO_SECOND;

        if (!m_memory->RegisterHandlerRegion(region, i == 0 ? "3dfx Voodoo" : "Second 3dfx Voodoo2", k_voodoo_window_size, 0,
            GDOX_DEBUG_REGION_READABLE | GDOX_DEBUG_REGION_WRITABLE | GDOX_DEBUG_REGION_MMIO, voodoo,
            Voodoo::ReadCallback, Voodoo::WriteCallback, Voodoo::PeekCallback) ||
            !m_memory->SetRegionWideHandlers(region, Voodoo::Write16Callback, Voodoo::Write32Callback) ||
            !m_memory->SetRegionWideReadHandlers(region, Voodoo::Read16Callback, Voodoo::Read32Callback))
            Error("Unable to register the Voodoo window");

        voodoo->UpdateWindow();
    }

    m_video->UpdateVRAMMapping();
}

// SeaBIOS has no setup screen, so the board writes the memory size, equipment and boot order at power on
// The rest of the CMOS stays as programs left it
void GeardoxCore::InitCMOS()
{
    if (!IsValidPointer(m_firmware) || !m_firmware->IsReady())
        return;

    u32 megabyte = 1024 * 1024;
    u32 ram_size = m_machine_config.ram_size;
    u32 extended_kb = MIN(ram_size > megabyte ? (ram_size - megabyte) / 1024 : 0, 63U * 1024);

    if (HasMemoryHole())
        extended_kb = (GetMemoryHoleStart() - megabyte) / 1024;
    u32 high_blocks = ram_size > 16 * megabyte ? (ram_size - 16 * megabyte) / 0x10000 : 0;
    u8 order[3] = { 1, 2, 3 };

    if (m_boot_device == GDOX_BOOT_DEVICE_HARD_DISK)
    {
        order[0] = 2;
        order[1] = 1;
    }
    else if (m_boot_device == GDOX_BOOT_DEVICE_CDROM)
    {
        order[0] = 3;
        order[1] = 1;
        order[2] = 2;
    }

    u8 drives = 0;

    for (int i = 0; i < m_machine_config.floppy_drives; i++)
        drives += m_machine_config.floppy_type[i] != GDOX_FLOPPY_NONE ? 1 : 0;

    u8 translation = 0;

    for (int i = 0; i < GDOX_MAX_HARD_DISKS; i++)
    {
        if (i != m_ide->GetCdRomSlot())
            translation |= (u8)(m_ide->GetDisk(i)->GetTranslation() << (i * 2));
    }

    bool hard_disk_0 = m_ide->GetDisk(0)->IsAttached() && (m_ide->GetCdRomSlot() != 0);
    bool hard_disk_1 = m_ide->GetDisk(1)->IsAttached() && (m_ide->GetCdRomSlot() != 1);

    m_rtc->WriteRAM(0x10, (u8)((m_machine_config.floppy_type[0] << 4) | m_machine_config.floppy_type[1]));
    m_rtc->WriteRAM(0x12, (u8)((hard_disk_0 ? 0xF0 : 0x00) | (hard_disk_1 ? 0x0F : 0x00)));
    u8 family = k_video_cards[m_machine_config.video_card].family;
    u8 display = family == GDOX_VIDEO_FAMILY_HERCULES ? 0x30 : (family == GDOX_VIDEO_FAMILY_CGA ? 0x20 : 0x00);

    m_rtc->WriteRAM(0x14, (u8)((m_machine_config.fpu ? 0x02 : 0x00) | display |
        (drives > 0 ? 0x01 | ((drives - 1) << 6) : 0x00)));
    m_rtc->WriteRAM(0x15, 0x80);
    m_rtc->WriteRAM(0x16, 0x02);
    m_rtc->WriteRAM(0x17, (u8)extended_kb);
    m_rtc->WriteRAM(0x18, (u8)(extended_kb >> 8));
    m_rtc->WriteRAM(0x19, hard_disk_0 ? 47 : 0);
    m_rtc->WriteRAM(0x1A, hard_disk_1 ? 47 : 0);
    m_rtc->WriteRAM(0x30, (u8)extended_kb);
    m_rtc->WriteRAM(0x31, (u8)(extended_kb >> 8));
    m_rtc->WriteRAM(0x34, (u8)high_blocks);
    m_rtc->WriteRAM(0x35, (u8)(high_blocks >> 8));
    bool boot_second_floppy = m_boot_device == GDOX_BOOT_DEVICE_FLOPPY_1 && drives > 1;
    m_rtc->WriteRAM(0x38, (u8)(0x01 | (boot_second_floppy ? 0x02 : 0) | (order[2] << 4)));
    m_rtc->WriteRAM(0x39, translation);
    m_rtc->WriteRAM(0x3D, (u8)(order[0] | (order[1] << 4)));

    u16 checksum = 0;

    for (int i = 0x10; i <= 0x2D; i++)
        checksum += m_rtc->ReadRAM((u8)i);

    m_rtc->WriteRAM(0x2E, (u8)(checksum >> 8));
    m_rtc->WriteRAM(0x2F, (u8)checksum);
}
