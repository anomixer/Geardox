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

#ifndef VOODOO_REGS_H
#define VOODOO_REGS_H

#include "../common/common.h"

#define VOODOO_REGISTERS 256

static const int k_voodoo_status = 0x00;
static const int k_voodoo_intr_ctrl = 0x01;
static const int k_voodoo_vertex_ax = 0x02;
static const int k_voodoo_vertex_ay = 0x03;
static const int k_voodoo_vertex_bx = 0x04;
static const int k_voodoo_vertex_by = 0x05;
static const int k_voodoo_vertex_cx = 0x06;
static const int k_voodoo_vertex_cy = 0x07;
static const int k_voodoo_start_r = 0x08;
static const int k_voodoo_start_g = 0x09;
static const int k_voodoo_start_b = 0x0A;
static const int k_voodoo_start_z = 0x0B;
static const int k_voodoo_start_a = 0x0C;
static const int k_voodoo_start_s = 0x0D;
static const int k_voodoo_start_t = 0x0E;
static const int k_voodoo_start_w = 0x0F;
static const int k_voodoo_drdx = 0x10;
static const int k_voodoo_dgdx = 0x11;
static const int k_voodoo_dbdx = 0x12;
static const int k_voodoo_dzdx = 0x13;
static const int k_voodoo_dadx = 0x14;
static const int k_voodoo_dsdx = 0x15;
static const int k_voodoo_dtdx = 0x16;
static const int k_voodoo_dwdx = 0x17;
static const int k_voodoo_drdy = 0x18;
static const int k_voodoo_dgdy = 0x19;
static const int k_voodoo_dbdy = 0x1A;
static const int k_voodoo_dzdy = 0x1B;
static const int k_voodoo_dady = 0x1C;
static const int k_voodoo_dsdy = 0x1D;
static const int k_voodoo_dtdy = 0x1E;
static const int k_voodoo_dwdy = 0x1F;
static const int k_voodoo_triangle_cmd = 0x20;
static const int k_voodoo_fvertex_ax = 0x22;
static const int k_voodoo_fvertex_cy = 0x27;
static const int k_voodoo_fstart_r = 0x28;
static const int k_voodoo_fstart_g = 0x29;
static const int k_voodoo_fstart_b = 0x2A;
static const int k_voodoo_fstart_z = 0x2B;
static const int k_voodoo_fstart_a = 0x2C;
static const int k_voodoo_fstart_s = 0x2D;
static const int k_voodoo_fstart_t = 0x2E;
static const int k_voodoo_fstart_w = 0x2F;
static const int k_voodoo_fdrdx = 0x30;
static const int k_voodoo_fdsdx = 0x35;
static const int k_voodoo_fdtdx = 0x36;
static const int k_voodoo_fdwdx = 0x37;
static const int k_voodoo_fdrdy = 0x38;
static const int k_voodoo_fdsdy = 0x3D;
static const int k_voodoo_fdtdy = 0x3E;
static const int k_voodoo_fdwdy = 0x3F;
static const int k_voodoo_ftriangle_cmd = 0x40;
static const int k_voodoo_fbz_color_path = 0x41;
static const int k_voodoo_fog_mode = 0x42;
static const int k_voodoo_alpha_mode = 0x43;
static const int k_voodoo_fbz_mode = 0x44;
static const int k_voodoo_lfb_mode = 0x45;
static const int k_voodoo_clip_left_right = 0x46;
static const int k_voodoo_clip_low_y_high_y = 0x47;
static const int k_voodoo_nop_cmd = 0x48;
static const int k_voodoo_fastfill_cmd = 0x49;
static const int k_voodoo_swapbuffer_cmd = 0x4A;
static const int k_voodoo_fog_color = 0x4B;
static const int k_voodoo_za_color = 0x4C;
static const int k_voodoo_chroma_key = 0x4D;
static const int k_voodoo_chroma_range = 0x4E;
static const int k_voodoo_user_intr_cmd = 0x4F;
static const int k_voodoo_stipple = 0x50;
static const int k_voodoo_color0 = 0x51;
static const int k_voodoo_color1 = 0x52;
static const int k_voodoo_fbi_pixels_in = 0x53;
static const int k_voodoo_fbi_chroma_fail = 0x54;
static const int k_voodoo_fbi_zfunc_fail = 0x55;
static const int k_voodoo_fbi_afunc_fail = 0x56;
static const int k_voodoo_fbi_pixels_out = 0x57;
static const int k_voodoo_fog_table = 0x58;
static const int k_voodoo_fog_table_end = 0x77;
static const int k_voodoo_cmd_fifo_base = 0x78;
static const int k_voodoo_cmd_fifo_bump = 0x79;
static const int k_voodoo_cmd_fifo_read = 0x7A;
static const int k_voodoo_cmd_fifo_min = 0x7B;
static const int k_voodoo_cmd_fifo_max = 0x7C;
static const int k_voodoo_cmd_fifo_depth = 0x7D;
static const int k_voodoo_cmd_fifo_holes = 0x7E;
static const int k_voodoo_fbi_init4 = 0x80;
static const int k_voodoo_v_retrace = 0x81;
static const int k_voodoo_back_porch = 0x82;
static const int k_voodoo_video_dimensions = 0x83;
static const int k_voodoo_fbi_init0 = 0x84;
static const int k_voodoo_fbi_init1 = 0x85;
static const int k_voodoo_fbi_init2 = 0x86;
static const int k_voodoo_fbi_init3 = 0x87;
static const int k_voodoo_h_sync = 0x88;
static const int k_voodoo_v_sync = 0x89;
static const int k_voodoo_clut_data = 0x8A;
static const int k_voodoo_dac_data = 0x8B;
static const int k_voodoo_max_rgb_delta = 0x8C;
static const int k_voodoo_h_border = 0x8D;
static const int k_voodoo_v_border = 0x8E;
static const int k_voodoo_border_color = 0x8F;
static const int k_voodoo_hv_retrace = 0x90;
static const int k_voodoo_fbi_init5 = 0x91;
static const int k_voodoo_fbi_init6 = 0x92;
static const int k_voodoo_fbi_init7 = 0x93;
static const int k_voodoo_swap_history = 0x96;
static const int k_voodoo_triangles_out = 0x97;
static const int k_voodoo_setup_mode = 0x98;
static const int k_voodoo_setup_vx = 0x99;
static const int k_voodoo_setup_vy = 0x9A;
static const int k_voodoo_setup_argb = 0x9B;
static const int k_voodoo_setup_red = 0x9C;
static const int k_voodoo_setup_w0 = 0xA2;
static const int k_voodoo_setup_w1 = 0xA5;
static const int k_voodoo_setup_tw1 = 0xA7;
static const int k_voodoo_setup_draw = 0xA8;
static const int k_voodoo_setup_begin = 0xA9;
static const int k_voodoo_blt_src_base = 0xB0;
static const int k_voodoo_blt_dst_base = 0xB1;
static const int k_voodoo_blt_strides = 0xB2;
static const int k_voodoo_blt_src_chroma = 0xB3;
static const int k_voodoo_blt_dst_chroma = 0xB4;
static const int k_voodoo_blt_clip_x = 0xB5;
static const int k_voodoo_blt_clip_y = 0xB6;
static const int k_voodoo_blt_src_xy = 0xB8;
static const int k_voodoo_blt_dst_xy = 0xB9;
static const int k_voodoo_blt_size = 0xBA;
static const int k_voodoo_blt_rop = 0xBB;
static const int k_voodoo_blt_color = 0xBC;
static const int k_voodoo_blt_command = 0xBE;
static const int k_voodoo_blt_data = 0xBF;
static const int k_voodoo_texture_mode = 0xC0;
static const int k_voodoo_tlod = 0xC1;
static const int k_voodoo_tdetail = 0xC2;
static const int k_voodoo_tex_base_addr = 0xC3;
static const int k_voodoo_tex_base_addr_1 = 0xC4;
static const int k_voodoo_tex_base_addr_2 = 0xC5;
static const int k_voodoo_tex_base_addr_3_8 = 0xC6;
static const int k_voodoo_trex_init0 = 0xC7;
static const int k_voodoo_trex_init1 = 0xC8;
static const int k_voodoo_ncc_table0 = 0xC9;
static const int k_voodoo_ncc_table1 = 0xD5;
static const int k_voodoo_ncc_table_end = 0xE0;

