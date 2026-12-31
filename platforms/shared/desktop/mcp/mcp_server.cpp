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

#include "mcp_server.h"
#include "../utils.h"
#include <sstream>
#include <iomanip>
#include <fstream>
#include <stdlib.h>
#include <ctype.h>
#include "common/log.h"

bool g_mcp_router_enabled = false;
bool g_mcp_pretty_json = false;

static std::string mcp_result_text(const json& result)
{
    return result.dump(g_mcp_pretty_json ? 2 : -1, ' ', false, json::error_handler_t::replace);
}

static bool parse_trace_filter(const std::string& filter, u32* flags, u32* event_filters)
{
    std::string group = filter + ".";
    bool found = false;

    for (int i = 0; i < k_mcp_trace_filter_count; i++)
    {
        const McpTraceFilter& trace_filter = k_mcp_trace_filters[i];
        std::string name = trace_filter.name;

        if ((filter != name) && (name.compare(0, group.size(), group) != 0))
            continue;

        *flags = SET_BIT(*flags, trace_filter.type);
        event_filters[trace_filter.type] |= trace_filter.mask;
        found = true;
    }

    return found;
}

#define MCP_ADDRESS_DESCRIPTION "Linear hex, SR:offset or SSSS:offset."

void McpServer::ReaderLoop()
{
    while (m_running.load())
    {
        std::string line;

        if (m_transport->recv(line))
        {
            if (!line.empty())
            {
                HandleLine(line);
            }
        }
        else
        {
            m_running.store(false);
            m_responseQueue.Stop();
            break;
        }
    }
}

void McpServer::Run()
{
    while (m_running.load())
    {
        DebugResponse* resp = m_responseQueue.WaitAndPop();

        if (resp == NULL)
            break;

        if (resp->isError)
        {
            SendError(resp->requestId, resp->errorCode, resp->errorMessage);
        }
        else
        {
            json mcpResult;
            mcpResult["content"] = json::array();

            if (resp->result.contains("__mcp_image") && resp->result["__mcp_image"] == true)
            {
                mcpResult["content"].push_back({
                    {"type", "image"},
                    {"data", resp->result["data"]},
                    {"mimeType", resp->result["mimeType"]}
                });
            }
            else
            {
                if (resp->result.contains("__mcp_audio"))
                {
                    mcpResult["content"].push_back(std::move(resp->result["__mcp_audio"]));
                    resp->result.erase("__mcp_audio");
                }
                mcpResult["content"].push_back({
                    {"type", "text"},
                    {"text", mcp_result_text(resp->result)}
                });
            }

            json response;
            response["jsonrpc"] = "2.0";
            response["id"] = resp->requestId;
            mcpResult["isError"] = resp->isToolError;
            response["result"] = mcpResult;

            SendResponse(response);
        }

        SafeDelete(resp);
        m_commandQueue.Complete();
    }
}

void McpServer::HandleLine(const std::string& line)
{
    json request;

    if (!json::accept(line))
    {
        if (!m_transport->validate_protocol_version(""))
            return;

        SendError(json(), MCP_ERROR_PARSE, "Parse error: Invalid JSON");
        return;
    }

    request = json::parse(line);

    if (!request.is_object())
    {
        if (!m_transport->validate_protocol_version(""))
            return;

        SendError(json(), MCP_ERROR_INVALID_REQUEST, "Invalid Request: expected an object");
        return;
    }

    std::string method;

    if (request.contains("method") && request["method"].is_string())
        method = request["method"];

    if (!m_transport->validate_protocol_version(method))
        return;

    bool is_notification = !request.contains("id");

    if (request.contains("id") && !request["id"].is_string() &&
        !request["id"].is_number_integer() && !request["id"].is_number_unsigned())
    {
        RejectOrSendError(is_notification, json(), MCP_ERROR_INVALID_REQUEST, "Invalid Request: id must be a string or integer");
        return;
    }

    json request_id = request.contains("id") ? request["id"] : json();

    if (!request.contains("jsonrpc") || request["jsonrpc"] != "2.0")
    {
        RejectOrSendError(is_notification, json(), MCP_ERROR_INVALID_REQUEST,
            "Invalid Request: missing or invalid jsonrpc version");
        return;
    }

    if (!request.contains("method") || !request["method"].is_string())
    {
        RejectOrSendError(is_notification, json(), MCP_ERROR_INVALID_REQUEST, "Invalid Request: missing method");
        return;
    }

    method = request["method"];

    if (request.contains("params") && !request["params"].is_object())
    {
        RejectOrSendError(is_notification, request_id, MCP_ERROR_INVALID_PARAMS, "Invalid params: expected an object");
        return;
    }

    if (method == "initialize" && is_notification)
    {
        RejectOrSendError(is_notification, json(), MCP_ERROR_INVALID_REQUEST, "Initialize must be a request");
        return;
    }

    if (!m_initialized && method != "initialize" && method != "ping")
    {
        RejectOrSendError(is_notification, request_id, MCP_ERROR_INVALID_REQUEST, "Server not initialized");
        return;
    }

    if (is_notification)
    {
        m_transport->acknowledge_notification();
        return;
    }

    if (method == "initialize")
    {
        HandleInitialize(request);
    }
    else if (method == "ping")
    {
        json response;
        response["jsonrpc"] = "2.0";
        response["id"] = request_id;
        response["result"] = json::object();
        SendResponse(response);
    }
    else if (method == "tools/list")
    {
        HandleToolsList(request);
    }
    else if (method == "tools/call")
    {
        HandleToolsCall(request);
    }
    else if (method == "resources/list")
    {
        HandleResourcesList(request);
    }
    else if (method == "resources/templates/list")
    {
        HandleResourceTemplatesList(request);
    }
    else if (method == "resources/read")
    {
        HandleResourcesRead(request);
    }
    else
    {
        SendError(request_id, MCP_ERROR_METHOD_NOT_FOUND, "Method not found: " + method);
    }
}

static bool ValidateInitializeParams(const json& params, std::string& error)
{
    if (!params.contains("protocolVersion"))
    {
        error = "Missing required parameter 'protocolVersion'";
        return false;
    }

    if (!params["protocolVersion"].is_string())
    {
        error = "Parameter 'protocolVersion' must be a string";
        return false;
    }

    if (!params.contains("capabilities"))
    {
        error = "Missing required parameter 'capabilities'";
        return false;
    }

    if (!params["capabilities"].is_object())
    {
        error = "Parameter 'capabilities' must be an object";
        return false;
    }

    if (!params.contains("clientInfo"))
    {
        error = "Missing required parameter 'clientInfo'";
        return false;
    }

    if (!params["clientInfo"].is_object())
    {
        error = "Parameter 'clientInfo' must be an object";
        return false;
    }

    const json& client_info = params["clientInfo"];

    if (!client_info.contains("name"))
    {
        error = "Missing required parameter 'clientInfo.name'";
        return false;
    }

    if (!client_info["name"].is_string())
    {
        error = "Parameter 'clientInfo.name' must be a string";
        return false;
    }

    if (!client_info.contains("version"))
    {
        error = "Missing required parameter 'clientInfo.version'";
        return false;
    }

    if (!client_info["version"].is_string())
    {
        error = "Parameter 'clientInfo.version' must be a string";
        return false;
    }

    return true;
}

void McpServer::HandleInitialize(const json& request)
{
    const json& id = request["id"];

    if (!request.contains("params"))
    {
        SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: missing params");
        return;
    }

    std::string validation_error;

    if (!ValidateInitializeParams(request["params"], validation_error))
    {
        SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: " + validation_error);
        return;
    }

    std::string protocolVersion = MCP_PROTOCOL_VERSION;

    json response;
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["result"] = {
        {"protocolVersion", protocolVersion},
        {"capabilities", {
            {"tools", json::object()},
            {"resources", json::object()}
        }},
        {"serverInfo", {
            {"name", "geardox-mcp-server"},
            {"title", GDOX_TITLE " MCP Server"},
            {"description", "Debug/control " GDOX_TITLE " MS-DOS PC: execution, breakpoints, memory, Intel 80386 CPU, "
                "descriptor tables, paging, disassembly, symbols, call stack, trace logger, profiler, DOS programs, system, "
                "network, video, 3dfx Voodoo, audio, CD-ROM, floppy and hard disk hardware, media, save states, rewind, "
                "input, keyboard, screenshots, audio samples, video recording."},
            {"version", GDOX_VERSION}
        }}
    };

    response["result"]["instructions"] =
        "Use this server for MS-DOS PC game and software debugging, reverse engineering, ROM hacking, translation, "
        "memory inspection, Intel 80386 debugging in real, protected and VM86 mode, execute, data, I/O and interrupt "
        "breakpoints, disassembly, symbols, trace logging, profiling, running DOS programs through GDXDBG, inspecting "
        "the video, 3dfx Voodoo, audio, network, CD-ROM, floppy, hard disk and system hardware, save states, rewind, "
        "mouse, joystick and keyboard input, screenshots, audio samples, and video recording. "
        "Addresses take linear hex (1234ABCD, 0x1234ABCD, $1234ABCD), SR:offset with a segment register (CS:1234) or "
        "SSSS:offset with a selector or real-mode segment (0008:00001234).";

    if (g_mcp_router_enabled)
    {
        response["result"]["instructions"] =
            response["result"]["instructions"].get<std::string>() +
            " The tool router is enabled: common tools are called directly; find the others with search_tools and "
            "call them through execute_tool.";
    }

    m_initialized = true;
    m_transport->set_protocol_version(protocolVersion);
    SendResponse(response);
}

struct McpToolHints
{
    bool read_only;
    bool destructive;
    bool idempotent;
    bool open_world;
};

static const McpToolHints k_mcp_tool_read = { true, false, true, false };
static const McpToolHints k_mcp_tool_read_world = { true, false, true, true };
static const McpToolHints k_mcp_tool_destructive = { false, true, false, false };
static const McpToolHints k_mcp_tool_destructive_idempotent = { false, true, true, false };
static const McpToolHints k_mcp_tool_destructive_world = { false, true, false, true };
static const McpToolHints k_mcp_tool_destructive_idempotent_world = { false, true, true, true };
static const McpToolHints k_mcp_tool_write = { false, false, false, false };
static const McpToolHints k_mcp_tool_write_idempotent = { false, false, true, false };
static const McpToolHints k_mcp_tool_write_world = { false, false, false, true };
static const McpToolHints k_mcp_tool_write_idempotent_world = { false, false, true, true };

static json make_tool(const std::string& name, const std::string& title, const std::string& description,
    const McpToolHints& hints, const json& schema)
{
    return {
        {"name", name},
        {"title", title},
        {"description", description},
        {"annotations", {{"readOnlyHint", hints.read_only}, {"destructiveHint", hints.destructive},
            {"idempotentHint", hints.idempotent}, {"openWorldHint", hints.open_world}}},
        {"inputSchema", schema}
    };
}

static json empty_schema()
{
    return {
        {"type", "object"},
        {"properties", json::object()},
        {"additionalProperties", false}
    };
}

