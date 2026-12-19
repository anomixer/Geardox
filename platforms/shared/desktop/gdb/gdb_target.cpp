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

#include <SDL3/SDL.h>
#include <stdlib.h>
#include "gdb_target.h"
#include "gdb_server.h"
#include "../mcp/mcp_debug_adapter.h"
#include "../emu.h"
#include "../emu_dev.h"
#include "../debug/gui_debug_memory.h"
#include "../debug/gui_debug_i386_tables.h"

struct Gdb_Register
{
    const char* name;
    const char* type;
    int size;
};

static const Gdb_Register k_gdb_registers[] =
{
    { "eax", "int32", 4 }, { "ecx", "int32", 4 }, { "edx", "int32", 4 }, { "ebx", "int32", 4 },
    { "esp", "data_ptr", 4 }, { "ebp", "data_ptr", 4 }, { "esi", "int32", 4 }, { "edi", "int32", 4 },
    { "eip", "code_ptr", 4 }, { "eflags", "i386_eflags", 4 },
    { "cs", "int32", 4 }, { "ss", "int32", 4 }, { "ds", "int32", 4 },
    { "es", "int32", 4 }, { "fs", "int32", 4 }, { "gs", "int32", 4 },
    { "st0", "i387_ext", 10 }, { "st1", "i387_ext", 10 }, { "st2", "i387_ext", 10 }, { "st3", "i387_ext", 10 },
    { "st4", "i387_ext", 10 }, { "st5", "i387_ext", 10 }, { "st6", "i387_ext", 10 }, { "st7", "i387_ext", 10 },
    { "fctrl", "int", 4 }, { "fstat", "int", 4 }, { "ftag", "int", 4 }, { "fiseg", "int", 4 },
    { "fioff", "int", 4 }, { "foseg", "int", 4 }, { "fooff", "int", 4 }, { "fop", "int", 4 }
};

static const int k_gdb_register_count = sizeof(k_gdb_registers) / sizeof(k_gdb_registers[0]);
static const int k_gdb_burst_ms = 4;
static const u64 k_gdb_hold_ms = 120000;
static const u32 k_gdb_max_read = 0x1000;
static const int k_gdb_segments[6] = { I386_SEGMENT_CS, I386_SEGMENT_SS, I386_SEGMENT_DS, I386_SEGMENT_ES,
    I386_SEGMENT_FS, I386_SEGMENT_GS };

static std::string hex_u32(u32 value);
static std::string hex_text(const std::string& text);
static std::string hex_number(u32 value);
static bool parse_hex(const std::string& text, u32& value);
static bool set_fpu_registers(X87& fpu, const u8* const* fields);

GdbTarget::GdbTarget()
{
    InitPointer(m_core);
    InitPointer(m_server);
    InitPointer(m_adapter);
    m_connection = 0;
    m_attached = false;
    m_resume_on_detach = false;
    m_running = false;
    m_wait_program = false;
    m_holding = false;
    m_hold_start = 0;
    m_output_mark = 0;
    m_mode = GDB_ADDRESS_AUTO;
    m_base_override = false;
    m_base = 0;
    m_armed_base = 0;
    m_exited = false;
    m_exit_code = 0;
    m_interrupted = false;
}

GdbTarget::~GdbTarget()
{
    SafeDelete(m_adapter);
}

void GdbTarget::Init(GeardoxCore* core, GdbServer* server)
{
    m_core = core;
    m_server = server;
    m_adapter = new DebugAdapter(core);
}

void GdbTarget::SetWaitProgram(bool wait)
{
    m_wait_program = wait;
}

void GdbTarget::Pump()
{
    if (!IsValidPointer(m_server) || !m_server->IsRunning() || !m_server->IsConnected())
    {
        Detach();
        return;
    }

    if (m_server->GetConnection() != m_connection)
    {
        Detach();
        m_connection = m_server->GetConnection();
        Connect();
    }

    if (IsHolding())
        return;

    CheckStop();
    SendOutput();

    std::string packet;
    int wait = 0;

    while (m_attached && m_server->Pop(packet, wait))
    {
        Handle(packet);
        CheckStop();
        wait = m_running ? 0 : k_gdb_burst_ms;
    }
}