static const u8 k_voodoo_reg_fbi = 0x01;
static const u8 k_voodoo_reg_trex = 0x02;
static const u8 k_voodoo_reg_trex_always = 0x04;
static const u8 k_voodoo_reg_fifo = 0x08;
static const u8 k_voodoo_reg_float = 0x10;
static const u8 k_voodoo_reg_readable = 0x20;

static const u32 k_voodoo_status_fifo_free = 0x0000003F;
static const u32 k_voodoo_status_vretrace = 0x00000040;
static const u32 k_voodoo_status_fbi_busy = 0x00000080;
static const u32 k_voodoo_status_trex_busy = 0x00000100;
static const u32 k_voodoo_status_busy = 0x00000200;

static const u32 k_voodoo_fbz_cp_texture = 0x08000000;
static const u32 k_voodoo_fbz_cp_param_adjust = 0x04000000;
static const u32 k_voodoo2_fbz_cp_clamp = 0x10000000;

static const u32 k_voodoo_fbz_clip = 0x00000001;
static const u32 k_voodoo_fbz_chroma = 0x00000002;
static const u32 k_voodoo_fbz_stipple = 0x00000004;
static const u32 k_voodoo_fbz_wbuffer = 0x00000008;
static const u32 k_voodoo_fbz_depth = 0x00000010;
static const u32 k_voodoo_fbz_dither = 0x00000100;
static const u32 k_voodoo_fbz_rgb_write = 0x00000200;
static const u32 k_voodoo_fbz_aux_write = 0x00000400;
static const u32 k_voodoo_fbz_dither_2x2 = 0x00000800;
static const u32 k_voodoo_fbz_stipple_pattern = 0x00001000;
static const u32 k_voodoo_fbz_alpha_mask = 0x00002000;
static const u32 k_voodoo_fbz_depth_bias = 0x00010000;
static const u32 k_voodoo_fbz_y_origin = 0x00020000;
static const u32 k_voodoo_fbz_alpha_planes = 0x00040000;
static const u32 k_voodoo_fbz_dither_subtract = 0x00080000;
static const u32 k_voodoo_fbz_depth_source = 0x00100000;
static const u32 k_voodoo2_fbz_float_z = 0x00200000;