json McpServer::BuildToolList()
{
    json tools = json::array();

    // Execution control tools
    tools.push_back(make_tool("debug_pause", "Debug Pause",
        "Pause at the current instruction and enter the debugger.", k_mcp_tool_destructive_idempotent, empty_schema()));

    tools.push_back(make_tool("debug_continue", "Debug Continue",
        "Resume execution from a pause or breakpoint.", k_mcp_tool_destructive_idempotent, empty_schema()));

    tools.push_back(make_tool("debug_step_into", "Debug Step Into",
        "Step one instruction, entering calls and interrupts; a REP instruction runs all its elements. Answers at "
        "once; poll debug_get_status.", k_mcp_tool_destructive, empty_schema()));

    tools.push_back(make_tool("debug_step_over", "Debug Step Over",
        "Step one instruction, running through CALLs, INT n handlers and IRQs. Answers at once; poll "
        "debug_get_status, and debug_pause stops a call that doesn't return.", k_mcp_tool_destructive, empty_schema()));

    tools.push_back(make_tool("debug_step_out", "Debug Step Out",
        "Run until the current subroutine or interrupt handler returns; with an empty call stack it steps "
        "one instruction. Answers at once; poll debug_get_status, and debug_pause stops a routine that doesn't "
        "return.", k_mcp_tool_destructive, empty_schema()));

    tools.push_back(make_tool("debug_step_frame", "Debug Step Frame",
        "Run frames with breakpoints active, then pause. By default it answers when they finish or a "
        "breakpoint stops them, with the debug_get_status fields, frames run and breakpoint_hit.",
        k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"frames", {
                    {"type", "integer"},
                    {"description", "Default 1, at most 1800 when waiting."},
                    {"minimum", 1},
                    {"maximum", 216000}
                }},
                {"wait", {
                    {"type", "boolean"},
                    {"description", "Default true. false answers at once; poll debug_get_status or debug_pause."}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("debug_reset", "Debug Reset",
        "Reset the PC; boot picks the boot device for this reset.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"boot", {
                    {"type", "string"},
                    {"description", "Boot device: a floppy drive, the hard disks or the CD-ROM."},
                    {"enum", json::array({"floppy1", "floppy2", "hard_disk", "cdrom"})}
                }},
                {"stop_at_start", {{"type", "boolean"}, {"description", "Stop before the first instruction, in the debugger when it is on; the answer's paused tells. Default: the Start Paused setting."}}}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("debug_get_status", "Debug Get Status",
        "Read the debugger state: paused, breakpoint hit, linear and logical PC, CPU mode, halted, media "
        "and frames run since reset.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("debug_run_to_cursor", "Debug Run To Cursor",
        "Run until the CPU reaches an address.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"address", {
                    {"type", "string"},
                    {"description", MCP_ADDRESS_DESCRIPTION}
                }}
            }},
            {"required", json::array({"address"})}
        }));

    tools.push_back(make_tool("pause_emulation", "Pause Emulation",
        "Pause or resume the game without the debugger, for example while showing an overlay. Omit paused to query. For "
        "debugging use debug_pause and debug_continue.", k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"paused", {
                    {"type", "boolean"},
                    {"description", "true pauses, false resumes. A stopped debugger stays stopped."}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("toggle_fast_forward", "Toggle Fast Forward",
        "Turn fast forward on or off, optionally setting its speed.", k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"enabled", {
                    {"type", "boolean"},
                    {"description", "true turns it on."}
                }},
                {"speed", {
                    {"type", "integer"},
                    {"description", "0=1.5x, 1=2x, 2=2.5x, 3=3x, 4=unlimited. Omit to keep the current speed."},
                    {"minimum", 0},
                    {"maximum", 4}
                }}
            }},
            {"required", json::array({"enabled"})}
        }));

    // Breakpoint tools
    tools.push_back(make_tool("breakpoints", "Breakpoints",
        "Manage breakpoints: set adds or updates one, remove deletes it, list shows them all, disable_all and "
        "enable_all turn them all off or back on, each keeping its own enabled state. An address breakpoint takes "
        "address, a range with end_address: execute stops before the instruction, read, write and access after it; "
        "linear and physical match CPU data accesses, physical (and linear without paging) also DMA, io matches "
        "IN/OUT/INS/OUTS; descriptor table, TSS and page table accesses don't trigger. An interrupt breakpoint takes "
        "vector, or irq for a line the PIC delivers wherever the program moves its vectors, and stops before the "
        "handler's first instruction.", k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"action", {
                    {"type", "string"},
                    {"enum", json::array({"set", "remove", "list", "disable_all", "enable_all"})}
                }},
                {"address", {
                    {"type", "string"},
                    {"description", "Address or range start. linear: linear hex, SR:offset or SSSS:offset; physical and "
                        "io: hex address or port."}
                }},
                {"end_address", {
                    {"type", "string"},
                    {"description", "Range end, inclusive, in the same form."}
                }},
                {"type", {
                    {"type", "string"},
                    {"description", "Default execute for linear, read for physical and io; access is read or write."},
                    {"enum", json::array({"execute", "read", "write", "access"})}
                }},
                {"space", {
                    {"type", "string"},
                    {"description", "Default linear."},
                    {"enum", json::array({"linear", "physical", "io"})}
                }},
                {"vector", {
                    {"type", "integer"},
                    {"description", "Vector 0-255 (exceptions 0-31, BIOS IRQs at 08h-0Fh and 70h-77h)."},
                    {"minimum", 0},
                    {"maximum", 255}
                }},
                {"source", {
                    {"type", "string"},
                    {"enum", json::array({"any", "exception", "hardware", "software"})},
                    {"description", "With vector: what raised it, hardware for a PIC IRQ, software for INT n. Default any."}
                }},
                {"irq", {
                    {"type", "integer"},
                    {"minimum", 0},
                    {"maximum", 15},
                    {"description", "IRQ line: 0 timer, 1 keyboard, 4 COM1, 5 or 7 sound card, 6 floppy, 12 PS/2 mouse, 13 "
                        "FPU, 14 and 15 IDE."}
                }},
                {"enabled", {
                    {"type", "boolean"},
                    {"description", "set: false keeps it in the list, disabled. Default true."}
                }}
            }},
            {"required", json::array({"action"})}
        }));

    // Memory tools
    json memory_area = {
        {"type", "integer"},
        {"description", "Area ID: 0 LINEAR, 1 PHYSICAL, 2 I/O PORTS, others from list_memory_areas."}
    };

    json bookmark_action = {
        {"type", "string"},
        {"enum", json::array({"add", "remove", "list"})}
    };

    json memory_offset = {
        {"type", "string"},
        {"description", "Hex offset in the area, for add and remove."}
    };

    tools.push_back(make_tool("list_memory_areas", "List Memory Areas",
        "List memory areas with IDs, sizes, flags and descriptions: LINEAR and PHYSICAL spaces, I/O PORTS "
        "(side-effect free reads), RAM, the BIOS, CMOS, CPU windows and media images.", k_mcp_tool_read,
        empty_schema()));

    tools.push_back(make_tool("read_memory", "Read Memory",
        "Read bytes from a memory area. Unmapped bytes read as ??.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"area", memory_area},
                {"offset", {
                    {"type", "string"},
                    {"description", "Hex offset; LINEAR also takes SR:offset or SSSS:offset."}
                }},
                {"size", {
                    {"type", "integer"},
                    {"description", "Bytes, 1-65536."}
                }}
            }},
            {"required", json::array({"area", "offset", "size"})}
        }));

    tools.push_back(make_tool("write_memory", "Write Memory",
        "Write hex bytes to a memory area, repeated to fill a range with repeat. ROMs and I/O PORTS are "
        "read-only; write_io_port writes a port.", k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"area", memory_area},
                {"offset", {
                    {"type", "string"},
                    {"description", "Hex offset; LINEAR also takes SR:offset or SSSS:offset."}
                }},
                {"bytes", {
                    {"type", "string"},
                    {"description", "Hex bytes, spaces optional, e.g. 'B8 00 4C CD 21'."}
                }},
                {"repeat", {
                    {"type", "integer"},
                    {"description", "Times bytes is written back to back. Default 1, at most 1 MB in total."},
                    {"minimum", 1},
                    {"maximum", 1048576}
                }}
            }},
            {"required", json::array({"area", "offset", "bytes"})}
        }));

    tools.push_back(make_tool("write_io_port", "Write I/O Port",
        "Write an I/O port as an OUT instruction does, between instructions: the device acts on it and the "
        "io.writes trace logs it; breakpoints don't stop it. Reading the I/O PORTS area doesn't touch devices.",
        k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"port", {
                    {"type", "string"},
                    {"description", "Hex port, 0-FFFF, e.g. '388'."}
                }},
                {"value", {
                    {"type", "string"},
                    {"description", "Hex value that fits size."}
                }},
                {"size", {
                    {"type", "integer"},
                    {"description", "Bits, as OUT DX,AL, AX or EAX. Default 8."},
                    {"enum", {8, 16, 32}}
                }}
            }},
            {"required", json::array({"port", "value"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("translate_address", "Translate Address",
        "Translate an address through segmentation and paging: linear, PDE and PTE, physical, bus and "
        "memory region, or why it fails.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"address", {
                    {"type", "string"},
                    {"description", MCP_ADDRESS_DESCRIPTION}
                }}
            }},
            {"required", json::array({"address"})}
        }));

    tools.push_back(make_tool("memory_selection", "Memory Selection",
        "Read the Memory Workspace selection in an area, or select a range with start_address and end_address.",
        k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"area", memory_area},
                {"start_address", {
                    {"type", "string"},
                    {"description", "Start hex offset."}
                }},
                {"end_address", {
                    {"type", "string"},
                    {"description", "End hex offset, inclusive."}
                }}
            }},
            {"required", json::array({"area"})}
        }));

    tools.push_back(make_tool("memory_bookmarks", "Memory Bookmarks",
        "Add, remove or list the memory bookmarks of an area.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"action", bookmark_action},
                {"area", memory_area},
                {"address", memory_offset},
                {"name", {
                    {"type", "string"},
                    {"description", "Optional name, for add."}
                }}
            }},
            {"required", json::array({"action", "area"})}
        }));

    tools.push_back(make_tool("memory_watches", "Memory Watches",
        "Add, remove or list the memory watches of an area; list reads their values. freeze holds the value "
        "read when the watch is added, written back every frame like a cheat, until it's removed.",
        k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"action", bookmark_action},
                {"area", memory_area},
                {"address", memory_offset},
                {"notes", {
                    {"type", "string"},
                    {"description", "Optional notes, for add."}
                }},
                {"size", {
                    {"type", "integer"},
                    {"description", "Bits, little endian, for add. Default 8."},
                    {"enum", {8, 16, 32, 64}}
                }},
                {"freeze", {
                    {"type", "boolean"},
                    {"description", "For add: hold the current value. Default false."}
                }}
            }},
            {"required", json::array({"action", "area"})}
        }));

    tools.push_back(make_tool("memory_search_capture", "Memory Search Capture",
        "Snapshot a memory area, or part of it, for memory_search.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"area", memory_area},
                {"start", {
                    {"type", "string"},
                    {"description", "Hex start offset. Default 0; needed with size above 64 MB."}
                }},
                {"size", {
                    {"type", "string"},
                    {"description", "Hex byte count, at most 4000000. Default to the area end."}
                }},
                {"width", {
                    {"type", "integer"},
                    {"description", "Bits of the aligned little-endian values. Default 8."},
                    {"enum", {8, 16, 32}}
                }}
            }},
            {"required", json::array({"area"})}
        }));

    tools.push_back(make_tool("memory_search", "Memory Search",
        "Filter the captured values against the previous snapshot, a value, or the value at an offset.",
        k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"area", memory_area},
                {"operator", {
                    {"type", "string"},
                    {"enum", json::array({"<", ">", "==", "!=", "<=", ">="})}
                }},
                {"compare_type", {
                    {"type", "string"},
                    {"enum", json::array({"previous", "value", "address"})}
                }},
                {"compare_value", {
                    {"type", "integer"},
                    {"description", "Value, or area offset for address."}
                }},
                {"data_type", {
                    {"type", "string"},
                    {"description", "Default unsigned."},
                    {"enum", json::array({"unsigned", "signed", "hex"})}
                }}
            }},
            {"required", json::array({"area", "operator", "compare_type"})}
        }));

    tools.push_back(make_tool("memory_find", "Find Bytes or Text in Memory",
        "Find hex bytes or text in a memory area; returns offsets.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"area", memory_area},
                {"hex_bytes", {
                    {"type", "string"},
                    {"description", "Hex bytes, e.g. '66B8FF00'. Give hex_bytes or text."},
                    {"minLength", 1}
                }},
                {"text", {
                    {"type", "string"},
                    {"description", "Text, byte for byte."},
                    {"minLength", 1}
                }},
                {"case_sensitive", {
                    {"type", "boolean"},
                    {"description", "For text; false folds ASCII letters. Default true."}
                }},
                {"start", {
                    {"type", "string"},
                    {"description", "Hex start offset; needed with size above 64 MB."}
                }},
                {"size", {
                    {"type", "string"},
                    {"description", "Hex byte count. Default to the area end."}
                }}
            }},
            {"required", json::array({"area"})},
            {"oneOf", json::array({
                {{"required", json::array({"hex_bytes"})}},
                {{"required", json::array({"text"})}}
            })},
            {"additionalProperties", false}
        }));

    // CPU tools
    tools.push_back(make_tool("get_i386_status", "Get Intel 80386 Status",
        "Read the CPU: general, segment, control, debug and test registers, EFLAGS, CS:EIP with linear and "
        "physical PC, mode, CPL, IOPL, last exception and GDTR/IDTR/LDTR/TR; the TSC and MSRs on a Pentium; the x87 "
        "when fitted.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_i386_descriptors", "Get i386 Descriptors",
        "Decode GDT, LDT or IDT entries, with gate targets and symbols; in real and VM86 mode the IDT is "
        "the IVT.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"table", {
                    {"type", "string"},
                    {"enum", json::array({"gdt", "ldt", "idt"})}
                }},
                {"start", {
                    {"type", "integer"},
                    {"description", "First entry. Default 0."},
                    {"minimum", 0}
                }},
                {"count", {
                    {"type", "integer"},
                    {"description", "Entries. Default 64."},
                    {"minimum", 1},
                    {"maximum", 256}
                }}
            }},
            {"required", json::array({"table"})}
        }));

    tools.push_back(make_tool("get_page_directory", "Get Page Directory",
        "List the present page-directory entries, or the present pages of one page table, with linear "
        "and physical addresses and flags.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"index", {
                    {"type", "integer"},
                    {"description", "Directory entry whose page table to list; omit for the directory."},
                    {"minimum", 0},
                    {"maximum", 1023}
                }}
            }}
        }));

    tools.push_back(make_tool("write_i386_register", "Write Intel 80386 Register",
        "Write a CPU register. Segment registers load like the CPU does, failing on an invalid "
        "descriptor; LDTR and TR load from the GDT like LLDT and LTR.", k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"name", {
                    {"type", "string"},
                    {"description", "EAX, EBX, ECX, EDX, ESI, EDI, EBP, ESP, EIP, EFLAGS, CR0, CR2, CR3, CR4 (Pentium), "
                        "DR0-DR7, TR3-TR5 (486), TR6, TR7, CS, DS, ES, FS, GS, SS, LDTR, TR, GDTR_BASE, GDTR_LIMIT, "
                        "IDTR_BASE or IDTR_LIMIT."}
                }},
                {"value", {
                    {"type", "string"},
                    {"description", "Hex value."}
                }}
            }},
            {"required", json::array({"name", "value"})}
        }));

    // Disassembly tools
    tools.push_back(make_tool("get_disassembly", "Get Disassembly",
        "Disassemble current memory in Intel syntax: addresses, bytes, prefixes, mnemonic and operands. Give "
        "end_address or count, not both.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"start_address", {
                    {"type", "string"},
                    {"description", MCP_ADDRESS_DESCRIPTION " Default the current instruction. A segment decodes in it."}
                }},
                {"end_address", {
                    {"type", "string"},
                    {"description", "Last byte, inclusive; at most 0x10000 bytes on. An instruction past it is left out."}
                }},
                {"count", {
                    {"type", "integer"},
                    {"description", "Instructions, instead of end_address."},
                    {"minimum", 1},
                    {"maximum", 1000}
                }},
                {"code_size", {
                    {"type", "string"},
                    {"description", "Default auto, from the current CS."},
                    {"enum", json::array({"auto", "16", "32"})}
                }},
                {"resolve_symbols", {
                    {"type", "boolean"},
                    {"description", "Add symbols. Default false."}
                }},
                {"detailed", {
                    {"type", "boolean"},
                    {"description", "Add control flow and targets, port names for IN/OUT, vector names for INT and, at "
                        "the current instruction, the BIOS or DOS function in AX. Default false."}
                }}
            }}
        }));

    tools.push_back(make_tool("get_call_stack", "Get Call Stack",
        "List the call stack: calls, interrupts and exceptions with source, destination and return "
        "addresses and symbols.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("disassembler_bookmarks", "Disassembler Bookmarks",
        "Add, remove or list disassembler bookmarks.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"action", bookmark_action},
                {"address", {
                    {"type", "string"},
                    {"description", MCP_ADDRESS_DESCRIPTION " For add and remove."}
                }},
                {"name", {
                    {"type", "string"},
                    {"description", "Optional name, for add."}
                }}
            }},
            {"required", json::array({"action"})}
        }));

    // Symbol tools
    tools.push_back(make_tool("symbols", "Symbols",
        "Manage symbols: add sets or renames a user symbol, which wins over automatic labels; remove deletes the "
        "one at address; list pages through user symbols and automatic labels (total and has_more tell what is left), "
        "or looks up an exact name or an address; load reads user symbols from a file: 'ADDRESS NAME', 'NAME = "
        "ADDRESS' or EQU, GNU nm output, GNU ld or NASM maps, ; and # starting comments, with linear hex or "
        "SSSS:OOOOOOOO addresses. With program they are the running program's, dropped when it exits: SSSS:OOOO from "
        "its load segment (TLINK, LINK and WLINK maps too), plain ones from its base.",
        k_mcp_tool_destructive_idempotent_world,
        {
            {"type", "object"},
            {"properties", {
                {"action", {
                    {"type", "string"},
                    {"enum", json::array({"add", "remove", "list", "load"})}
                }},
                {"address", {
                    {"type", "string"},
                    {"description", MCP_ADDRESS_DESCRIPTION}
                }},
                {"name", {
                    {"type", "string"},
                    {"description", "add: letters, digits, _ . @ ? $, not starting with a digit. list: exact name, every "
                        "match."}
                }},
                {"filter", {
                    {"type", "string"},
                    {"description", "list: case-insensitive part of the name."}
                }},
                {"start", {
                    {"type", "integer"},
                    {"minimum", 0},
                    {"description", "list: first symbol. Default 0."}
                }},
                {"count", {
                    {"type", "integer"},
                    {"minimum", 1},
                    {"maximum", 1000},
                    {"description", "list: symbols per page. Default 200."}
                }},
                {"file_path", {
                    {"type", "string"},
                    {"description", "load: absolute path."}
                }},
                {"program", {
                    {"type", "boolean"},
                    {"description", "load: the running program's symbols, rebased to where DOS loaded it. Default false."}
                }}
            }},
            {"required", json::array({"action"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("run_program", "Run Program",
        "Rebuild the open game's disk from its folder, boot and run a program through GDXDBG, which reports "
        "where DOS loaded it, its console output and its exit code. The game descriptor's program and arguments by "
        "default. Returns at once: poll get_program_status.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"command", {{"type", "string"}, {"description", "Program and arguments, relative to the game's folder, e.g. 'BUILD\\TEST.EXE -v'. Default: the descriptor's."}}},
                {"stop_at_entry", {{"type", "boolean"}, {"description", "Stop in the debugger at the program's first instruction (for a DJGPP program with gdxdbg.c, when it reports its base). Default false."}}}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("relaunch_game", "Relaunch Game",
        "Rebuild the open game's disk from its folder and run the same program again, keeping the debugger's breakpoints. Use it after a host rebuild.",
        k_mcp_tool_destructive, empty_schema()));

    tools.push_back(make_tool("get_program_status", "Get Program Status",
        "State of the program GDXDBG runs (none, running, exited): DOS and host path, PSP, entry, load "
        "segment, base (and whether the program reported it), symbol file, exit code and termination, and the "
        "program console's size.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_program_output", "Get Program Output",
        "Read the program console: DOS console output mirrored by GDXDBG, port E9h and gdx_printf. Pass the "
        "previous answer's next as since to read only what is new.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"since", {{"type", "integer"}, {"description", "Characters written before this count are skipped. Default 0."}}},
                {"max_bytes", {{"type", "integer"}, {"description", "1-65536. Default 16384."}}}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("get_dos_status", "Get DOS Status",
        "Read DOS's state without calling it, once GDXDBG has run: DOS version, InDOS flag, the memory "
        "control block chain with owners, free conventional memory and the running program's PSP.", k_mcp_tool_read,
        empty_schema()));

    // System hardware tools
    tools.push_back(make_tool("get_pic_status", "Get PIC Status",
        "Read both 8259A PICs: per IRQ source, level, request, in-service, mask and vector, and each "
        "PIC's decoded ICWs and modes.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_pit_status", "Get PIT Status",
        "Read the 8254: the three counters with gate, mode, reload, count, OUT, null count and period, "
        "and the speaker and refresh toggle bits of port 0061.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_dma_status", "Get DMA Status",
        "Read the two 8237 DMA controllers and their eight channels: device, mode, page, addresses and "
        "counts.",
        k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_system_status", "Get System Status",
        "Read the machine configuration (model, CPU, clock, RAM, FPU, video card, drives) with where each "
        "setting came from and warnings, the board state (A20, port 0061, NMI mask, POST code, turbo and the "
        "effective clock) and the built-in BIOS.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_rtc_status", "Get RTC Status",
        "Read the MC146818 clock: date, time, modes, alarm, periodic rate, interrupt enables and flags, "
        "and the registers.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_keyboard_status", "Get Keyboard Status",
        "Read the 8042 keyboard controller and the MF2 keyboard: status, command byte, ports, output buffer, "
        "A20, scan code set, LEDs, typematic, queued bytes and held keys.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_serial_status", "Get Serial Status",
        "Read the 16550A serial ports COM1 (03F8, IRQ 4) and COM2 (02F8, IRQ 3): what is attached, baud, "
        "registers with their bits decoded and FIFOs.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_network_status", "Get Network Status",
        "Read the NE2000 network card and its session: port, IRQ, address, the DP8390's registers with their "
        "bits decoded, receive ring, counters and the last frames sent and received.", k_mcp_tool_read,
        empty_schema()));

    tools.push_back(make_tool("get_parallel_status", "Get Parallel Status",
        "Read the printer port at 0378 (IRQ 7): data latch, status (7F with nothing attached) and control, with the "
        "bits decoded, and the Disney Sound Source when it is attached. A Hercules card adds its own port at 03BC in "
        "video_card_port.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_bios_log", "Get BIOS Log",
        "Read what the BIOS wrote to the debug console at port 0402: SeaBIOS's POST messages since power "
        "on, the last bytes when max_bytes is given.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"max_bytes", {{"type", "integer"}, {"description", "Last bytes to return, 1-65536. Default 65536."}}}
            }},
            {"additionalProperties", false}
        }));

    // Video tools
    tools.push_back(make_tool("get_crtc_status", "Get CRTC Status",
        "Read the CRTC: mode, timing, frame size, beam position, scanout counters, cursor and vertical "
        "interrupt. With a CGA or a Hercules it reads the 6845, which has no vertical interrupt.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_crtc_registers", "Get CRTC Registers",
        "Read the 25 CRTC registers with their names, the index and the CR00-CR07 write protection. With "
        "a CGA or a Hercules, the 6845's 18 registers.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("write_crtc_register", "Write CRTC Register",
        "Write a CRTC register like the CPU, so the write protection, timing and trace logger see it. "
        "With a CGA or a Hercules, R0-R15 of the 6845.", k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"register", {
                    {"type", "integer"},
                    {"description", "CR00-CR18, or R0-R15 with a CGA or a Hercules."},
                    {"minimum", 0},
                    {"maximum", 24}
                }},
                {"value", {
                    {"type", "string"},
                    {"description", "8-bit hex value."}
                }}
            }},
            {"required", json::array({"register", "value"})}
        }));

    tools.push_back(make_tool("get_video_output_status", "Get Video Output Status",
        "Read the video card's paths around the CRTC: memory window, chain-4, odd/even, write pipeline, "
        "attribute controller and DAC; a Cirrus card adds its extended mode, clocks, banks and linear aperture, an "
        "EGA, CGA or Hercules its own registers and output.",
        k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_voodoo_status", "Get Voodoo Status",
        "Read the 3dfx Voodoo Graphics, Voodoo2 or Voodoo2 SLI: model, PCI window, status, FIFO, swaps and buffers, video timing, "
        "clocks, frame buffer layout, registers, texture units and statistics.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_voodoo_buffer", "Get Voodoo Buffer",
        "Image of a 3dfx Voodoo buffer: the front buffer being shown, the back buffer, or the auxiliary depth or "
        "alpha buffer as gray levels. With Voodoo2 SLI it joins the lines of both cards.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"buffer", {
                    {"type", "string"},
                    {"enum", json::array({"front", "back", "aux"})},
                    {"description", "Default front."}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("get_vga_registers", "Get VGA Registers",
        "Read the miscellaneous, feature, sequencer, graphics, CRTC and attribute registers as hex arrays. A "
        "Cirrus card adds its extended registers, BitBLT engine and hardware cursor; a CGA or a Hercules has its 6845 "
        "and card registers instead.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_palettes", "Get Palettes",
        "Read the 16 attribute colors as they reach the screen and the 256 DAC entries, in RGB888 and 6-bit "
        "components; an EGA gives its monitor's 64 colors, a CGA its 16, a Hercules its 4 levels.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"palette", {
                    {"type", "string"},
                    {"enum", json::array({"all", "attribute", "dac"})},
                    {"description", "Default all."}
                }}
            }}
        }));

    tools.push_back(make_tool("get_frame_buffer", "Get Frame Buffer",
        "Decode all video memory from CRTC address 0 as a PNG, to find off-screen graphics: one plane, "
        "planar, 256 colors or text; a CGA or a Hercules decodes in its current mode. linear decodes a Cirrus card's memory byte by "
        "byte from start; format, pitch and start default to the current mode.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"buffer", {
                    {"type", "string"},
                    {"enum", json::array({"plane0", "plane1", "plane2", "plane3", "planar", "256", "text", "linear"})}
                }},
                {"pitch", {
                    {"type", "integer"},
                    {"description", "CRTC addresses per row, or bytes per row for linear (up to 8192). 0 or missing follows "
                        "the offset register."},
                    {"minimum", 0},
                    {"maximum", 8192}
                }},
                {"format", {
                    {"type", "integer"},
                    {"enum", json::array({8, 15, 16, 24})},
                    {"description", "linear only: bits per pixel. Missing follows the current mode."}
                }},
                {"start", {
                    {"type", "integer"},
                    {"description", "linear only: first byte to decode. Missing follows the display start address."},
                    {"minimum", 0},
                    {"maximum", 1048575}
                }}
            }},
            {"required", json::array({"buffer"})}
        }));

    tools.push_back(make_tool("get_text_screen", "Get Text Screen",
        "Read a text mode screen as characters, with the cursor position and optionally the attribute "
        "bytes in hex. Use it instead of a screenshot to know what the screen says.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"attributes", {
                    {"type", "boolean"},
                    {"description", "Add one hex string of attributes per row. Default false."}
                }}
            }}
        }));

    // Audio tools
    tools.push_back(make_tool("get_sound_status", "Get Sound Status",
        "Read the sound card: OPL, the DSP's transfer, IRQ and DMA, mixer, MPU-401, AWE32, Gravis UltraSound, Disney "
        "Sound Source, MIDI out with its synth and the detected kind of music, and each source's volume and mute.",
        k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_opl_status", "Get OPL Status",
        "Read the OPL FM chips: status, address latch, mode, rhythm, timers, and each channel's frequency, "
        "note, key, type, connection, feedback, pan and output with both operators' parameters and envelopes.",
        k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"chip", {
                    {"type", "integer"},
                    {"description", "0, or 1 for the Sound Blaster Pro's right OPL2. Default all."},
                    {"minimum", 0},
                    {"maximum", 1}
                }},
                {"channel", {
                    {"type", "integer"},
                    {"description", "1-9 on an OPL2, 1-18 on the OPL3. Default all."},
                    {"minimum", 1},
                    {"maximum", 18}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("get_opl_registers", "Get OPL Registers",
        "Read one OPL register bank as last written, with names, and the address latch.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"chip", {
                    {"type", "integer"},
                    {"description", "0, or 1 for the Sound Blaster Pro's right OPL2. Default 0."},
                    {"minimum", 0},
                    {"maximum", 1}
                }},
                {"bank", {
                    {"type", "integer"},
                    {"description", "0 (000-0FF, channels 1-9) or 1 (100-1FF, channels 10-18, OPL3 only). Default 0."},
                    {"minimum", 0},
                    {"maximum", 1}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("get_awe32_voices", "Get AWE32 Voices",
        "Read the AWE32's voices: sample addresses, rate, volume in dB, filter, pan, effect sends and envelopes. "
        "Default the voices in use, with the memory streams and FM inputs.",
        k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"voice", {
                    {"type", "integer"},
                    {"description", "0-31. Default the voices in use."},
                    {"minimum", 0},
                    {"maximum", 31}
                }},
                {"all", {
                    {"type", "boolean"},
                    {"description", "true lists all 32 voices. Default false."}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("get_gus_voices", "Get GUS Voices",
        "Read the Gravis UltraSound's voices: sample addresses, frequency and rate, volume in dB, pan, "
        "output, and the wave and volume ramp controls. Default the active voices.",
        k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"voice", {
                    {"type", "integer"},
                    {"description", "0-31. Default the active voices."},
                    {"minimum", 0},
                    {"maximum", 31}
                }},
                {"all", {
                    {"type", "boolean"},
                    {"description", "true lists all 32 voices. Default false."}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("set_turbo", "Set Turbo",
        "Press the board's Turbo button: off runs the CPU at a third of its clock, at once, without a reset. "
        "get_system_status reports turbo and the effective clock.", k_mcp_tool_write_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"turbo", {
                    {"type", "boolean"},
                    {"description", "true for full speed."}
                }}
            }},
            {"required", json::array({"turbo"})}
        }));

    tools.push_back(make_tool("set_audio_mute", "Set Audio Mute",
        "Mute or unmute a source or FM channel in the debugger; emulation is unchanged.", k_mcp_tool_write_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"source", {
                    {"type", "string"},
                    {"enum", json::array({"fm", "pcm", "cdda", "buzzer", "gus", "dss", "midi", "awe32"})}
                }},
                {"channel", {
                    {"type", "integer"},
                    {"description", "fm only: 1-18 on the OPL3, 1-9 on an OPL2, on the Sound Blaster Pro 1-9 the left "
                        "OPL2 and 10-18 the right; omit for the whole source."},
                    {"minimum", 1},
                    {"maximum", 18}
                }},
                {"mute", {
                    {"type", "boolean"},
                    {"description", "true mutes."}
                }}
            }},
            {"required", json::array({"source", "mute"})}
        }));

    // CD-ROM tools
    tools.push_back(make_tool("get_cdrom_status", "Get CD-ROM Status",
        "Read the ATAPI CD-ROM drive (tray, disc, motor, head, read-ahead, last packet, sense, audio and "
        "volumes), CD audio playback and the .m3u playlist.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("list_cdrom_tracks", "List CD-ROM Tracks",
        "List the disc TOC: track type, absolute MSF and LBA ranges, length, pregap, and the track under "
        "the head.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("read_cdrom_sector", "Read CD-ROM Sector",
        "Read a CD image sector as hex: 2048 data bytes or the raw 2352. It doesn't move the head; not "
        "for physical drives.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"lba", {
                    {"type", "integer"},
                    {"description", "LBA from the program area start (MSF minus 00:02:00)."},
                    {"minimum", 0}
                }},
                {"mode", {
                    {"type", "string"},
                    {"enum", json::array({"user", "raw"})},
                    {"description", "Default user."}
                }}
            }},
            {"required", json::array({"lba"})}
        }));

    // Floppy tools
    json floppy_drive = {
        {"type", "integer"},
        {"minimum", 0},
        {"maximum", 1}
    };

    tools.push_back(make_tool("get_fdc_status", "Get FDC Status",
        "Read the 82077 floppy controller: DOR, MSR, change line, data rate, phase, command and result "
        "bytes, PCN per drive, Specify and Configure, and the INT and DRQ lines.",
        k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("get_ide_status", "Get IDE Status",
        "Read both IDE channels: task file registers, device control, command, phase, transfer position, "
        "and per device status, error, pending interrupt, geometry, translation, head position, read-ahead and write cache.",
        k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("read_floppy_sector", "Read Floppy Sector",
        "Read the first sector with ID R on a track (IDs, density, deleted mark, status, hex data), or "
        "without sector list the track's sectors in disk order.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"drive", floppy_drive},
                {"cylinder", {
                    {"type", "integer"},
                    {"minimum", 0},
                    {"maximum", 81}
                }},
                {"head", {
                    {"type", "integer"},
                    {"minimum", 0},
                    {"maximum", 1}
                }},
                {"sector", {
                    {"type", "integer"},
                    {"description", "Sector ID R; omit to list the track."},
                    {"minimum", 0},
                    {"maximum", 255}
                }}
            }},
            {"required", json::array({"drive", "cylinder", "head"})}
        }));

    // Media tools
    tools.push_back(make_tool("get_media_info", "Get Media Info",
        "Read the loaded media, the built-in BIOS images, the floppy drives (image, media, geometry, write "
        "protect, head, changes) and hard disk slots 0-3 (image, geometry, translation, write protect, unwritten "
        "blocks).", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("list_recent_media", "List Recent Media",
        "List recent CD images with file_path values for load_media, CD folders (folder: true) for cdrom_tray insert, "
        "recent floppies and hard disks.", k_mcp_tool_read,
        empty_schema()));

    tools.push_back(make_tool("load_media", "Load Media",
        "Load media from a local file. A hard disk image (.hdd, .h0-.h3, .img or .hdm over 8 MB, fixed .vhd, "
        "hard disk .chd) attaches to its slot or the first free one, powering on an empty machine. A .gdox, or a "
        "folder or ZIP with one in its root, opens its game on a C: made from DOS and the game's folder, read in "
        "place; any other folder or ZIP opens at the DOS prompt in it; cdrom_tray inserts a folder as a CD. The answer "
        "is get_game_info's.",
        k_mcp_tool_destructive_world,
        {
            {"type", "object"},
            {"properties", {
                {"file_path", {{"type", "string"}, {"description", "Absolute path."}}},
                {"target", {{"type", "string"}, {"enum", json::array({"game", "voodoo", "setup", "prompt", "debug"})},
                    {"description", "For a game descriptor: what runs at boot. Default game, the program the game's choice names. voodoo runs its 3dfx program with the 3dfx Voodoo fitted, for this session. debug runs the game's program through GDXDBG, reporting it to the program tools, and turns the debugger on."}}},
                {"stop_at_start", {{"type", "boolean"}, {"description", "When the load starts or resets the machine, stop before the first instruction, in the debugger when it is on; the answer's paused tells. Default: the Start Paused setting."}}}
            }},
            {"required", json::array({"file_path"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("cdrom_tray", "CD-ROM Tray",
        "Work the CD-ROM tray: eject the CD, even when software locked it; close the tray, so a disc inside "
        "spins up and reports a change; or insert a disc of the .m3u playlist into the empty drive, or a folder as a "
        "data CD in place of the disc. The machine keeps running; load_media inserts other images.",
        k_mcp_tool_write_world,
        {
            {"type", "object"},
            {"properties", {
                {"action", {
                    {"type", "string"},
                    {"enum", json::array({"eject", "close", "insert"})}
                }},
                {"index", {
                    {"type", "integer"},
                    {"description", "insert: disc index from the get_cdrom_status playlist."},
                    {"minimum", 0},
                    {"maximum", 255}
                }},
                {"file_path", {
                    {"type", "string"},
                    {"description", "insert: absolute path of a folder, read in place as a data CD whose volume label "
                        "comes from the folder's name."}
                }}
            }},
            {"required", json::array({"action"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("insert_floppy", "Insert Floppy",
        "Insert a floppy image (.d77, .d88, .hdm, .img, .xdf, .mfm, .m3u or .zip); the previous disk's "
        "changes are saved first.", k_mcp_tool_write_world,
        {
            {"type", "object"},
            {"properties", {
                {"drive", floppy_drive},
                {"file_path", {
                    {"type", "string"},
                    {"description", "Absolute path."}
                }},
                {"write_protected", {
                    {"type", "boolean"},
                    {"description", "For this insert only. Default keeps the drive's setting."}
                }}
            }},
            {"required", json::array({"drive", "file_path"})}
        }));

    tools.push_back(make_tool("create_blank_floppy", "Create Blank Floppy",
        "Create a blank floppy image file and insert it, like New Blank Disk; an existing file is never "
        "replaced.", k_mcp_tool_write_world,
        {
            {"type", "object"},
            {"properties", {
                {"drive", floppy_drive},
                {"file_path", {
                    {"type", "string"},
                    {"description", "Absolute path: .d77, .img or .ima."}
                }},
                {"type", {
                    {"type", "string"},
                    {"enum", json::array({"360kb", "720kb", "1200kb", "1440kb", "2880kb"})},
                    {"description", "Default 1440kb."}
                }},
                {"formatted", {
                    {"type", "boolean"},
                    {"description", "true (default) for an empty FAT12 disk, false for an unformatted one (.d77 only)."}
                }}
            }},
            {"required", json::array({"drive", "file_path"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("eject_floppy", "Eject Floppy",
        "Eject a drive's disk; its changes are saved first.", k_mcp_tool_write_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"drive", floppy_drive}
            }},
            {"required", json::array({"drive"})}
        }));

    json hard_disk_id = {
        {"type", "integer"},
        {"description", "Hard disk slot."},
        {"minimum", 0},
        {"maximum", 3}
    };

    tools.push_back(make_tool("get_game_info", "Get Game Info",
        "Read the game open from a .gdox descriptor: each key and its layer (descriptor or override), the "
        "machine and where each value came from, target, program and 3dfx program, the DOS it boots, save folder, "
        "session recovery and the last write-back with its conflicts. open is false with no game.", k_mcp_tool_read,
        empty_schema()));

    tools.push_back(make_tool("attach_hard_disk", "Attach Hard Disk",
        "Attach a raw image of 512-byte sectors, a folder or a ZIP to a slot; a running machine takes it at "
        "the next reset. A folder or ZIP becomes a FAT16 disk read in place, its changes written back on detach (a "
        "ZIP's to its save folder). create_size_mb first creates a blank image, never replacing a file.",
        k_mcp_tool_write_world,
        {
            {"type", "object"},
            {"properties", {
                {"id", hard_disk_id},
                {"file_path", {
                    {"type", "string"},
                    {"description", "Absolute path: .hdd, .h0-.h3, .img over 8 MB, a fixed .vhd, a hard disk .chd, a folder or a .zip."}
                }},
                {"write_protected", {
                    {"type", "boolean"},
                    {"description", "Default: the slot's Write Protected setting; read-only files attach protected."}
                }},
                {"create_size_mb", {
                    {"type", "integer"},
                    {"minimum", 1},
                    {"maximum", 2047}
                }},
                {"formatted", {
                    {"type", "boolean"},
                    {"description", "With create_size_mb: true (default) for an empty FAT16 disk of 33 MB or more, "
                        "false for a blank disk that needs FDISK and FORMAT."}
                }}
            }},
            {"required", json::array({"id", "file_path"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("detach_hard_disk", "Detach Hard Disk",
        "Detach a slot's disk after writing its changes; a running machine at the next reset.",
        k_mcp_tool_write_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"id", hard_disk_id}
            }},
            {"required", json::array({"id"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("flush_hard_disks", "Flush Hard Disks",
        "Write the hard disks' changes to their image files now instead of after 2 s without writes.",
        k_mcp_tool_write_idempotent_world, empty_schema()));

    tools.push_back(make_tool("save_hard_disk", "Save Hard Disk",
        "Save a slot's disk as it is now, unwritten changes included, to a new raw image: a game's live C:, a folder, a ZIP "
        "or an image. The disk in use stays the same. warning says what doesn't add up when DOS was writing to it.",
        k_mcp_tool_write_world,
        {
            {"type", "object"},
            {"properties", {
                {"id", hard_disk_id},
                {"file_path", {
                    {"type", "string"},
                    {"description", "Absolute path of the new image, .hdd or .img. An existing file is never replaced."}
                }},
                {"descriptor", {
                    {"type", "boolean"},
                    {"description", "With id 0 and a game open, also save a .gdox next to the image that plays it with the "
                        "game's settings, never replacing a file. Default: false."}
                }}
            }},
            {"required", json::array({"id", "file_path"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("read_hard_disk_sector", "Read Hard Disk Sector",
        "Read a 512-byte sector as the guest sees it, unwritten changes included, without bus traffic.",
        k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"id", hard_disk_id},
                {"lba", {
                    {"type", "integer"},
                    {"minimum", 0}
                }}
            }},
            {"required", json::array({"id", "lba"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("swap_floppies", "Swap Floppies",
        "Swap the disks in drives 0 and 1.", k_mcp_tool_write, empty_schema()));

    tools.push_back(make_tool("set_floppy_write_protect", "Set Floppy Write Protect",
        "Set or clear the write protect tab of a drive's disk.", k_mcp_tool_write_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"drive", floppy_drive},
                {"write_protected", {
                    {"type", "boolean"},
                    {"description", "true protects."}
                }}
            }},
            {"required", json::array({"drive", "write_protected"})}
        }));

    // Capture tools
    tools.push_back(make_tool("get_audio_samples", "Get Audio Samples",
        "Read recent mixed stereo audio without advancing. Each executed update has a frame number, "
        "frame_completed, offset and count in individual interleaved S16LE samples (L,R). A partial first update "
        "has source_offset. Pass last_update as after_update for deltas. Check truncated and discontinuity.",
        k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"format", {
                    {"type", "string"}, {"enum", json::array({"wav", "pcm", "stats"})}, {"default", "wav"},
                    {"description", "WAV or raw PCM audio plus JSON metadata, or stats only (peak, RMS, clipping, balance)."}
                }},
                {"duration_ms", {
                    {"type", "integer"}, {"minimum", 1}, {"maximum", 2000},
                    {"description", "Latest milliseconds (default 500). Omit when using after_update."}
                }},
                {"after_update", {
                    {"type", "integer"}, {"minimum", 0},
                    {"description", "Only updates after this cursor, up to 2 seconds or 512 updates. Scoped to this server."}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("get_screenshot", "Get Screenshot",
        "Capture the screen as a PNG.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("start_video_recording", "Start Video Recording",
        "Record video and audio to an AVI file (MJPEG or uncompressed, PCM) and return its path; options "
        "also update the recording settings.", k_mcp_tool_destructive_world,
        {
            {"type", "object"},
            {"properties", {
                {"file_path", {
                    {"type", "string"},
                    {"description", "Absolute .avi path. Default an automatic name in the recordings folder."}
                }},
                {"scale", {
                    {"type", "integer"},
                    {"description", "Height multiplier."},
                    {"minimum", 1},
                    {"maximum", 20}
                }},
                {"aspect_ratio", {
                    {"type", "string"},
                    {"description", "screen follows the display settings."},
                    {"enum", json::array({"screen", "square", "4:3", "16:9", "16:10"})}
                }},
                {"quality", {
                    {"type", "string"},
                    {"description", "low and medium halve color resolution; lossless is uncompressed and huge; "
                        "lossless_compressed stores PNG frames and needs an FFmpeg based player."},
                    {"enum", json::array({"low", "medium", "high", "lossless", "lossless_compressed"})}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("stop_video_recording", "Stop Video Recording",
        "Stop recording and finalize the AVI; returns its path and frame count.", k_mcp_tool_write_world,
        empty_schema()));

    // Save state tools
    json save_state_properties = {
        {"slot", {
            {"type", "integer"},
            {"description", "Slot, which becomes the selected one. Default the selected slot."},
            {"minimum", 1},
            {"maximum", 5}
        }},
        {"file_path", {
            {"type", "string"},
            {"description", "Absolute file path, instead of a slot."}
        }}
    };

    tools.push_back(make_tool("list_save_state_slots", "List Save State Slots",
        "List the 5 save state slots: media name, timestamp and whether it has a screenshot.", k_mcp_tool_read_world,
        empty_schema()));

    tools.push_back(make_tool("save_state", "Save State",
        "Save the state to a slot or a file.", k_mcp_tool_destructive_world,
        {
            {"type", "object"},
            {"properties", save_state_properties},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("load_state", "Load State",
        "Load a save state from a slot or a file.", k_mcp_tool_destructive_idempotent_world,
        {
            {"type", "object"},
            {"properties", save_state_properties},
            {"additionalProperties", false}
        }));

    // Rewind tools
    tools.push_back(make_tool("get_rewind_status", "Get Rewind Status",
        "Read the rewind buffer: snapshots, recorded seconds, memory use and budget, and settings.", k_mcp_tool_read,
        empty_schema()));

    tools.push_back(make_tool("rewind_seek", "Rewind Seek",
        "Load a rewind snapshot without dropping the others.", k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"snapshot", {
                    {"type", "integer"},
                    {"description", "1 oldest, snapshot_count newest."},
                    {"minimum", 1}
                }}
            }},
            {"required", json::array({"snapshot"})},
            {"additionalProperties", false}
        }));

#if defined(REWIND_CHECK)
    tools.push_back(make_tool("rewind_check", "Rewind Check",
        "Check builds only: leave debug mode, or pause and rewind like the hotkey, and read the check counts.",
        k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"normal_mode", {
                    {"type", "boolean"},
                    {"description", "Leave debug mode and run."}
                }},
                {"pop_seconds", {
                    {"type", "number"},
                    {"description", "Pause and rewind this many emulated seconds."},
                    {"minimum", 0}
                }}
            }},
            {"additionalProperties", false}
        }));
#endif

    // Input tools
    tools.push_back(make_tool("joystick_set", "Set Joystick",
        "Drive the game port joystick alongside the host gamepad: ax, ay, bx, by (0 is centre) replace the "
        "host's axes until reset; buttons and hat add to the host's. device plugs in another joystick.",
        k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"ax", {
                    {"type", "integer"},
                    {"description", "-32768 left to 32767 right."},
                    {"minimum", -32768},
                    {"maximum", 32767}
                }},
                {"ay", {
                    {"type", "integer"},
                    {"description", "-32768 up to 32767 down."},
                    {"minimum", -32768},
                    {"maximum", 32767}
                }},
                {"bx", {
                    {"type", "integer"},
                    {"description", "Second stick X, not wired on any device."},
                    {"minimum", -32768},
                    {"maximum", 32767}
                }},
                {"by", {
                    {"type", "integer"},
                    {"description", "Second stick Y, the flightstick's throttle."},
                    {"minimum", -32768},
                    {"maximum", 32767}
                }},
                {"buttons", {
                    {"type", "array"},
                    {"description", "1-2 on the standard joystick, 1-4 on the gamepad and flightstick."},
                    {"items", {{"type", "integer"}, {"minimum", 1}, {"maximum", 4}}}
                }},
                {"hat", {
                    {"type", "string"},
                    {"description", "The flightstick's hat; none clears it."},
                    {"enum", json::array({"none", "up", "down", "left", "right", "up_left", "up_right", "down_left",
                        "down_right"})}
                }},
                {"action", {
                    {"type", "string"},
                    {"description", "For buttons and hat. Default press."},
                    {"enum", json::array({"press", "release", "press_and_release"})}
                }},
                {"device", {
                    {"type", "string"},
                    {"description", "standard (IBM, 2 buttons), gamepad (Gravis, 4 buttons) or flightstick (CH "
                        "FlightStick Pro)."},
                    {"enum", json::array({"none", "standard", "gamepad", "flightstick"})}
                }},
                {"reset", {
                    {"type", "boolean"},
                    {"description", "Clear the injected axes, buttons and hat first."}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("get_input_state", "Get Input State",
        "Read the mouse (type, host and injected buttons, PS/2 or serial state, and cursor: where mouse_move "
        "or mouse_click last measured the pointer, in screenshot pixels), the joystick (axes, buttons, hat, injected "
        "state, port 0201 and axis pulses) and pending tap releases.", k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("keyboard_key", "Keyboard Key",
        "Press, release or tap a PC key by name (RETURN, SPACE, A, 1, F1, LEFT SHIFT, ESCAPE, UP, KP ENTER), "
        "alone or with modifiers such as Alt+Enter or Ctrl+Alt+Del. Keys stay held until released. dropped true says "
        "the keyboard didn't take the press, and why.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"key", {
                    {"type", "string"},
                    {"description", "Key name; ENTER and ESC work too, CTRL, ALT and SHIFT are the left ones."}
                }},
                {"action", {
                    {"type", "string"},
                    {"description", "press_and_release releases after some frames."},
                    {"enum", json::array({"press", "release", "press_and_release"})}
                }},
                {"modifiers", {
                    {"type", "array"},
                    {"items", {{"type", "string"}}},
                    {"maxItems", 4},
                    {"description", "Keys held around the key, e.g. [\"ALT\"] or [\"CTRL\", \"ALT\"]: pressed in order "
                        "before it, released in reverse after it. A release releases them too."}
                }}
            }},
            {"required", json::array({"key", "action"})}
        }));

    tools.push_back(make_tool("get_key_map", "Get Key Map",
        "Read the host key map: whether mapping is on and the mapper open, the per-game file, the "
        "descriptor's [keys] and the user's bindings, remapped host keys and the PC keys no host key reaches. Host "
        "keys are USB HID names.",
        k_mcp_tool_read, empty_schema()));

    tools.push_back(make_tool("set_key_binding", "Set Key Binding",
        "Bind a host key to PC keys for this game, saved to its .keys file, as the keyboard mapper "
        "does. keys: one key, up to 4 joined with '+', 'none', or 'default' to drop the user's binding.",
        k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"host", {
                    {"type", "string"},
                    {"description", "Host key name, e.g. up, w, f13, right_gui, kp_8."}
                }},
                {"keys", {
                    {"type", "string"},
                    {"description", "PC key names, e.g. kp_8, left_ctrl + left_alt + delete, none, default."}
                }}
            }},
            {"required", json::array({"host", "keys"})}
        }));

    tools.push_back(make_tool("set_key_mapping", "Set Key Mapping",
        "Turn the game's key mapping on or off. Off, every host key types its built-in key.",
        k_mcp_tool_write_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"enabled", {{"type", "boolean"}}}
            }},
            {"required", json::array({"enabled"})}
        }));

    tools.push_back(make_tool("host_key", "Host Key",
        "Press, release or tap a host key through the key map, as the host keyboard would. While "
        "the keyboard mapper is open it goes to the mapper instead.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"key", {
                    {"type", "string"},
                    {"description", "Host key name, e.g. a, up, kp_8, left_ctrl, f13."}
                }},
                {"action", {
                    {"type", "string"},
                    {"description", "press_and_release releases after some frames."},
                    {"enum", json::array({"press", "release", "press_and_release"})}
                }}
            }},
            {"required", json::array({"key", "action"})}
        }));

    tools.push_back(make_tool("open_key_mapper", "Open Key Mapper",
        "Open the full screen keyboard mapper. The machine stops until it closes.", k_mcp_tool_write_idempotent,
        empty_schema()));

    tools.push_back(make_tool("close_key_mapper", "Close Key Mapper",
        "Close the keyboard mapper, saving the game's bindings.", k_mcp_tool_write_idempotent, empty_schema()));

    tools.push_back(make_tool("keyboard_type", "Keyboard Type",
        "Type ASCII text on the US keyboard (Shift where needed, newline is RETURN), for DOS prompts. "
        "dropped counts the key presses the keyboard didn't take.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"text", {
                    {"type", "string"},
                    {"description", "At most 256 characters."},
                    {"minLength", 1}
                }},
                {"frames_per_key", {
                    {"type", "integer"},
                    {"description", "Frames each key is held, and the gap after it. Default 3."},
                    {"minimum", 1},
                    {"maximum", 60}
                }}
            }},
            {"required", json::array({"text"})}
        }));

    tools.push_back(make_tool("controller_macro", "Controller Macro",
        "Run a frame-timed script of tap, press, release and wait commands on the PC keyboard (keyboard_key "
        "names), the mouse buttons (left, right, middle) and the joystick (buttons 1-4, up, down, left, right, "
        "hat_up, hat_down, hat_left, hat_right). Runs frames, kept in rewind; breakpoints stop it and release what it "
        "holds. dropped counts the key presses the keyboard didn't take.", k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"device", {
                    {"type", "string"},
                    {"description", "Default device of the commands. Default keyboard."},
                    {"enum", json::array({"keyboard", "mouse", "joystick"})}
                }},
                {"tap_frames", {
                    {"type", "integer"},
                    {"description", "Frames a tap holds, and the gap after it. Default 3."},
                    {"minimum", 1},
                    {"maximum", 60}
                }},
                {"commands", {
                    {"type", "array"},
                    {"description", "Ordered commands, each with one of tap, press, release (a name) or wait (1-1000 "
                        "frames), and optionally device, e.g. [{\"press\":\"LEFT CTRL\"},{\"tap\":\"F5\"},"
                        "{\"release\":\"LEFT CTRL\"},{\"wait\":30},{\"tap\":\"left\",\"device\":\"mouse\"}]."},
                    {"minItems", 1},
                    {"items", {{"type", "object"}}}
                }}
            }},
            {"required", json::array({"commands"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("mouse_move", "Mouse Move",
        "Move the pointer to screenshot pixel x, y (the top-left of its image) or by dx, dy counts. It finds "
        "the pointer, measuring it with a small move first if needed, then moves a few pixels per frame until it's "
        "there; with a button held it moves straight from the last known position. Runs frames, kept in rewind; "
        "breakpoints stop it.",
        k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"x", {
                    {"type", "integer"},
                    {"description", "Column, with y."},
                    {"minimum", 0}
                }},
                {"y", {
                    {"type", "integer"},
                    {"description", "Row, with x."},
                    {"minimum", 0}
                }},
                {"dx", {
                    {"type", "integer"},
                    {"description", "Counts, instead of x and y."},
                    {"minimum", -4096},
                    {"maximum", 4096}
                }},
                {"dy", {
                    {"type", "integer"},
                    {"description", "Counts, instead of x and y."},
                    {"minimum", -4096},
                    {"maximum", 4096}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("mouse_click", "Mouse Click",
        "Click a mouse button, at screenshot pixel x, y when given (moved there like mouse_move). drag "
        "presses at x, y, moves straight to to_x, to_y and releases, also on errors. Runs frames, kept in rewind.",
        k_mcp_tool_destructive,
        {
            {"type", "object"},
            {"properties", {
                {"button", {
                    {"type", "string"},
                    {"description", "Default left."},
                    {"enum", json::array({"left", "right", "middle"})}
                }},
                {"action", {
                    {"type", "string"},
                    {"description", "Default click."},
                    {"enum", json::array({"click", "double_click", "press", "release", "drag"})}
                }},
                {"x", {
                    {"type", "integer"},
                    {"description", "Column, with y."},
                    {"minimum", 0}
                }},
                {"y", {
                    {"type", "integer"},
                    {"description", "Row, with x."},
                    {"minimum", 0}
                }},
                {"to_x", {
                    {"type", "integer"},
                    {"description", "drag end column."},
                    {"minimum", 0}
                }},
                {"to_y", {
                    {"type", "integer"},
                    {"description", "drag end row."},
                    {"minimum", 0}
                }},
                {"press_frames", {
                    {"type", "integer"},
                    {"description", "Frames held down. Default 4."},
                    {"minimum", 1},
                    {"maximum", 120}
                }},
                {"release_frames", {
                    {"type", "integer"},
                    {"description", "Frames up after a release. Default 4."},
                    {"minimum", 1},
                    {"maximum", 120}
                }}
            }},
            {"additionalProperties", false}
        }));

    // Trace and profiler tools
    std::string trace_filters = "Groups or group.stream:";
    std::string trace_group;

    for (int i = 0; i < k_mcp_trace_filter_count; i++)
    {
        std::string name = k_mcp_trace_filters[i].name;
        std::string group = name.substr(0, name.find('.'));

        if (group == trace_group)
            continue;

        trace_filters += (trace_group.empty() ? " " : ", ") + group;
        trace_group = group;
    }

    trace_filters += ". An unknown name's error lists every stream. Default cpu.instructions, cpu.irqs and "
        "cpu.exceptions.";

    tools.push_back(make_tool("get_trace_log", "Get Trace Log",
        "Read trace entries: instructions and hardware events, each line starting with the machine clock "
        "(28.636 MHz) and its delta. With types, contains or pc_range up to 500000 entries are scanned from start; "
        "sequences and next_sequence say where to go on. overwritten counts dropped entries; enabled and stopped_by "
        "say whether it records.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"start", {
                    {"type", "integer"},
                    {"description", "Sequence number, or negative to read that many from the tail. Default -100."}
                }},
                {"count", {
                    {"type", "integer"},
                    {"description", "Entries. Default 100."},
                    {"minimum", 1},
                    {"maximum", 1000}
                }},
                {"types", {
                    {"type", "array"},
                    {"description", "Only these groups, the set_trace_log filter groups plus mark."},
                    {"items", {
                        {"type", "string"}
                    }}
                }},
                {"contains", {
                    {"type", "string"},
                    {"description", "Only lines containing this text, case sensitive."}
                }},
                {"pc_range", {
                    {"type", "string"},
                    {"description", "Only entries whose code address is in this linear hex range, like 1000-1FFF."}
                }},
                {"compact", {
                    {"type", "boolean"},
                    {"description", "Leave out registers, segments, flags, bytes and the linear address on CPU lines."}
                }}
            }},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("set_trace_log", "Set Trace Logger",
        "Start or stop the trace logger, to memory or disk, with event and capture filters. Starting turns "
        "the debugger on; only the CPU instruction stream makes it step instruction by instruction, device and I/O "
        "streams record with the dynarec. Resets, power and media changes write a marker and recording goes on, "
        "unless keep_across_resets is false.",
        k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"enabled", {
                    {"type", "boolean"},
                    {"description", "true starts it and opens the Trace Logger window; false stops, keeping entries."}
                }},
                {"output", {
                    {"type", "string"},
                    {"description", "Default memory when starting."},
                    {"enum", json::array({"memory", "disk"})}
                }},
                {"memory_size", {
                    {"type", "string"},
                    {"description", "Entries kept in memory."},
                    {"enum", json::array({"100K", "500K", "1M", "2M", "5M"})}
                }},
                {"disk_size", {
                    {"type", "string"},
                    {"description", "Disk file limit."},
                    {"enum", json::array({"10MB", "50MB", "100MB", "250MB", "500MB", "1GB", "unbounded"})}
                }},
                {"output_path", {
                    {"type", "string"},
                    {"description", "Folder for the disk trace file."}
                }},
                {"vblank_watch_address", {
                    {"type", "string"},
                    {"description", "Linear hex address video.missed_vblank watches. Omit to keep."}
                }},
                {"vblank_watch_operation", {
                    {"type", "string"},
                    {"description", "Access that marks a frame on time. Omit to keep."},
                    {"enum", json::array({"read", "write", "read_write"})}
                }},
                {"filters", {
                    {"type", "array"},
                    {"description", trace_filters},
                    {"items", {
                        {"type", "string"}
                    }},
                    {"minItems", 1},
                    {"uniqueItems", true}
                }},
                {"code", {
                    {"type", "string"},
                    {"description", "Instructions recorded: up to 4 linear hex ranges like F0000-FFFFF, and up to 4 "
                        "excluded ones with !. Empty records all. Giving code, ports or interrupts replaces all three."}
                }},
                {"ports", {
                    {"type", "string"},
                    {"description", "I/O recorded: up to 4 port ranges like 388-389 and 4 excluded like !3DA, :r or :w "
                        "for one direction."}
                }},
                {"interrupts", {
                    {"type", "string"},
                    {"description", "Software INTs recorded: up to 8 vectors in hex, each with :AH or :AX, like 21:3D, "
                        "31, 2F:1687. Empty records all."}
                }},
                {"keep_across_resets", {
                    {"type", "boolean"},
                    {"description", "Default true: reset, power and media changes write a marker and recording goes on."}
                }}
            }},
            {"required", json::array({"enabled"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("set_profiler", "Set Profiler",
        "Start (opens the Profiler window), stop (closes it) or reset the function profiler. It collects "
        "while the window is open and the debugger runs the machine.", k_mcp_tool_destructive_idempotent,
        {
            {"type", "object"},
            {"properties", {
                {"action", {
                    {"type", "string"},
                    {"enum", json::array({"start", "stop", "reset"})}
                }}
            }},
            {"required", json::array({"action"})},
            {"additionalProperties", false}
        }));

    tools.push_back(make_tool("get_profiler_data", "Get Profiler Data",
        "Read profiler results, totals and per function or vector: calls, calls per frame, inclusive and "
        "exclusive cycles and percentages, and average, minimum and maximum cycles.", k_mcp_tool_read,
        {
            {"type", "object"},
            {"properties", {
                {"sort", {
                    {"type", "string"},
                    {"description", "Highest first. Default inclusive."},
                    {"enum", json::array({"inclusive", "exclusive", "calls", "average", "max"})}
                }},
                {"count", {
                    {"type", "integer"},
                    {"description", "Functions. Default 50."},
                    {"minimum", 1},
                    {"maximum", 1000}
                }},
                {"filter", {
                    {"type", "string"},
                    {"description", "Case-insensitive part of the name or hex address."}
                }}
            }},
            {"additionalProperties", false}
        }));

    for (json::iterator it = tools.begin(); it != tools.end(); ++it)
    {
        if (it->contains("inputSchema") && (*it)["inputSchema"].is_object() &&
            !(*it)["inputSchema"].contains("additionalProperties"))
        {
            (*it)["inputSchema"]["additionalProperties"] = false;
        }
    }

    return tools;
}

void McpServer::HandleToolsList(const json& request)
{
    const json& id = request["id"];

    json tools = BuildToolList();

    m_toolRegistry.SetTools(tools);

    if (g_mcp_router_enabled)
    {
        json visibleTools = m_toolRegistry.GetDirectTools();
        AddRouterTools(visibleTools);
        tools = visibleTools;
    }

    json response;
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["result"] = {
        {"tools", tools}
    };

    SendResponse(response);
}

void McpServer::EnsureToolRegistry()
{
    if (!m_toolRegistry.IsEmpty())
        return;

    m_toolRegistry.SetTools(BuildToolList());
}


void McpServer::AddRouterTools(json& tools)
{
    tools.push_back({
        {"name", "search_tools"},
        {"title", "Search Tools"},
        {"description", "Find tools by words, by category or by exact name. With 5 matches or fewer each comes with "
            "its inputSchema; call the routed ones through execute_tool."},
        {"annotations", {{"readOnlyHint", true}, {"destructiveHint", false}, {"idempotentHint", true}, {"openWorldHint", false}}},
        {"inputSchema", {
            {"type", "object"},
            {"properties", {
                {"query", {{"type", "string"}, {"description", "Words that must all match, or an exact tool name."}}},
                {"category", {{"type", "string"}, {"enum", m_toolRegistry.GetCategoryNames()}}}
            }},
            {"additionalProperties", false}
        }}
    });

    tools.push_back({
        {"name", "execute_tool"},
        {"title", "Execute Routed Tool"},
        {"description", "Run a routed tool with its arguments. A wrong name answers with a hint, arguments that don't "
            "fit the tool's inputSchema with that schema."},
        {"annotations", {{"readOnlyHint", false}, {"destructiveHint", true}, {"idempotentHint", false}, {"openWorldHint", true}}},
        {"inputSchema", {
            {"type", "object"},
            {"properties", {
                {"name", {{"type", "string"}}},
                {"arguments", {
                    {"type", "object"},
                    {"additionalProperties", true}
                }}
            }},
            {"required", json::array({"name"})},
            {"additionalProperties", false}
        }}
    });
}

json McpServer::HandleRouterSearchTools(const json& arguments)
{
    EnsureToolRegistry();

    std::string query = arguments.value("query", "");
    std::string category = arguments.value("category", "");

    if (query.find_first_not_of(" \t\r\n") == std::string::npos)
        query.clear();

    if (query.empty() && !arguments.contains("category"))
        return {{"error", "Give query, category or both"}};

    if (arguments.contains("category") && !m_toolRegistry.HasCategory(category))
        return {{"error", "Unknown category"}, {"categories", m_toolRegistry.GetCategoryNames()}};

    return m_toolRegistry.SearchTools(query, category);
}

void McpServer::SendToolResult(const json& id, const json& result)
{
    json response;
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["result"] = {
        {"content", json::array({
            {
                {"type", "text"},
                {"text", mcp_result_text(result)}
            }
        })}
    };
    response["result"]["isError"] = result.contains("error");

    SendResponse(response);
}

void McpServer::HandleToolsCall(const json& request)
{
    const json& id = request["id"];

    if (!request.contains("params") || !request["params"].contains("name") || !request["params"]["name"].is_string())
    {
        SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: missing tool name");
        return;
    }

    std::string toolName = request["params"]["name"];

    if (request["params"].contains("arguments") && !request["params"]["arguments"].is_object())
    {
        SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: arguments must be an object");
        return;
    }

    json arguments = request["params"].contains("arguments") ? request["params"]["arguments"] : json::object();

    EnsureToolRegistry();

    bool routed = false;

    if (g_mcp_router_enabled && m_toolRegistry.IsRouterTool(toolName, "search_tools"))
    {
        for (json::const_iterator it = arguments.begin(); it != arguments.end(); ++it)
        {
            if (((it.key() != "query") && (it.key() != "category")) || !it->is_string())
            {
                SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: search_tools takes query and category strings");
                return;
            }
        }

        SendToolResult(id, HandleRouterSearchTools(arguments));
        return;
    }

    if (g_mcp_router_enabled && m_toolRegistry.IsRouterTool(toolName, "execute_tool"))
    {
        if (!arguments.contains("name") || !arguments["name"].is_string())
        {
            SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: execute_tool needs name, a tool name string");
            return;
        }

        if (arguments.size() > 2 || (arguments.size() == 2 && !arguments.contains("arguments")))
        {
            SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: execute_tool accepts only name and arguments");
            return;
        }

        toolName = arguments["name"].get<std::string>();

        if (!m_toolRegistry.HasTool(toolName))
        {
            SendToolResult(id, {{"error", "Unknown tool '" + toolName + "'"}, {"hint", "search_tools finds tool names"}});
            return;
        }

        if (arguments.contains("arguments") && !arguments["arguments"].is_object())
        {
            SendToolResult(id, {{"error", "Invalid params: arguments must be an object"},
                {"inputSchema", m_toolRegistry.GetToolSchema(toolName)}});
            return;
        }

        if (arguments.contains("arguments"))
            arguments = arguments["arguments"];
        else
            arguments = json::object();

        routed = true;
    }

    std::string validation_error;

    if (!m_toolRegistry.ValidateArguments(toolName, arguments, validation_error))
    {
        if (routed)
            SendToolResult(id, {{"error", "Invalid params: " + validation_error},
                {"inputSchema", m_toolRegistry.GetToolSchema(toolName)}});
        else
            SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: " + validation_error);

        return;
    }

    DebugCommand* cmd = new DebugCommand();
    cmd->requestId = id;
    cmd->toolName = toolName;
    cmd->arguments = arguments;

    if (!m_commandQueue.Push(cmd))
    {
        SafeDelete(cmd);
        SendError(id, MCP_ERROR_INTERNAL, "Server busy");
    }
}


// Like the Breakpoints window, the type defaults to execute for linear addresses and to read for physical and io
static bool ParseBreakpointType(const json& arguments, u8& type, u8& space, std::string& error)
{
    std::string space_name = arguments.value("space", "linear");

    space = space_name == "linear" ? I386_BREAKPOINT_LINEAR : space_name == "physical" ? I386_BREAKPOINT_PHYSICAL :
        space_name == "io" ? I386_BREAKPOINT_IO : I386_BREAKPOINT_SPACE_COUNT;

    std::string type_name = arguments.value("type", space == I386_BREAKPOINT_LINEAR ? "execute" : "read");

    type = type_name == "execute" ? I386_BREAKPOINT_EXECUTE : type_name == "read" ? I386_BREAKPOINT_READ :
        type_name == "write" ? I386_BREAKPOINT_WRITE : type_name == "access" ? I386_BREAKPOINT_READ | I386_BREAKPOINT_WRITE : 0;

    if (type == 0 || space == I386_BREAKPOINT_SPACE_COUNT)
    {
        error = "type must be execute, read, write or access, and space linear, physical or io";
        return false;
    }

    if (type == I386_BREAKPOINT_EXECUTE && space == I386_BREAKPOINT_IO)
    {
        error = "Execute breakpoints are linear or physical";
        return false;
    }

    return true;
}

static bool ParseHexText(const std::string& text, u32* value)
{
    return parse_hex_with_prefix(trim_chars(text, " \t"), value);
}

static bool ParseHexArgument(const json& arguments, const char* name, u32* value)
{
    return arguments.contains(name) && arguments[name].is_string() &&
        ParseHexText(arguments[name].get<std::string>(), value);
}

// Linear space takes any i386 address form, physical and io a plain hex value
static bool ParseBreakpointAddress(DebugAdapter& adapter, const json& value, u8 space, u32& address, std::string& error)
{
    if (space == I386_BREAKPOINT_LINEAR)
    {
        McpAddress parsed;

        if (!adapter.ParseAddress(value, parsed, error))
            return false;

        address = parsed.linear;
        return true;
    }

    if (!value.is_string() || !ParseHexText(value.get<std::string>(), &address))
    {
        error = "Invalid hex address";
        return false;
    }

    if (space == I386_BREAKPOINT_IO && address > 0xFFFF)
    {
        error = "I/O ports are 0000-FFFF";
        return false;
    }

    return true;
}

static bool ParseHexBytes(const std::string& text, std::vector<u8>& data)
{
    return parse_hex_bytes(text.c_str(), text.size(), &data, " \t\n\v\f\r") && !data.empty();
}

json McpServer::ExecuteCommand(const std::string& toolName, const json& arguments)
{
    // Normalize tool name: VS Code converts underscores to dots
    std::string normalizedTool = toolName;
    size_t pos = 0;

    while ((pos = normalizedTool.find('.', pos)) != std::string::npos)
    {
        normalizedTool[pos] = '_';
        pos++;
    }

    McpAddress address;
    std::string error;

    // Execution control
    if (normalizedTool == "debug_pause")
    {
        m_debugAdapter.Pause();
        return {{"success", true}};
    }
    else if (normalizedTool == "debug_continue")
    {
        m_debugAdapter.Resume();
        return {{"success", true}};
    }
    else if (normalizedTool == "pause_emulation")
    {
        return m_debugAdapter.PauseEmulation(arguments.value("paused", json()));
    }
    else if (normalizedTool == "debug_step_into")
    {
        m_debugAdapter.StepInto();
        return {{"success", true}, {"pending", true}};
    }
    else if (normalizedTool == "debug_step_over")
    {
        m_debugAdapter.StepOver();
        return {{"success", true}, {"pending", true}};
    }
    else if (normalizedTool == "debug_step_out")
    {
        if (!m_debugAdapter.StepOut())
            return {{"success", true}, {"pending", true},
                {"note", "The call stack is empty, so it steps one instruction instead"}};

        return {{"success", true}, {"pending", true}};
    }
    else if (normalizedTool == "debug_reset")
    {
        return m_debugAdapter.Reset(arguments.value("boot", ""), arguments.value("stop_at_start", json()));
    }
    else if (normalizedTool == "debug_get_status")
    {
        return m_debugAdapter.GetDebugStatus();
    }
    else if (normalizedTool == "debug_run_to_cursor")
    {
        if (!m_debugAdapter.ParseAddress(arguments["address"], address, error))
            return {{"error", error}};

        return m_debugAdapter.RunToAddress(address);
    }
    else if (normalizedTool == "toggle_fast_forward")
    {
        if (arguments.contains("speed"))
        {
            json speed = m_debugAdapter.SetFastForwardSpeed(arguments["speed"]);

            if (speed.contains("error"))
                return speed;
        }

        return m_debugAdapter.ToggleFastForward(arguments["enabled"]);
    }
    // Breakpoints
    else if (normalizedTool == "breakpoints")
    {
        std::string action = arguments["action"];

        if (action == "list")
        {
            json result = m_debugAdapter.ListBreakpoints();
            result["interrupt_breakpoints"] = m_debugAdapter.ListInterruptBreakpoints()["interrupt_breakpoints"];
            result["irq_breakpoints"] = m_debugAdapter.ListIRQBreakpoints()["irq_breakpoints"];
            return result;
        }

        if ((action == "disable_all") || (action == "enable_all"))
            return m_debugAdapter.SetBreakpointsActive(action == "enable_all");

        bool set = action == "set";
        bool irq = arguments.contains("irq");
        bool vector = arguments.contains("vector");

        if ((int)arguments.contains("address") + (int)irq + (int)vector != 1)
            return {{"error", "Give exactly one of address, vector or irq"}};

        if (irq || vector)
        {
            if (irq && arguments.contains("source"))
                return {{"error", "source goes with vector, not irq"}};

            if (arguments.contains("end_address") || arguments.contains("type") || arguments.contains("space"))
                return {{"error", "end_address, type and space go with address"}};

            int line = arguments.value("irq", -1);
            int number = arguments.value("vector", -1);
            std::string source = arguments.value("source", "any");
            bool enabled = arguments.value("enabled", true);

            if (!set)
                return irq ? m_debugAdapter.ClearIRQBreakpoint(line) : m_debugAdapter.ClearInterruptBreakpoint(number, source);

            json result = irq ? m_debugAdapter.SetIRQBreakpoint(line) : m_debugAdapter.SetInterruptBreakpoint(number, source);

            if (result.contains("error"))
                return result;

            if (irq)
                m_debugAdapter.EnableIRQBreakpoint(line, enabled);
            else
                m_debugAdapter.EnableInterruptBreakpoint(number, source, enabled);

            result["enabled"] = enabled;
            return result;
        }

        if (arguments.contains("source"))
            return {{"error", "source goes with vector"}};

        u8 type = 0;
        u8 space = 0;
        u32 start = 0;
        u32 end = 0;
        bool has_end = arguments.contains("end_address");

        if (!ParseBreakpointType(arguments, type, space, error) ||
            !ParseBreakpointAddress(m_debugAdapter, arguments["address"], space, start, error) ||
            (has_end && !ParseBreakpointAddress(m_debugAdapter, arguments["end_address"], space, end, error)))
            return {{"error", error}};

        if (!set)
            return m_debugAdapter.RemoveBreakpoint(start, end, has_end, type, space);

        if (!has_end)
            end = start;

        if (start > end)
            return {{"error", "address must be <= end_address"}};

        bool range = start != end;
        bool enabled = arguments.value("enabled", true);
        json result = m_debugAdapter.SetBreakpoint(start, end, range, type, space);

        if (result.contains("error"))
            return result;

        if (!enabled)
            m_debugAdapter.EnableBreakpoint(start, end, range, type, space, false);

        result["enabled"] = enabled;
        return result;
    }
    // Memory
    else if (normalizedTool == "list_memory_areas")
    {
        return m_debugAdapter.ListMemoryAreas();
    }
    else if (normalizedTool == "read_memory")
    {
        int area = arguments["area"];
        int size = arguments["size"];

        if (size < 1)
            return {{"error", "size must be 1-65536 bytes"}};

        return m_debugAdapter.ReadMemory(area, arguments["offset"], (size_t)size);
    }
    else if (normalizedTool == "write_memory")
    {
        std::vector<u8> data;
        int repeat = arguments.value("repeat", 1);

        if (!ParseHexBytes(arguments["bytes"], data))
            return {{"error", "Invalid byte format"}};

        if ((repeat < 1) || ((u64)data.size() * (u64)repeat > 0x100000))
            return {{"error", "repeat must be 1 or more, at most 1 MB in total"}};

        std::vector<u8> pattern = data;
        data.reserve(pattern.size() * repeat);

        for (int i = 1; i < repeat; i++)
            data.insert(data.end(), pattern.begin(), pattern.end());

        return m_debugAdapter.WriteMemory(arguments["area"], arguments["offset"], data);
    }
    else if (normalizedTool == "write_io_port")
    {
        u32 port = 0;
        u32 value = 0;

        if (!ParseHexArgument(arguments, "port", &port))
            return {{"error", "Invalid port format"}};

        if (!ParseHexArgument(arguments, "value", &value))
            return {{"error", "Invalid value format"}};

        return m_debugAdapter.WriteIOPort(port, value, arguments.value("size", 8));
    }
    else if (normalizedTool == "translate_address")
    {
        return m_debugAdapter.TranslateAddress(arguments["address"]);
    }
    else if (normalizedTool == "memory_selection")
    {
        bool has_range = arguments.contains("start_address");

        if (has_range != arguments.contains("end_address"))
            return {{"error", "Give start_address and end_address together"}};

        if (!has_range)
            return m_debugAdapter.GetMemorySelection(arguments["area"]);

        u32 start_address = 0;
        u32 end_address = 0;

        if (!ParseHexArgument(arguments, "start_address", &start_address))
            return {{"error", "Invalid start_address format"}};

        if (!ParseHexArgument(arguments, "end_address", &end_address))
            return {{"error", "Invalid end_address format"}};

        json result = m_debugAdapter.SelectMemoryRange(arguments["area"], start_address, end_address);
        return result.contains("error") ? result : m_debugAdapter.GetMemorySelection(arguments["area"]);
    }
    else if ((normalizedTool == "memory_bookmarks") || (normalizedTool == "memory_watches"))
    {
        bool watch = normalizedTool == "memory_watches";
        std::string action = arguments["action"];
        u32 offset = 0;

        if (action == "list")
            return watch ? m_debugAdapter.ListMemoryWatches(arguments["area"]) :
                m_debugAdapter.ListMemoryBookmarks(arguments["area"]);

        if (!arguments.contains("address"))
            return {{"error", "address is required to " + action}};

        if (!ParseHexArgument(arguments, "address", &offset))
            return {{"error", "Invalid address format"}};

        if (action == "remove")
            return watch ? m_debugAdapter.RemoveMemoryWatch(arguments["area"], offset) :
                m_debugAdapter.RemoveMemoryBookmark(arguments["area"], offset);

        if (watch)
            return m_debugAdapter.AddMemoryWatch(arguments["area"], offset, arguments.value("notes", ""),
                arguments.value("size", 8), arguments.value("freeze", false));

        return m_debugAdapter.AddMemoryBookmark(arguments["area"], offset, arguments.value("name", ""));
    }
    else if (normalizedTool == "memory_search_capture")
    {
        return m_debugAdapter.MemorySearchCapture(arguments["area"], arguments);
    }
    else if (normalizedTool == "memory_search")
    {
        int area = arguments["area"];
        std::string op = arguments["operator"];
        std::string compare_type = arguments["compare_type"];
        u64 compare_value = arguments.value("compare_value", (u64)0);
        std::string data_type = arguments.value("data_type", "unsigned");
        return m_debugAdapter.MemorySearch(area, op, compare_type, compare_value, data_type);
    }
    else if (normalizedTool == "memory_find")
    {
        bool has_hex_bytes = arguments.contains("hex_bytes");
        bool has_text = arguments.contains("text");

        if (has_hex_bytes == has_text)
            return {{"error", "Exactly one of hex_bytes or text is required"}};

        std::string value = has_text ? arguments["text"].get<std::string>() : arguments["hex_bytes"].get<std::string>();
        bool case_sensitive = arguments.value("case_sensitive", true);
        return m_debugAdapter.MemoryFind(arguments["area"], value, has_text, case_sensitive, arguments);
    }
    // CPU
    else if (normalizedTool == "get_i386_status")
    {
        return m_debugAdapter.GetI386Status();
    }
    else if (normalizedTool == "get_i386_descriptors")
    {
        return m_debugAdapter.GetI386Descriptors(arguments.value("table", ""), arguments.value("start", 0),
            arguments.value("count", 64));
    }
    else if (normalizedTool == "get_page_directory")
    {
        return m_debugAdapter.GetPageDirectory(arguments.value("index", -1));
    }
    else if (normalizedTool == "write_i386_register")
    {
        u32 value = 0;

        if (!ParseHexArgument(arguments, "value", &value))
            return {{"error", "Invalid value format"}};

        return m_debugAdapter.WriteI386Register(arguments["name"], value);
    }
    // Disassembly
    else if (normalizedTool == "get_disassembly")
    {
        McpAddress end_address;
        int count = arguments.value("count", 0);
        std::string code_size = arguments.value("code_size", "auto");

        if (!arguments.contains("start_address"))
        {
            address = McpAddress();
            address.segment_register = -1;
            address.linear = m_debugAdapter.GetCurrentLinearPC();
        }
        else if (!m_debugAdapter.ParseAddress(arguments["start_address"], address, error))
            return {{"error", error}};

        if (count == 0 && !arguments.contains("end_address"))
            return {{"error", "Give end_address or count"}};

        if (count != 0 && arguments.contains("end_address"))
            return {{"error", "Give end_address or count, not both"}};

        if (count == 0)
        {
            if (!m_debugAdapter.ParseAddress(arguments["end_address"], end_address, error))
                return {{"error", error}};

            if (address.linear > end_address.linear)
                return {{"error", "start_address must be <= end_address"}};

            if ((u64)end_address.linear - address.linear + 1 > 0x10000)
                return {{"error", "Address range too large; maximum is 0x10000 bytes"}};
        }
        else
            end_address.linear = address.linear;

        return m_debugAdapter.GetDisassembly(address, end_address.linear, count,
            code_size == "16" ? 16 : code_size == "32" ? 32 : 0, arguments.value("resolve_symbols", false),
            arguments.value("detailed", false));
    }
    else if (normalizedTool == "get_call_stack")
    {
        return m_debugAdapter.ListCallStack();
    }
    else if (normalizedTool == "disassembler_bookmarks")
    {
        std::string action = arguments["action"];

        if (action == "list")
            return m_debugAdapter.ListDisassemblerBookmarks();

        if (!arguments.contains("address"))
            return {{"error", "address is required to " + action}};

        if (!m_debugAdapter.ParseAddress(arguments["address"], address, error))
            return {{"error", error}};

        if (action == "remove")
            return m_debugAdapter.RemoveDisassemblerBookmark(address.linear);

        return m_debugAdapter.AddDisassemblerBookmark(address.linear, arguments.value("name", ""));
    }
    // Symbols
    else if (normalizedTool == "symbols")
    {
        std::string action = arguments["action"];

        if (action == "load")
        {
            if (!arguments.contains("file_path"))
                return {{"error", "file_path is required to load"}};

            return m_debugAdapter.LoadSymbols(arguments["file_path"], arguments.value("program", false));
        }

        if (action == "list")
        {
            if ((int)arguments.contains("filter") + (int)arguments.contains("name") + (int)arguments.contains("address") > 1)
                return {{"error", "Give one of filter, name or address"}};

            if (arguments.contains("address"))
            {
                if (!m_debugAdapter.ParseAddress(arguments["address"], address, error))
                    return {{"error", error}};

                return m_debugAdapter.LookupSymbolAtAddress(address.linear);
            }

            if (arguments.contains("name"))
                return m_debugAdapter.LookupSymbolByName(arguments["name"], false);

            return m_debugAdapter.ListSymbols(arguments.value("filter", ""), arguments.value("start", 0),
                arguments.value("count", 200));
        }

        if (!arguments.contains("address"))
            return {{"error", "address is required to " + action}};

        if (!m_debugAdapter.ParseAddress(arguments["address"], address, error))
            return {{"error", error}};

        if (action == "remove")
            return m_debugAdapter.RemoveSymbol(address.linear);

        if (!arguments.contains("name"))
            return {{"error", "name is required to add"}};

        return m_debugAdapter.AddSymbol(address.linear, arguments["name"]);
    }
    // Program
    else if (normalizedTool == "run_program")
    {
        return m_debugAdapter.RunProgram(arguments.value("command", ""), arguments.value("stop_at_entry", false));
    }
    else if (normalizedTool == "relaunch_game")
    {
        return m_debugAdapter.RelaunchGame();
    }
    else if (normalizedTool == "get_program_status")
    {
        return m_debugAdapter.GetProgramStatus();
    }
    else if (normalizedTool == "get_program_output")
    {
        u64 since = arguments.contains("since") && arguments["since"].is_number_unsigned() ?
            arguments["since"].get<u64>() : 0;
        return m_debugAdapter.GetProgramOutput(since, arguments.value("max_bytes", 16384));
    }
    else if (normalizedTool == "get_dos_status")
    {
        return m_debugAdapter.GetDosStatus();
    }
    // System hardware
    else if (normalizedTool == "get_pic_status")
    {
        return m_debugAdapter.GetPICStatus();
    }
    else if (normalizedTool == "get_pit_status")
    {
        return m_debugAdapter.GetPITStatus();
    }
    else if (normalizedTool == "get_fdc_status")
    {
        return m_debugAdapter.GetFDCStatus();
    }
    else if (normalizedTool == "get_ide_status")
    {
        return m_debugAdapter.GetIDEStatus();
    }
    else if (normalizedTool == "get_dma_status")
    {
        return m_debugAdapter.GetDMAStatus();
    }
    else if (normalizedTool == "get_system_status")
    {
        return m_debugAdapter.GetSystemStatus();
    }
    else if (normalizedTool == "get_rtc_status")
    {
        return m_debugAdapter.GetRTCStatus();
    }
    else if (normalizedTool == "get_serial_status")
    {
        return m_debugAdapter.GetSerialStatus();
    }
    else if (normalizedTool == "get_parallel_status")
    {
        return m_debugAdapter.GetParallelStatus();
    }
    else if (normalizedTool == "get_network_status")
    {
        return m_debugAdapter.GetNetworkStatus();
    }
    else if (normalizedTool == "get_keyboard_status")
    {
        return m_debugAdapter.GetKeyboardStatus();
    }
    else if (normalizedTool == "get_bios_log")
    {
        return m_debugAdapter.GetBiosLog(arguments.value("max_bytes", DEBUG_CONSOLE_SIZE));
    }
    // Video hardware
    else if (normalizedTool == "get_crtc_status")
    {
        return m_debugAdapter.GetCRTCStatus();
    }
    else if (normalizedTool == "get_crtc_registers")
    {
        return m_debugAdapter.GetCRTCRegisters();
    }
    else if (normalizedTool == "write_crtc_register")
    {
        u32 value = 0;

        if (!arguments.contains("register") || !arguments["register"].is_number_integer())
            return {{"error", "register must be an integer 0-24"}};

        if (!ParseHexArgument(arguments, "value", &value) || (value > 0xFF))
            return {{"error", "Invalid value format"}};

        return m_debugAdapter.WriteCRTCRegister(arguments["register"].get<int>(), (u8)value);
    }
    else if (normalizedTool == "get_video_output_status")
    {
        return m_debugAdapter.GetVideoOutputStatus();
    }
    else if (normalizedTool == "get_voodoo_status")
    {
        return m_debugAdapter.GetVoodooStatus();
    }
    else if (normalizedTool == "get_voodoo_buffer")
    {
        return m_debugAdapter.GetVoodooBuffer(arguments.value("buffer", std::string("front")));
    }
    else if (normalizedTool == "get_vga_registers")
    {
        return m_debugAdapter.GetVGARegisters();
    }
    else if (normalizedTool == "get_palettes")
    {
        return m_debugAdapter.GetPalettes(arguments.value("palette", "all"));
    }
    else if (normalizedTool == "get_frame_buffer")
    {
        return m_debugAdapter.GetFrameBuffer(arguments.value("buffer", ""), arguments.value("pitch", 0),
            arguments.value("format", 0), arguments.value("start", -1));
    }
    else if (normalizedTool == "get_text_screen")
    {
        return m_debugAdapter.GetTextScreen(arguments.value("attributes", false));
    }
    // Audio hardware
    else if (normalizedTool == "get_sound_status")
    {
        return m_debugAdapter.GetSoundStatus();
    }
    else if (normalizedTool == "get_opl_status")
    {
        return m_debugAdapter.GetOPLStatus(arguments.value("chip", -1), arguments.value("channel", 0));
    }
    else if (normalizedTool == "get_opl_registers")
    {
        return m_debugAdapter.GetOPLRegisters(arguments.value("chip", 0), arguments.value("bank", 0));
    }
    else if (normalizedTool == "get_awe32_voices")
    {
        return m_debugAdapter.GetAWE32Voices(arguments.value("voice", -1), arguments.value("all", false));
    }
    else if (normalizedTool == "get_gus_voices")
    {
        return m_debugAdapter.GetGUSVoices(arguments.value("voice", -1), arguments.value("all", false));
    }
    else if (normalizedTool == "set_turbo")
    {
        if (!arguments.contains("turbo") || !arguments["turbo"].is_boolean())
            return {{"error", "turbo must be true or false"}};

        return m_debugAdapter.SetTurbo(arguments["turbo"].get<bool>());
    }
    else if (normalizedTool == "set_audio_mute")
    {
        if (!arguments.contains("mute") || !arguments["mute"].is_boolean())
            return {{"error", "mute must be true or false"}};

        return m_debugAdapter.SetAudioMute(arguments.value("source", ""), arguments.value("channel", 0),
            arguments["mute"].get<bool>());
    }
    // CD-ROM and floppy hardware
    else if (normalizedTool == "get_cdrom_status")
    {
        json result = m_debugAdapter.GetCDROMStatus();
        result["audio"] = m_debugAdapter.GetCDROMAudioStatus();
        result["playlist"] = m_debugAdapter.ListCdromPlaylist();
        return result;
    }
    else if (normalizedTool == "list_cdrom_tracks")
    {
        return m_debugAdapter.ListCDROMTracks();
    }
    else if (normalizedTool == "read_cdrom_sector")
    {
        if (!arguments.contains("lba") || !arguments["lba"].is_number_integer() || arguments["lba"].get<s64>() < 0)
            return {{"error", "lba must be a non-negative integer"}};

        return m_debugAdapter.ReadCDROMSector((u32)arguments["lba"].get<s64>(), arguments.value("mode", "user"));
    }
    else if (normalizedTool == "read_floppy_sector")
    {
        if (!arguments.contains("sector"))
            return m_debugAdapter.ListFloppySectors(arguments.value("drive", -1), arguments.value("cylinder", -1),
                arguments.value("head", -1));

        return m_debugAdapter.ReadFloppySector(arguments.value("drive", -1), arguments.value("cylinder", -1),
            arguments.value("head", -1), arguments.value("sector", -1));
    }
    else if (normalizedTool == "insert_floppy")
    {
        json write_protected = arguments.contains("write_protected") ? arguments["write_protected"] : json();
        return m_debugAdapter.InsertFloppy(arguments.value("drive", -1), arguments.value("file_path", ""), write_protected);
    }
    else if (normalizedTool == "create_blank_floppy")
    {
        return m_debugAdapter.CreateBlankFloppy(arguments.value("drive", -1), arguments.value("file_path", ""),
            arguments.value("type", "1440kb"), arguments.value("formatted", true));
    }
    else if (normalizedTool == "eject_floppy")
    {
        return m_debugAdapter.EjectFloppy(arguments.value("drive", -1));
    }
    else if (normalizedTool == "swap_floppies")
    {
        return m_debugAdapter.SwapFloppies();
    }
    else if (normalizedTool == "get_game_info")
    {
        return m_debugAdapter.GetGameInfo();
    }
    else if (normalizedTool == "attach_hard_disk")
    {
        json write_protected = arguments.contains("write_protected") ? arguments["write_protected"] : json();
        json create_size_mb = arguments.contains("create_size_mb") ? arguments["create_size_mb"] : json();
        return m_debugAdapter.AttachHardDisk(arguments.value("id", -1), arguments.value("file_path", ""), write_protected,
            create_size_mb, arguments.value("formatted", true));
    }
    else if (normalizedTool == "detach_hard_disk")
    {
        return m_debugAdapter.DetachHardDisk(arguments.value("id", -1));
    }
    else if (normalizedTool == "flush_hard_disks")
    {
        return m_debugAdapter.FlushHardDisks();
    }
    else if (normalizedTool == "save_hard_disk")
    {
        return m_debugAdapter.SaveHardDisk(arguments.value("id", -1), arguments.value("file_path", ""),
            arguments.value("descriptor", false));
    }
    else if (normalizedTool == "read_hard_disk_sector")
    {
        return m_debugAdapter.ReadHardDiskSector(arguments.value("id", -1), arguments.value("lba", (s64)-1));
    }
    else if (normalizedTool == "set_floppy_write_protect")
    {
        if (!arguments.contains("write_protected") || !arguments["write_protected"].is_boolean())
            return {{"error", "write_protected must be true or false"}};

        return m_debugAdapter.SetFloppyWriteProtect(arguments.value("drive", -1), arguments["write_protected"].get<bool>());
    }
    // Media
    else if (normalizedTool == "get_media_info")
    {
        return m_debugAdapter.GetMediaInfo();
    }
    else if (normalizedTool == "list_recent_media")
    {
        return m_debugAdapter.ListRecentMedia();
    }
    else if (normalizedTool == "load_media")
    {
        return {{"error", "load_media must be handled by the MCP manager"}};
    }
    else if (normalizedTool == "cdrom_tray")
    {
        std::string action = arguments["action"];

        if (arguments.contains("index") || arguments.contains("file_path"))
            return {{"error", "index and file_path go with insert"}};

        if (action == "eject")
            return m_debugAdapter.EjectCdrom();

        if (action == "close")
            return m_debugAdapter.CloseCdromTray();

        return {{"error", "cdrom_tray insert must be handled by the MCP manager"}};
    }
    // Trace and profiler
    else if (normalizedTool == "get_trace_log")
    {
        u32 types = 0;
        u32 pc_first = 0;
        u32 pc_last = 0xFFFFFFFFU;

        if (arguments.contains("types"))
        {
            const json& list = arguments["types"];

            for (json::const_iterator it = list.begin(); it != list.end(); ++it)
            {
                std::string name = it->get<std::string>();
                u32 mask = name == "mark" ? TRACE_FLAG_MARK : 0;

                for (int i = 0; i < k_mcp_trace_filter_count; i++)
                {
                    std::string filter = k_mcp_trace_filters[i].name;

                    if (filter.compare(0, filter.find('.'), name) == 0 && filter.find('.') == name.size())
                        mask |= 1U << k_mcp_trace_filters[i].type;
                }

                if (mask == 0)
                    return {{"error", "Unknown trace type: " + name}};

                types |= mask;
            }
        }

        if (arguments.contains("pc_range"))
        {
            std::string range = arguments.value("pc_range", "");
            size_t dash = range.find('-');

            if (dash == std::string::npos || !ParseHexText(range.substr(0, dash), &pc_first) ||
                !ParseHexText(range.substr(dash + 1), &pc_last) || pc_first > pc_last)
                return {{"error", "Invalid pc_range, use start-end in hex"}};
        }

        return m_debugAdapter.GetTraceLog(arguments.value("start", (s64)-100), arguments.value("count", 100), types,
            arguments.value("contains", ""), pc_first, pc_last, arguments.value("compact", false));
    }
    else if (normalizedTool == "set_trace_log")
    {
        bool enabled = arguments["enabled"];
        u32 flags = TRACE_FLAG_CPU | TRACE_FLAG_CPU_INTERRUPT;
        u32 event_filters[TRACE_TYPE_COUNT] = {};
        event_filters[TRACE_CPU_INTERRUPT] = TRACE_CPU_INTERRUPT_EVENT_DEFAULT;
        event_filters[TRACE_IO] = TRACE_IO_EVENT_ALL;
        event_filters[TRACE_PIC] = TRACE_PIC_EVENT_DEFAULT;
        event_filters[TRACE_TIMER] = TRACE_TIMER_EVENT_DEFAULT;
        event_filters[TRACE_DMA] = TRACE_DMA_EVENT_DEFAULT;
        event_filters[TRACE_VIDEO] = TRACE_VIDEO_EVENT_DEFAULT;
        event_filters[TRACE_FM] = TRACE_FM_EVENT_DEFAULT;
        event_filters[TRACE_PCM] = TRACE_PCM_EVENT_DEFAULT;
        event_filters[TRACE_MIXER] = TRACE_MIXER_EVENT_DEFAULT;
        event_filters[TRACE_MIDI] = TRACE_MIDI_EVENT_DEFAULT;
        event_filters[TRACE_CDROM] = TRACE_CDROM_EVENT_DEFAULT;
        event_filters[TRACE_FDC] = TRACE_FDC_EVENT_DEFAULT;
        event_filters[TRACE_IDE] = TRACE_IDE_EVENT_ALL;
        event_filters[TRACE_KEYBOARD] = TRACE_KEYBOARD_EVENT_DEFAULT;
        event_filters[TRACE_INPUT] = TRACE_INPUT_EVENT_DEFAULT;
        event_filters[TRACE_SERIAL] = TRACE_SERIAL_EVENT_DEFAULT;
        event_filters[TRACE_PARALLEL] = TRACE_PARALLEL_EVENT_DEFAULT;
        event_filters[TRACE_SYSTEM] = TRACE_SYSTEM_EVENT_DEFAULT;
        event_filters[TRACE_GUS] = TRACE_GUS_EVENT_ALL;
        event_filters[TRACE_AWE32] = TRACE_AWE32_EVENT_DEFAULT;
        event_filters[TRACE_VOODOO] = TRACE_VOODOO_EVENT_ALL;
        event_filters[TRACE_NET] = TRACE_NET_EVENT_DEFAULT;

        if (enabled && arguments.contains("filters"))
        {
            flags = 0;

            for (int i = 0; i < TRACE_TYPE_COUNT; i++)
                event_filters[i] = 0;

            const json& filters = arguments["filters"];

            for (json::const_iterator it = filters.begin(); it != filters.end(); ++it)
            {
                std::string filter = it->get<std::string>();

                if (!parse_trace_filter(filter, &flags, event_filters))
                {
                    json streams = json::array();

                    for (int i = 0; i < k_mcp_trace_filter_count; i++)
                        streams.push_back(k_mcp_trace_filters[i].name);

                    return {{"error", "Unknown trace filter: " + filter + ", use a group or one of streams"},
                        {"streams", streams}};
                }
            }

            if (flags == 0)
                return {{"error", "At least one trace filter is required"}};
        }

        std::string output = arguments.value("output", "");
        std::string memory_size = arguments.value("memory_size", "");
        std::string disk_size = arguments.value("disk_size", "");
        std::string output_path = arguments.value("output_path", "");
        std::string vblank_watch_address = arguments.value("vblank_watch_address", "");
        std::string vblank_watch_operation = arguments.value("vblank_watch_operation", "");

        if (arguments.contains("keep_across_resets"))
            m_debugAdapter.SetTraceKeepAcrossResets(arguments.value("keep_across_resets", true));

        if (enabled && (arguments.contains("code") || arguments.contains("ports") || arguments.contains("interrupts")) &&
            !m_debugAdapter.SetTraceCaptureFilters(arguments.value("code", ""), arguments.value("ports", ""),
            arguments.value("interrupts", "")))
            return {{"error", "Invalid code, ports or interrupts filter: up to 4 hex ranges or ! ranges, ports "
                "with :r or :w, up to 8 vectors with :AH or :AX"}};

        return m_debugAdapter.SetTraceLog(enabled, flags, output, memory_size, disk_size, output_path, event_filters,
            vblank_watch_address, vblank_watch_operation);
    }
    else if (normalizedTool == "set_profiler")
    {
        return m_debugAdapter.SetProfiler(arguments.value("action", ""));
    }
    else if (normalizedTool == "get_profiler_data")
    {
        return m_debugAdapter.GetProfilerData(arguments.value("sort", "inclusive"), arguments.value("count", 50),
            arguments.value("filter", ""));
    }
    // Capture
    else if (normalizedTool == "get_audio_samples")
    {
        return m_audio.Read(arguments);
    }
    else if (normalizedTool == "get_screenshot")
    {
        return m_debugAdapter.GetScreenshot();
    }
    else if (normalizedTool == "start_video_recording")
    {
        std::string file_path = arguments.value("file_path", "");
        int scale = arguments.value("scale", 0);
        std::string aspect_ratio = arguments.value("aspect_ratio", "");
        std::string quality = arguments.value("quality", "");
        return m_debugAdapter.StartVideoRecording(file_path, scale, aspect_ratio, quality);
    }
    else if (normalizedTool == "stop_video_recording")
    {
        return m_debugAdapter.StopVideoRecording();
    }
    // Save states
    else if (normalizedTool == "list_save_state_slots")
    {
        return m_debugAdapter.ListSaveStateSlots();
    }
    else if ((normalizedTool == "save_state") || (normalizedTool == "load_state"))
    {
        bool save = normalizedTool == "save_state";

        if (arguments.contains("slot") && arguments.contains("file_path"))
            return {{"error", "Give slot or file_path, not both"}};

        if (arguments.contains("file_path"))
            return save ? m_debugAdapter.SaveStateFile(arguments["file_path"]) :
                m_debugAdapter.LoadStateFile(arguments["file_path"]);

        if (arguments.contains("slot"))
        {
            json slot = m_debugAdapter.SelectSaveStateSlot(arguments["slot"]);

            if (slot.contains("error"))
                return slot;
        }

        return save ? m_debugAdapter.SaveState() : m_debugAdapter.LoadState();
    }
    // Rewind
    else if (normalizedTool == "get_rewind_status")
    {
        return m_debugAdapter.GetRewindStatus();
    }
    else if (normalizedTool == "rewind_seek")
    {
        return m_debugAdapter.RewindSeek(arguments["snapshot"]);
    }
#if defined(REWIND_CHECK)
    else if (normalizedTool == "rewind_check")
    {
        return m_debugAdapter.RewindCheck(arguments.value("normal_mode", false), arguments.value("pop_seconds", 0.0));
    }
#endif
    // Input
    else if (normalizedTool == "joystick_set")
    {
        return m_debugAdapter.JoystickSet(arguments);
    }
    else if ((normalizedTool == "keyboard_type") || (normalizedTool == "mouse_move") ||
        (normalizedTool == "mouse_click") || (normalizedTool == "debug_step_frame") ||
        (normalizedTool == "controller_macro"))
    {
        return {{"error", normalizedTool + " must be handled by the MCP manager"}};
    }
    else if (normalizedTool == "get_input_state")
    {
        return m_debugAdapter.GetInputState();
    }
    else if (normalizedTool == "keyboard_key")
    {
        return m_debugAdapter.KeyboardKey(arguments["key"], arguments["action"],
            arguments.contains("modifiers") ? arguments["modifiers"] : json());
    }
    else if (normalizedTool == "get_key_map")
    {
        return m_debugAdapter.GetKeyMap();
    }
    else if (normalizedTool == "set_key_binding")
    {
        return m_debugAdapter.SetKeyBinding(arguments["host"], arguments["keys"]);
    }
    else if (normalizedTool == "set_key_mapping")
    {
        return m_debugAdapter.SetKeyMapping(arguments["enabled"]);
    }
    else if (normalizedTool == "host_key")
    {
        return m_debugAdapter.HostKey(arguments["key"], arguments["action"]);
    }
    else if (normalizedTool == "open_key_mapper")
    {
        return m_debugAdapter.SetKeyMapperOpen(true);
    }
    else if (normalizedTool == "close_key_mapper")
    {
        return m_debugAdapter.SetKeyMapperOpen(false);
    }
    else
        return {{"error", "Unknown tool: " + toolName}};
}

void McpServer::SendResponse(const json& response)
{
    std::string line = response.dump(-1, ' ', false, json::error_handler_t::replace);
    m_transport->send(line);
}

void McpServer::SendError(const json& id, int code, const std::string& message, const json& data)
{
    json error;
    error["jsonrpc"] = "2.0";
    error["id"] = id;
    error["error"] = {
        {"code", code},
        {"message", message}
    };

    if (!data.empty() && !data.is_null())
    {
        error["error"]["data"] = data;
    }

    Log("[MCP] Sending error: %s", error.dump().c_str());

    SendResponse(error);
}

void McpServer::RejectOrSendError(bool notification, const json& id, int code, const std::string& message)
{
    if (notification)
        m_transport->reject_notification();
    else
        SendError(id, code, message);
}

void McpServer::LoadResources()
{
    m_resources.clear();
    m_resourceMap.clear();

    char exe_path[1024];
    get_executable_path(exe_path, sizeof(exe_path));

    if (exe_path[0] == '\0')
        return;

    std::string base_path = exe_path;
    std::string resourcesPath = base_path + "/mcp/resources";

    LoadResourcesFromCategory("hardware", resourcesPath + "/hardware/toc.json");
}

static bool IsValidResourceName(const std::string& name)
{
    if (name.empty() || name == "." || name == "..")
        return false;

    for (size_t i = 0; i < name.size(); i++)
    {
        unsigned char character = (unsigned char)name[i];

        if (character < 0x20 || character == 0x7F || character == '/' || character == '\\')
            return false;
    }

    return true;
}

void McpServer::LoadResourcesFromCategory(const std::string& category, const std::string& tocPath)
{
    std::ifstream file;
    open_ifstream_utf8(file, tocPath.c_str(), std::ios::in);

    if (!file.is_open())
    {
        Log("[MCP] Warning: Resources TOC file not found: %s", tocPath.c_str());
        return;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();
    bool read_error = file.bad();
    file.close();

    if (read_error)
    {
        Log("[MCP] Warning: Failed to read resources TOC file: %s", tocPath.c_str());
        return;
    }

    if (!json::accept(content))
    {
        Log("[MCP] Warning: Invalid JSON in resources TOC file: %s", tocPath.c_str());
        return;
    }

    json toc = json::parse(content);

    if (!toc.contains("toc") || !toc["toc"].is_array())
    {
        Log("[MCP] Warning: Invalid TOC format in resources TOC file: %s", tocPath.c_str());
        return;
    }

    std::string tocDir = tocPath.substr(0, tocPath.find_last_of("/\\"));

    for (size_t i = 0; i < toc["toc"].size(); i++)
    {
        const json& item = toc["toc"][i];

        if (!item.is_object() || !item.contains("uri") || !item["uri"].is_string() ||
            !item.contains("title") || !item["title"].is_string() ||
            (item.contains("description") && !item["description"].is_string()) ||
            (item.contains("mimeType") && !item["mimeType"].is_string()))
        {
            Log("[MCP] Warning: Invalid resource entry %d in TOC file: %s", (int)i, tocPath.c_str());
            continue;
        }

        std::string name = item["uri"].get<std::string>();

        if (!IsValidResourceName(name))
        {
            Log("[MCP] Warning: Invalid resource name in TOC file: %s", tocPath.c_str());
            continue;
        }

        ResourceInfo resource;
        resource.uri = "geardox://" + category + "/" + name;
        resource.title = item["title"].get<std::string>();
        resource.description = item.contains("description") ? item["description"].get<std::string>() : "";
        resource.mimeType = item.contains("mimeType") ? item["mimeType"].get<std::string>() : "text/plain";
        resource.filePath = tocDir + "/" + name + ".md";

        if (m_resourceMap.find(resource.uri) != m_resourceMap.end())
        {
            Log("[MCP] Warning: Duplicate resource URI in TOC file: %s", resource.uri.c_str());
            continue;
        }

        m_resources.push_back(resource);
        m_resourceMap[resource.uri] = resource;
    }
}

bool McpServer::ReadFileContents(const std::string& filePath, std::string& content)
{
    content.clear();
    std::ifstream file;
    open_ifstream_utf8(file, filePath.c_str(), std::ios::in | std::ios::binary | std::ios::ate);

    if (!file.is_open())
    {
        Log("[MCP] Warning: Failed to open resource file: %s", filePath.c_str());
        return false;
    }

    std::streamoff file_size = file.tellg();

    if (file_size < 0)
    {
        Log("[MCP] Warning: Failed to read resource file: %s", filePath.c_str());
        return false;
    }

    content.resize((size_t)file_size);
    file.seekg(0, std::ios::beg);

    if (!file || (!content.empty() && !file.read(&content[0], (std::streamsize)content.size())))
    {
        Log("[MCP] Warning: Failed to read resource file: %s", filePath.c_str());
        content.clear();
        return false;
    }

    return true;
}

void McpServer::HandleResourcesList(const json& request)
{
    const json& id = request["id"];

    json resources = json::array();

    for (const ResourceInfo& resource : m_resources)
    {
        json resourceJson;
        resourceJson["uri"] = resource.uri;
        resourceJson["name"] = resource.title;
        resourceJson["title"] = resource.title;
        resourceJson["description"] = resource.description;
        resourceJson["mimeType"] = resource.mimeType;

        resources.push_back(resourceJson);
    }

    json response;
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["result"] = {
        {"resources", resources}
    };

    SendResponse(response);
}

void McpServer::HandleResourceTemplatesList(const json& request)
{
    json response;
    response["jsonrpc"] = "2.0";
    response["id"] = request["id"];
    response["result"] = {
        {"resourceTemplates", json::array()}
    };

    SendResponse(response);
}

void McpServer::HandleResourcesRead(const json& request)
{
    const json& id = request["id"];

    if (!request.contains("params") || !request["params"].contains("uri") || !request["params"]["uri"].is_string())
    {
        SendError(id, MCP_ERROR_INVALID_PARAMS, "Invalid params: uri must be a string");
        return;
    }

    std::string uri = request["params"]["uri"];

    std::map<std::string, ResourceInfo>::const_iterator it = m_resourceMap.find(uri);

    if (it == m_resourceMap.end())
    {
        SendError(id, MCP_ERROR_RESOURCE_NOT_FOUND, "Resource not found", {{"uri", uri}});
        return;
    }

    const ResourceInfo& resource = it->second;
    std::string content;

    if (!ReadFileContents(resource.filePath, content))
    {
        SendError(id, MCP_ERROR_INTERNAL, "Failed to read resource", {{"uri", uri}});
        return;
    }

    json response;
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["result"] = {
        {"contents", json::array({
            {
                {"uri", resource.uri},
                {"mimeType", resource.mimeType},
                {"text", content}
            }
        })}
    };

    SendResponse(response);
}