void GdbTarget::OnProgramEvent(u8 type)
{
    if (!m_attached)
        return;

    RearmBreakpoints();

    if ((type == DEV_PORT_EVENT_EXITED) && m_running)
    {
        Dev_Program_Info program;
        emu_dev_get_program(&program);
        m_exited = true;
        m_exit_code = program.exit_code;
    }
}

void GdbTarget::OnStateRestored()
{
    if (!m_attached)
        return;

    m_exited = false;
    m_interrupted = false;
    m_output_mark = emu_dev_get_output_count();
    m_target_xml.clear();
    RearmBreakpoints();
}

void GdbTarget::Connect()
{
    ClearBreakpoints();
    m_attached = true;
    m_resume_on_detach = m_wait_program && !emu_is_paused();
    m_running = false;
    m_exited = false;
    m_interrupted = false;
    m_target_xml.clear();
    m_output_mark = emu_dev_get_output_count();
    m_armed_base = GetBase();
    m_holding = m_wait_program;
    m_hold_start = SDL_GetTicks();
}

void GdbTarget::Detach()
{
    if (!m_attached)
        return;

    ClearBreakpoints();
    m_attached = false;
    m_running = false;
    m_holding = false;
    m_mode = GDB_ADDRESS_AUTO;
    m_base_override = false;

    if (m_resume_on_detach && emu_is_debug_idle() && !emu_is_paused())
        emu_debug_continue();
}

bool GdbTarget::IsHolding()
{
    if (!m_holding)
        return false;

    Dev_Program_Info program;
    emu_dev_get_program(&program);
    bool stopped = (program.state == DEV_PORT_PROGRAM_RUNNING) && emu_is_debug_idle();

    if (stopped || (program.state == DEV_PORT_PROGRAM_EXITED) || (SDL_GetTicks() - m_hold_start > k_gdb_hold_ms))
    {
        m_holding = false;
        m_armed_base = GetBase();
        m_output_mark = emu_dev_get_output_count();
    }

    return m_holding;
}

void GdbTarget::Handle(const std::string& packet)
{
    if (packet == GDB_SERVER_INTERRUPT)
    {
        if (Break())
            m_interrupted = true;

        return;
    }

    if (packet.empty())
    {
        Reply("");
        return;
    }

    std::string args = packet.substr(1);

    switch (packet[0])
    {
        case '?':
            Break();
            m_running = false;
            Reply("T05thread:1;");
            break;
        case 'g':
            Reply(ReadRegisters());
            break;
        case 'G':
            Reply(WriteRegisters(0, k_gdb_register_count, args) ? "OK" : "E01");
            break;
        case 'p':
        {
            u32 index = 0;
            Reply(parse_hex(args, index) && (index < (u32)k_gdb_register_count) ? ReadRegister((int)index) : "E01");
            break;
        }
        case 'P':
        {
            size_t equals = args.find('=');
            u32 index = 0;
            bool valid = (equals != std::string::npos) && parse_hex(args.substr(0, equals), index) &&
                index < (u32)k_gdb_register_count && WriteRegisters((int)index, 1, args.substr(equals + 1));
            Reply(valid ? "OK" : "E01");
            break;
        }
        case 'm':
        {
            size_t comma = args.find(',');
            u32 address = 0;
            u32 length = 0;

            if ((comma == std::string::npos) || !parse_hex(args.substr(0, comma), address) ||
                !parse_hex(args.substr(comma + 1), length))
                Reply("E01");
            else
                Reply(ReadMemory(address, length));
            break;
        }
        case 'M':
        case 'X':
        {
            size_t comma = args.find(',');
            size_t colon = args.find(':');
            u32 address = 0;
            u32 length = 0;

            if ((comma == std::string::npos) || (colon == std::string::npos) || !parse_hex(args.substr(0, comma), address) ||
                !parse_hex(args.substr(comma + 1, colon - comma - 1), length))
            {
                Reply("E01");
                break;
            }

            std::vector<u8> data;

            if (packet[0] == 'X')
                data.assign(args.begin() + (long)colon + 1, args.end());
            else if (!parse_hex_bytes(args.substr(colon + 1), &data))
            {
                Reply("E01");
                break;
            }

            if (data.size() > length)
                data.resize(length);

            Reply(data.empty() || WriteMemory(address, data) ? "OK" : "E14");
            break;
        }
        case 'Z':
        case 'z':
            Reply(Breakpoint(packet[0] == 'Z', args));
            break;
        case 'c':
        case 'C':
            Resume(false);
            break;
        case 's':
        case 'S':
            Resume(true);
            break;
        case 'D':
            Reply("OK");
            Detach();
            break;
        case 'k':
            Detach();
            break;
        case 'H':
        case 'T':
            Reply("OK");
            break;
        case 'q':
        case 'Q':
            if (packet == "QStartNoAckMode")
            {
                Reply("OK");
                m_server->SetNoAck(true);
            }
            else
                Reply(Query(packet));
            break;
        case 'v':
            if (packet == "vCont?")
                Reply("vCont;c;C;s;S;t");
            else if (packet.compare(0, 6, "vCont;") == 0)
            {
                char action = packet.size() > 6 ? packet[6] : 'c';

                if ((action == 's') || (action == 'S'))
                    Resume(true);
                else if (action == 't')
                {
                    Break();
                    m_running = true;
                    m_interrupted = true;
                }
                else
                    Resume(false);
            }
            else if (packet.compare(0, 5, "vKill") == 0)
            {
                Reply("OK");
                Detach();
            }
            else
                Reply("");
            break;
        default:
            Reply("");
            break;
    }
}