static const u32 k_voodoo2_fog_dither = 0x00000040;
static const u32 k_voodoo2_fog_zones = 0x00000080;

static const u32 k_voodoo2_chroma_union = 0x08000000;
static const u32 k_voodoo2_chroma_range = 0x10000000;

static const u32 k_voodoo_alpha_test = 0x00000001;
static const u32 k_voodoo_alpha_blend = 0x00000010;

static const u32 k_voodoo_lfb_pipeline = 0x00000100;
static const u32 k_voodoo_lfb_word_swap = 0x00000800;
static const u32 k_voodoo_lfb_byte_swizzle = 0x00001000;
static const u32 k_voodoo_lfb_y_origin = 0x00002000;
static const u32 k_voodoo_lfb_w_select = 0x00004000;
static const u32 k_voodoo_lfb_read_word_swap = 0x00008000;
static const u32 k_voodoo_lfb_read_byte_swizzle = 0x00010000;

static const u32 k_voodoo_init0_vga_pass = 0x00000001;
static const u32 k_voodoo_init0_graphics_reset = 0x00000002;
static const u32 k_voodoo_init0_fifo_reset = 0x00000004;
static const u32 k_voodoo_init0_swizzle = 0x00000008;
static const u32 k_voodoo_init0_lfb_mem_fifo = 0x00000800;
static const u32 k_voodoo_init0_tex_mem_fifo = 0x00001000;
static const u32 k_voodoo_init0_mem_fifo = 0x00002000;
static const u32 k_voodoo_init1_lfb_reads = 0x00000008;
static const u32 k_voodoo_init1_tiles = 0x000000F0;
static const u32 k_voodoo_init1_video_reset = 0x00000100;
static const u32 k_voodoo_init1_blank = 0x00001000;
static const u32 k_voodoo_init2_triple = 0x00000010;
static const u32 k_voodoo_init3_remap = 0x00000001;
static const u32 k_voodoo_init3_no_texture = 0x00000040;
static const u32 k_voodoo2_init5_double_x = 0x00100000;
static const u32 k_voodoo2_init5_double_y = 0x00200000;
static const u32 k_voodoo2_init1_24bpp = 0x00400000;
static const u32 k_voodoo2_init1_interleave = 0x00800000;
static const u32 k_voodoo2_init5_straps = 0x000041FF;
static const u32 k_voodoo2_init5_sli_strap = 0x00004000;
static const u32 k_voodoo2_init5_strap_values = 0x00000020;
static const u32 k_voodoo2_init7_straps = 0x000000FF;
static const u32 k_voodoo2_init7_strap_values = 0x000000A0;
static const u32 k_voodoo2_init7_cmd_fifo = 0x00000100;
static const u32 k_voodoo2_init7_off_screen = 0x00000200;
static const u32 k_voodoo2_init7_no_holes = 0x00000400;
static const u32 k_voodoo2_init7_chroma_trex = 0x00080000;
static const u32 k_voodoo2_trex_second_ras = 0x00004000;
static const int k_voodoo_config_select_shift = 23;
static const u32 k_voodoo2_config_chain = 0x00000040;
static const u32 k_voodoo2_config_revision = 0x00001111;

