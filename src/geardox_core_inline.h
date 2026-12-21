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

INLINE void GeardoxCore::Pause(bool paused)
{
    m_paused = paused;
}

INLINE bool GeardoxCore::IsPaused()
{
    return m_paused;
}

INLINE bool GeardoxCore::IsFrameSliceActive() const
{
    return m_slice_active;
}

INLINE bool GeardoxCore::IsPoweredOn()
{
    return m_powered;
}

INLINE const GDOX_Machine_Settings& GeardoxCore::GetMachineSettings()
{
    return m_machine_settings;
}

INLINE const GDOX_Machine_Settings& GeardoxCore::GetGameSettings()
{
    return m_game_settings;
}

INLINE const GDOX_Machine_Config& GeardoxCore::GetMachineConfig()
{
    return m_machine_config;
}

INLINE const GDOX_Machine_Config& GeardoxCore::GetPendingMachineConfig()
{
    return m_pending_machine_config;
}

INLINE const GDOX_Machine_Report& GeardoxCore::GetMachineReport()
{
    return m_machine_report;
}

INLINE const GDOX_Machine_Report& GeardoxCore::GetPendingMachineReport()
{
    return m_pending_machine_report;
}

INLINE Firmware* GeardoxCore::GetFirmware()
{
    return m_firmware;
}

INLINE Media* GeardoxCore::GetMedia()
{
    return m_media;
}

INLINE Audio* GeardoxCore::GetAudio()
{
    return m_audio;
}

INLINE Input* GeardoxCore::GetInput()
{
    return m_input;
}

INLINE KeyMap* GeardoxCore::GetKeyMap()
{
    return m_key_map;
}

INLINE KeyMapper* GeardoxCore::GetKeyMapper()
{
    return m_key_mapper;
}

INLINE VirtualKeyboard* GeardoxCore::GetVirtualKeyboard()
{
    return m_virtual_keyboard;
}

INLINE GamepadKeys* GeardoxCore::GetGamepadKeys()
{
    return m_gamepad_keys;
}

INLINE Memory* GeardoxCore::GetMemory()
{
    return m_memory;
}

INLINE I386* GeardoxCore::GetI386()
{
    return m_i386;
}

INLINE X87* GeardoxCore::GetX87()
{
    return m_x87;
}

INLINE IO* GeardoxCore::GetIO()
{
    return m_io;
}

INLINE PIC* GeardoxCore::GetPIC()
{
    return m_pic;
}

INLINE PIT* GeardoxCore::GetPIT()
{
    return m_pit;
}

INLINE DMA* GeardoxCore::GetDMA()
{
    return m_dma;
}

INLINE SystemControl* GeardoxCore::GetSystemControl()
{
    return m_system_control;
}

INLINE PciBus* GeardoxCore::GetPciBus()
{
    return m_pci_bus;
}

INLINE I8042* GeardoxCore::GetI8042()
{
    return m_i8042;
}

INLINE Keyboard* GeardoxCore::GetKeyboard()
{
    return m_keyboard;
}

INLINE PS2Mouse* GeardoxCore::GetPS2Mouse()
{
    return m_ps2_mouse;
}

INLINE SerialPorts* GeardoxCore::GetSerialPorts()
{
    return m_serial_ports;
}

INLINE ParallelPort* GeardoxCore::GetParallelPort()
{
    return m_parallel_port;
}

INLINE GamePort* GeardoxCore::GetGamePort()
{
    return m_game_port;
}

INLINE NE2000* GeardoxCore::GetNE2000()
{
    return m_ne2000;
}

INLINE NetworkPort* GeardoxCore::GetNetworkPort()
{
    return m_network_port;
}

INLINE MC146818* GeardoxCore::GetRTC()
{
    return m_rtc;
}

INLINE FirmwareConfig* GeardoxCore::GetFirmwareConfig()
{
    return m_firmware_config;
}

INLINE DebugConsole* GeardoxCore::GetDebugConsole()
{
    return m_debug_console;
}

INLINE DevPort* GeardoxCore::GetDevPort()
{
    return m_dev_port;
}

INLINE Scheduler* GeardoxCore::GetScheduler()
{
    return m_scheduler;
}

INLINE Video* GeardoxCore::GetVideo()
{
    return m_video;
}

INLINE CdRomMedia* GeardoxCore::GetCDROMMedia()
{
    return m_cdrom_media;
}

INLINE CdRomAudio* GeardoxCore::GetCDROMAudio()
{
    return m_cdrom_audio;
}

INLINE FDC* GeardoxCore::GetFDC()
{
    return m_fdc;
}

INLINE IdeController* GeardoxCore::GetIDE()
{
    return m_ide;
}

INLINE TraceLogger* GeardoxCore::GetTraceLogger()
{
    return m_trace_logger;
}

INLINE Profiler* GeardoxCore::GetProfiler()
{
    return m_profiler;
}