void GdbTarget::CheckStop()
{
    if (!m_running)
        return;

    if (m_exited)
    {
        u8 code = (u8)m_exit_code;
        SendOutput();
        m_running = false;
        m_exited = false;
        Reply("W" + hex_string(&code, 1, false));
        return;
    }

    if (!emu_is_debug_idle())
        return;

    SendOutput();
    m_running = false;
    Reply(StopReply());
}

void GdbTarget::SendOutput()
{
    if (!m_running)
        return;

    while (true)
    {
        u64 next = m_output_mark;
        std::string text = emu_dev_get_output(m_output_mark, 512, &next);

        if (text.empty())
            break;

        m_output_mark = next;
        Reply("O" + hex_text(text));
    }
}

void GdbTarget::Reply(const std::string& payload)
{
    m_server->Send(payload);
}

std::string GdbTarget::StopReply()
{
    if (m_interrupted)
    {
        m_interrupted = false;
        return "T02thread:1;";
    }

    I386_Breakpoint_Hit hit;
    std::string reason;

    if (m_core->GetI386()->GetBreakpointHit(hit) && (hit.request == I386_HIT_REQUEST_NONE) && !hit.interrupt)
    {
        if (hit.type == I386_BREAKPOINT_EXECUTE)
        {
            reason = "swbreak:;";

            for (size_t i = 0; i < m_breakpoints.size(); i++)
            {
                if (m_breakpoints[i].armed && (m_breakpoints[i].type == 1) && (m_breakpoints[i].linear == hit.address))
                    reason = "hwbreak:;";
            }
        }
        else
        {
            const char* kind = hit.type == I386_BREAKPOINT_WRITE ? "watch" : hit.type == I386_BREAKPOINT_READ ? "rwatch" :
                "awatch";
            reason = std::string(kind) + ":" + hex_number(hit.address - GetBase()) + ";";
        }
    }

    return "T05thread:1;" + reason;
}