static const int k_voodoo2_vertex_x = 0;
static const int k_voodoo2_vertex_y = 1;
static const int k_voodoo2_vertex_red = 2;
static const int k_voodoo2_vertex_alpha = 5;
static const int k_voodoo2_vertex_z = 6;
static const int k_voodoo2_vertex_wb = 7;
static const int k_voodoo2_vertex_w0 = 8;
static const int k_voodoo2_vertex_s0 = 9;
static const int k_voodoo2_vertex_w1 = 11;
static const int k_voodoo2_vertex_s1 = 12;

static const u32 k_voodoo2_setup_rgb = 0x00000001;
static const u32 k_voodoo2_setup_alpha = 0x00000002;
static const u32 k_voodoo2_setup_z = 0x00000004;
static const u32 k_voodoo2_setup_wb = 0x00000008;
static const u32 k_voodoo2_setup_w0 = 0x00000010;
static const u32 k_voodoo2_setup_st0 = 0x00000020;
static const u32 k_voodoo2_setup_w1 = 0x00000040;
static const u32 k_voodoo2_setup_st1 = 0x00000080;
static const u32 k_voodoo2_setup_fan = 0x00010000;
static const u32 k_voodoo2_setup_cull = 0x00020000;
static const u32 k_voodoo2_setup_cull_negative = 0x00040000;
static const u32 k_voodoo2_setup_no_alternate = 0x00080000;

static const u32 k_voodoo2_swap_disable = 0x00000200;

static const u32 k_voodoo2_intr_hsync_start = 0x00000001;
static const u32 k_voodoo2_intr_hsync_end = 0x00000002;
static const u32 k_voodoo2_intr_vsync_start = 0x00000004;
static const u32 k_voodoo2_intr_vsync_end = 0x00000008;
static const u32 k_voodoo2_intr_fifo_full = 0x00000010;
static const u32 k_voodoo2_intr_user = 0x00000020;
static const u32 k_voodoo2_intr_enables = 0x0000003F;
static const int k_voodoo2_intr_flag_shift = 6;
static const u32 k_voodoo2_intr_flags = 0x00000FC0;
static const u32 k_voodoo2_intr_tag = 0x000FF000;
static const u32 k_voodoo2_intr_inactive = 0x80000000;

static const u32 k_voodoo2_blt_source_chroma = 0x00000400;
static const u32 k_voodoo2_blt_dest_chroma = 0x00001000;
static const u32 k_voodoo2_blt_source_tiled = 0x00004000;
static const u32 k_voodoo2_blt_dest_tiled = 0x00008000;
static const u32 k_voodoo2_blt_clip = 0x00010000;
static const u32 k_voodoo2_blt_transparent = 0x00020000;
static const u32 k_voodoo2_blt_start = 0x80000000;

static const u32 k_voodoo_enable_init_writes = 0x00000001;
static const u32 k_voodoo_enable_fifo_writes = 0x00000002;
static const u32 k_voodoo_enable_dac_read = 0x00000004;
static const u32 k_voodoo2_enable_read_only = 0x000FF000;
static const u32 k_voodoo2_enable_revision = 0x00014000;
static const u32 k_voodoo2_enable_interrupts = 0x00100000;
static const u32 k_voodoo2_enable_odd_lines = 0x00000800;
static const u32 k_voodoo2_enable_snoop = 0x00800000;

INLINE s32 voodoo_float_to_s32(u32 data, int fraction_bits)
{
    int exponent = (int)((data >> 23) & 0xFF) - 127 - 23 + fraction_bits;
    s32 result = (s32)((data & 0x7FFFFF) | 0x800000);

    if (exponent < 0)
        result = exponent > -32 ? result >> -exponent : 0;
    else
        result = exponent < 8 ? result << exponent : 0x7FFFFFFF;

    return (data & 0x80000000) != 0 ? -result : result;
}

INLINE s64 voodoo_float_to_s64(u32 data, int fraction_bits)
{
    int exponent = (int)((data >> 23) & 0xFF) - 127 - 23 + fraction_bits;
    s64 result = (s64)((data & 0x7FFFFF) | 0x800000);

    if (exponent < 0)
        result = exponent > -64 ? result >> -exponent : 0;
    else
        result = exponent < 40 ? result << exponent : 0x7FFFFFFFFFFFFFFFLL;

    return (data & 0x80000000) != 0 ? -result : result;
}

#endif /* VOODOO_REGS_H */