std::string GdbTarget::TargetXml()
{
    std::string xml = "<?xml version=\"1.0\"?>\n<!DOCTYPE target SYSTEM \"gdb-target.dtd\">\n<target version=\"1.0\">\n";
    xml += std::string("<architecture>") + (IsCode32() ? "i386" : "i8086") + "</architecture>\n";
    xml += "<feature name=\"org.gnu.gdb.i386.core\">\n";
    xml += "<flags id=\"i386_eflags\" size=\"4\">\n";
    xml += "<field name=\"CF\" start=\"0\" end=\"0\"/><field name=\"\" start=\"1\" end=\"1\"/>\n";
    xml += "<field name=\"PF\" start=\"2\" end=\"2\"/><field name=\"AF\" start=\"4\" end=\"4\"/>\n";
    xml += "<field name=\"ZF\" start=\"6\" end=\"6\"/><field name=\"SF\" start=\"7\" end=\"7\"/>\n";
    xml += "<field name=\"TF\" start=\"8\" end=\"8\"/><field name=\"IF\" start=\"9\" end=\"9\"/>\n";
    xml += "<field name=\"DF\" start=\"10\" end=\"10\"/><field name=\"OF\" start=\"11\" end=\"11\"/>\n";
    xml += "<field name=\"NT\" start=\"14\" end=\"14\"/><field name=\"RF\" start=\"16\" end=\"16\"/>\n";
    xml += "<field name=\"VM\" start=\"17\" end=\"17\"/><field name=\"AC\" start=\"18\" end=\"18\"/>\n";
    xml += "<field name=\"VIF\" start=\"19\" end=\"19\"/><field name=\"VIP\" start=\"20\" end=\"20\"/>\n";
    xml += "<field name=\"ID\" start=\"21\" end=\"21\"/>\n</flags>\n";

    for (int i = 0; i < k_gdb_register_count; i++)
    {
        const Gdb_Register& reg = k_gdb_registers[i];
        xml += std::string("<reg name=\"") + reg.name + "\" bitsize=\"" + std::to_string(reg.size * 8) +
            "\" type=\"" + reg.type + "\"";
        if (i >= 24)
            xml += " group=\"float\"";
        xml += "/>\n";
    }

    xml += "</feature>\n</target>\n";
    return xml;
}

std::string GdbTarget::ReadRegisters()
{
    std::string out;

    for (int i = 0; i < k_gdb_register_count; i++)
        out += ReadRegister(i);

    return out;
}

std::string GdbTarget::ReadRegister(int index)
{
    I386_State* cpu = m_core->GetI386()->GetState();
    X87::X87_State* fpu = m_core->GetX87()->GetState();

    if (index < 8)
        return hex_u32(cpu->registers[index].value);

    if (index == 8)
        return hex_u32(cpu->segments[I386_SEGMENT_CS].base + cpu->eip - GetBase());

    if (index == 9)
        return hex_u32(cpu->eflags);

    if (index < 16)
        return hex_u32(cpu->segments[k_gdb_segments[index - 10]].selector);

    if (k_gdb_registers[index].size == 10)
    {
        int top = (m_core->GetX87()->GetStatusWord() >> 11) & 7;
        const X87::X87_Register& reg = fpu->registers[(top + index - 16) & 7];
        u8 bytes[10];

        write_u64_le(bytes, reg.significand);
        write_u16_le(bytes + 8, reg.sign_exponent);
        return hex_string(bytes, sizeof(bytes), false);
    }

    switch (index)
    {
        case 24: return hex_u32(fpu->control);
        case 25: return hex_u32(m_core->GetX87()->GetStatusWord());
        case 26: return hex_u32(m_core->GetX87()->GetTagWord());
        case 27: return hex_u32(fpu->instruction_selector);
        case 28: return hex_u32(fpu->instruction_offset);
        case 29: return hex_u32(fpu->operand_selector);
        case 30: return hex_u32(fpu->operand_offset);
        default: return hex_u32(fpu->opcode);
    }
}

bool GdbTarget::WriteRegisters(int first, int count, const std::string& hex)
{
    size_t size = 0;
    for (int i = first; i < first + count; i++)
        size += k_gdb_registers[i].size;

    std::vector<u8> data;
    if (hex.size() != size * 2 || !parse_hex_bytes(hex, &data))
        return false;

    const u8* fields[k_gdb_register_count] = {};
    size_t offset = 0;
    for (int i = first; i < first + count; i++)
    {
        fields[i] = &data[offset];
        offset += k_gdb_registers[i].size;
    }

    X87 fpu = *m_core->GetX87();
    if (first + count > 16 && !set_fpu_registers(fpu, fields))
        return false;

    if (first < 16 && !WriteCpuRegisters(fields))
        return false;

    if (first + count > 16)
        *m_core->GetX87()->GetState() = *fpu.GetState();

    return true;
}

bool GdbTarget::WriteCpuRegisters(const u8* const* fields)
{
    I386* cpu = m_core->GetI386();
    I386_State state;
    cpu->CopyState(state);
    bool changed = false;
    bool pc_changed = false;

    for (int i = 0; i < 8; i++)
    {
        if (!fields[i])
            continue;

        u32 value = read_u32_le(fields[i]);
        if (value != state.registers[i].value)
        {
            state.registers[i].value = value;
            changed = true;
        }
    }

    if (fields[9])
    {
        u32 flags = read_u32_le(fields[9]);
        u32 mask = 0x00037FD5U | (cpu->IsI486() ? I386_FLAG_AC : 0);
        if (k_machine_cpus[m_core->GetMachineConfig().cpu].cpuid)
            mask |= I386_FLAG_ID;

        if (((flags ^ state.eflags) & ~mask) != 0)
            return false;

        if (((flags ^ state.eflags) & I386_FLAG_VM) != 0)
        {
            if ((state.cr0 & 1) == 0)
                return false;

            state.execution_mode = (flags & I386_FLAG_VM) ? I386_MODE_VM86 : I386_MODE_PROTECTED;
        }

        pc_changed = flags != state.eflags;
        state.eflags = flags;
    }

    for (int i = 0; i < 6; i++)
    {
        if (!fields[10 + i])
            continue;

        int segment = k_gdb_segments[i];
        u32 selector = read_u32_le(fields[10 + i]);
        if (selector == state.segments[segment].selector)
            continue;

        char reason[GDOX_DEBUG_MEMORY_REASON_SIZE];
        if (!gui_debug_i386_load_segment(state, segment, selector, state.segments[segment], reason, sizeof(reason)))
            return false;

        if (state.execution_mode == I386_MODE_PROTECTED && (selector & 0xFFFC) != 0)
        {
            u16 required = segment == I386_SEGMENT_CS ? I386_SEGMENT_EXECUTABLE :
                segment == I386_SEGMENT_SS ? I386_SEGMENT_WRITABLE : I386_SEGMENT_READABLE;
            if ((state.segments[segment].attributes & required) == 0)
                return false;
        }

        changed = true;
        if (segment == I386_SEGMENT_CS)
            pc_changed = true;
    }

    if (fields[8])
    {
        u32 eip = read_u32_le(fields[8]) + GetBase() - state.segments[I386_SEGMENT_CS].base;
        if (eip != state.eip)
        {
            state.eip = eip;
            state.halted = false;
            pc_changed = true;
        }
    }

    if (!changed && !pc_changed)
        return true;

    state.repeat.active = false;
    if (!cpu->SetState(state))
        return false;

    if (pc_changed)
        emu_debug_pc_changed = true;

    return true;
}

static bool set_fpu_registers(X87& fpu, const u8* const* fields)
{
    X87::X87_State* state = fpu.GetState();
    u16 old_status = state->status;

    for (int i = 24; i < k_gdb_register_count; i++)
    {
        if (!fields[i])
            continue;

        u32 value = read_u32_le(fields[i]);
        if (i != 28 && i != 30 && value > 0xFFFF)
            return false;

        switch (i)
        {
            case 24:
                if ((value & 0xE0C0) != 0x0040)
                    return false;
                state->control = (u16)value;
                break;
            case 25: state->status = (u16)value; break;
            case 26: state->tag = (u16)value; break;
            case 27: state->instruction_selector = (u16)value; break;
            case 28: state->instruction_offset = value; break;
            case 29: state->operand_selector = (u16)value; break;
            case 30: state->operand_offset = value; break;
            case 31:
                if (value > 0x07FF)
                    return false;
                state->opcode = (u16)value;
                break;
        }
    }

    int top = (state->status >> 11) & 7;
    for (int i = 0; i < X87_REGISTER_COUNT; i++)
    {
        if (!fields[16 + i])
            continue;

        X87::X87_Register& reg = state->registers[(top + i) & 7];
        reg.significand = read_u64_le(fields[16 + i]);
        reg.sign_exponent = read_u16_le(fields[16 + i] + 8);
    }

    if (fields[26])
    {
        if (state->tag != fpu.GetTagWord())
            return false;

        for (int i = 0; i < X87_REGISTER_COUNT; i++)
        {
            u16 mask = (u16)(3 << (i * 2));
            if ((state->tag & mask) != mask)
                state->tag &= ~mask;
        }
    }

    if (fields[24] || fields[25])
    {
        const u16 summary_mask = 0x8080;
        u16 summary = (state->status & ~state->control & 0x003F) != 0 ? summary_mask : 0;
        if (((state->status ^ old_status) & summary_mask) != 0 && (state->status & summary_mask) != summary)
            return false;

        state->status = (state->status & ~summary_mask) | summary;
    }

    return true;
}

std::string GdbTarget::ReadMemory(u32 address, u32 length)
{
    length = MIN(length, k_gdb_max_read);

    if (length == 0)
        return "";

    std::vector<u8> data(length);
    std::vector<GDOX_Debug_Memory_Status> status(length);
    GDOX_Debug_Memory_Address source = debug_memory_address(GDOX_DEBUG_MEMORY_LINEAR, GetBase() + address);
    gui_debug_memory_read(source, &data[0], &status[0], length);

    u32 count = 0;

    while ((count < length) && ((status[count] == GDOX_DEBUG_MEMORY_VALID) || (status[count] == GDOX_DEBUG_MEMORY_READ_ONLY)))
        count++;

    return count == 0 ? "E14" : hex_string(&data[0], count, false);
}

bool GdbTarget::WriteMemory(u32 address, const std::vector<u8>& data)
{
    GDOX_Debug_Memory_Address target = debug_memory_address(GDOX_DEBUG_MEMORY_LINEAR, GetBase() + address);
    return gui_debug_memory_write(target, &data[0], (u32)data.size());
}

std::string GdbTarget::Breakpoint(bool insert, const std::string& args)
{
    size_t first = args.find(',');
    size_t second = first == std::string::npos ? std::string::npos : args.find(',', first + 1);
    u32 type = 0;
    u32 address = 0;
    u32 kind = 0;

    if ((second == std::string::npos) || !parse_hex(args.substr(0, first), type) ||
        !parse_hex(args.substr(first + 1, second - first - 1), address) ||
        !parse_hex(args.substr(second + 1, args.find(';') == std::string::npos ? std::string::npos :
        args.find(';') - second - 1), kind) || (type > 4))
        return "E01";

    u32 length = type <= 1 ? 1 : MAX(kind, (u32)1);

    for (size_t i = 0; i < m_breakpoints.size(); i++)
    {
        Gdb_Breakpoint& existing = m_breakpoints[i];

        if ((existing.type != (int)type) || (existing.address != address) || (existing.length != length))
            continue;

        if (!insert)
        {
            DisarmBreakpoint(existing);
            m_breakpoints.erase(m_breakpoints.begin() + (long)i);
        }

        return "OK";
    }

    if (!insert)
        return "OK";

    Gdb_Breakpoint breakpoint;
    breakpoint.type = (int)type;
    breakpoint.address = address;
    breakpoint.length = length;
    breakpoint.linear = 0;
    breakpoint.armed = false;
    ArmBreakpoint(breakpoint);

    if (!breakpoint.armed)
        return "E01";

    m_breakpoints.push_back(breakpoint);
    return "OK";
}

void GdbTarget::ArmBreakpoint(Gdb_Breakpoint& breakpoint)
{
    static const u8 k_types[5] = { I386_BREAKPOINT_EXECUTE, I386_BREAKPOINT_EXECUTE, I386_BREAKPOINT_WRITE,
        I386_BREAKPOINT_READ, I386_BREAKPOINT_READ | I386_BREAKPOINT_WRITE };

    breakpoint.linear = GetBase() + breakpoint.address;
    breakpoint.armed = m_core->GetI386()->AddBreakpoint(breakpoint.linear, breakpoint.linear + breakpoint.length - 1,
        k_types[breakpoint.type], I386_BREAKPOINT_LINEAR);
}

void GdbTarget::DisarmBreakpoint(Gdb_Breakpoint& breakpoint)
{
    static const u8 k_types[5] = { I386_BREAKPOINT_EXECUTE, I386_BREAKPOINT_EXECUTE, I386_BREAKPOINT_WRITE,
        I386_BREAKPOINT_READ, I386_BREAKPOINT_READ | I386_BREAKPOINT_WRITE };

    if (!breakpoint.armed)
        return;

    bool shared = false;

    for (size_t i = 0; i < m_breakpoints.size(); i++)
    {
        const Gdb_Breakpoint& other = m_breakpoints[i];

        if ((&other != &breakpoint) && other.armed && (other.linear == breakpoint.linear) &&
            (other.length == breakpoint.length) && (k_types[other.type] == k_types[breakpoint.type]))
            shared = true;
    }

    if (!shared)
        m_core->GetI386()->RemoveBreakpoint(breakpoint.linear, breakpoint.linear + breakpoint.length - 1,
            k_types[breakpoint.type], I386_BREAKPOINT_LINEAR);

    breakpoint.armed = false;
}

void GdbTarget::RearmBreakpoints()
{
    u32 base = GetBase();

    if (base == m_armed_base)
        return;

    for (size_t i = 0; i < m_breakpoints.size(); i++)
        DisarmBreakpoint(m_breakpoints[i]);

    for (size_t i = 0; i < m_breakpoints.size(); i++)
        ArmBreakpoint(m_breakpoints[i]);

    m_armed_base = base;
}

void GdbTarget::ClearBreakpoints()
{
    for (size_t i = 0; i < m_breakpoints.size(); i++)
        DisarmBreakpoint(m_breakpoints[i]);

    m_breakpoints.clear();
}

std::string GdbTarget::Monitor(const std::string& command)
{
    std::string text;
    std::string name = command.substr(0, command.find(' '));
    std::string argument = command.find(' ') == std::string::npos ? std::string() : command.substr(command.find(' ') + 1);
    Dev_Program_Info program;
    emu_dev_get_program(&program);
    char line[256];

    if (name == "program")
    {
        static const char* const k_states[3] = { "none", "running", "exited" };
        snprintf(line, sizeof(line), "state %s\npath %s\nhost %s\npsp %04X\nentry %04X:%04X\nbase %08X%s\nmode %s\n",
            k_states[program.state % 3], program.dos_path.c_str(), program.host_path.c_str(), program.psp,
            program.entry_cs, program.entry_ip, GetBase(), program.based ? " (reported)" : "",
            m_mode == GDB_ADDRESS_LINEAR ? "linear" : m_mode == GDB_ADDRESS_PROGRAM ? "program" : "auto");
        text = line;

        if (program.state == DEV_PORT_PROGRAM_EXITED)
        {
            snprintf(line, sizeof(line), "exit code %d\n", program.exit_code);
            text += line;
        }

        if (!program.symbol_path.empty())
        {
            snprintf(line, sizeof(line), "symbols %d from %s\n", program.symbol_count, program.symbol_path.c_str());
            text += line;
        }
    }
    else if (name == "mode")
    {
        if (argument == "linear")
            m_mode = GDB_ADDRESS_LINEAR;
        else if (argument == "program")
            m_mode = GDB_ADDRESS_PROGRAM;
        else if (argument == "auto")
            m_mode = GDB_ADDRESS_AUTO;
        else
            return hex_text("mode linear, program or auto\n");

        RearmBreakpoints();
        snprintf(line, sizeof(line), "mode %s, base %08X\n", argument.c_str(), GetBase());
        text = line;
    }
    else if (name == "base")
    {
        u32 base = 0;

        if (argument == "auto")
            m_base_override = false;
        else if (parse_hex_with_prefix(argument, &base))
        {
            m_base_override = true;
            m_base = base;
        }
        else
            return hex_text("base ADDRESS (hex) or auto\n");

        RearmBreakpoints();
        snprintf(line, sizeof(line), "base %08X\n", GetBase());
        text = line;
    }
    else if (name == "relaunch")
        text = emu_dev_relaunch() ? "relaunching the game\n" : "no game is open\n";
    else if (name == "reset")
    {
        m_resume_on_detach = true;
        emu_debug_override_start(true);
        emu_reset();
        emu_debug_clear_start_override();
        text = "reset\n";
    }
    else if (name == "screen")
    {
        json screen = m_adapter->GetTextScreen(false);

        if (screen.contains("error"))
            text = screen["error"].get<std::string>() + "\n";
        else
        {
            for (size_t i = 0; i < screen["lines"].size(); i++)
                text += screen["lines"][i].get<std::string>() + "\n";
        }
    }
    else if (name == "output")
    {
        u64 next = 0;
        text = emu_dev_get_output(0, DEBUG_CONSOLE_SIZE, &next);
    }
    else if (name == "symbols")
    {
        int count = emu_dev_load_program_symbols(argument.c_str());

        if (count < 0)
            snprintf(line, sizeof(line), "unable to read %s\n", argument.c_str());
        else
            snprintf(line, sizeof(line), "%d symbols loaded\n", count);

        text = line;
    }
    else
        text = "Geardox monitor commands:\n"
            "  program          the program GDXDBG started, its base and exit code\n"
            "  mode MODE        linear, program or auto (program once a program runs)\n"
            "  base ADDRESS     program base by hand, auto to follow the program\n"
            "  relaunch         rebuild the game's disk from its folder and run the program again\n"
            "  reset            reset the machine\n"
            "  screen           the text screen\n"
            "  output           the program console\n"
            "  symbols FILE     load program symbols into the Geardox debugger\n";

    return hex_text(text);
}

std::string GdbTarget::Query(const std::string& packet)
{
    if (packet.compare(0, 10, "qSupported") == 0)
        return "PacketSize=4000;qXfer:features:read+;QStartNoAckMode+;swbreak+;hwbreak+;vContSupported+";

    if (packet.compare(0, 30, "qXfer:features:read:target.xml") == 0)
    {
        size_t colon = packet.find(':', 30);
        size_t comma = packet.find(',', colon);
        u32 offset = 0;
        u32 length = 0;

        if ((colon == std::string::npos) || (comma == std::string::npos) ||
            !parse_hex(packet.substr(colon + 1, comma - colon - 1), offset) || !parse_hex(packet.substr(comma + 1), length))
            return "E01";

        if (m_target_xml.empty())
            m_target_xml = TargetXml();

        if (offset >= m_target_xml.size())
            return "l";

        std::string chunk = m_target_xml.substr(offset, length);
        return (offset + chunk.size() >= m_target_xml.size() ? "l" : "m") + chunk;
    }

    if (packet == "qAttached")
        return "1";

    if (packet == "qC")
        return "QC1";

    if (packet == "qfThreadInfo")
        return "m1";

    if (packet == "qsThreadInfo")
        return "l";

    if (packet == "qOffsets")
        return "Text=0;Data=0;Bss=0";

    if (packet.compare(0, 7, "qSymbol") == 0)
        return "OK";

    if (packet.compare(0, 17, "qThreadExtraInfo,") == 0)
        return hex_text("Geardox CPU");

    if (packet.compare(0, 6, "qRcmd,") == 0)
    {
        std::vector<u8> data;

        if (!parse_hex_bytes(packet.substr(6), &data))
            return "E01";

        return Monitor(std::string(data.begin(), data.end()));
    }

    return "";
}

bool GdbTarget::Break()
{
    if (emu_is_debug_idle() || emu_is_paused())
        return false;

    m_resume_on_detach = true;
    emu_debug_break();
    return true;
}

void GdbTarget::Resume(bool step)
{
    m_resume_on_detach = true;
    m_running = true;
    m_interrupted = false;

    if (step)
        emu_debug_step_into();
    else
        emu_debug_continue();
}

u32 GdbTarget::GetBase()
{
    if (m_mode == GDB_ADDRESS_LINEAR)
        return 0;

    if (m_base_override)
        return m_base;

    Dev_Program_Info program;
    emu_dev_get_program(&program);
    return program.state == DEV_PORT_PROGRAM_RUNNING ? program.base : 0;
}

bool GdbTarget::IsCode32()
{
    Dev_Program_Info program;
    emu_dev_get_program(&program);

    if ((m_mode != GDB_ADDRESS_LINEAR) && (program.state == DEV_PORT_PROGRAM_RUNNING))
        return ((program.load_flags & DEV_PORT_LOAD_COFF) != 0) || (program.based && (program.code_size == 32));

    I386_State* cpu = m_core->GetI386()->GetState();
    return (cpu->execution_mode == I386_MODE_PROTECTED) &&
        ((cpu->segments[I386_SEGMENT_CS].attributes & I386_SEGMENT_DEFAULT_32) != 0);
}

static std::string hex_u32(u32 value)
{
    u8 bytes[4];
    write_u32_le(bytes, value);
    return hex_string(bytes, 4, false);
}

static std::string hex_text(const std::string& text)
{
    return hex_string((const u8*)text.data(), text.size(), false);
}

static std::string hex_number(u32 value)
{
    char text[16];
    snprintf(text, sizeof(text), "%x", value);
    return text;
}

static bool parse_hex(const std::string& text, u32& value)
{
    return parse_hex_string(text.c_str(), text.size(), &value);
}
