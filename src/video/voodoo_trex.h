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

#ifndef VOODOO_TREX_H
#define VOODOO_TREX_H

#include <iostream>
#include "../common/common.h"

#define VOODOO_TREX_MEMORY_SIZE 0x200000
#define VOODOO_TREX_PAGES (VOODOO_TREX_MEMORY_SIZE >> 12)
#define VOODOO2_TREX_MEMORY_SIZE 0x400000
#define VOODOO2_TREX_UNITS 2
#define VOODOO2_TEXTURE_SIZE (VOODOO2_TREX_MEMORY_SIZE * VOODOO2_TREX_UNITS)
#define VOODOO2_TEXTURE_PAGES (VOODOO2_TEXTURE_SIZE >> 12)
#define VOODOO_TREX_NCC_WORDS 12
#define VOODOO_TREX_LODS 9

class StateSerializer;

class VoodooTrex
{
public:
    struct VoodooTrex_State
    {
        u32 texture_mode;
        u32 tlod;
        u32 tdetail;
        u32 tex_base[4];
        u32 trex_init[2];
        u32 ncc[2][VOODOO_TREX_NCC_WORDS];
        u32 palette[256];
        s64 start_s;
        s64 start_t;
        s64 start_w;
        s64 dsdx;
        s64 dtdx;
        s64 dwdx;
        s64 dsdy;
        s64 dtdy;
        s64 dwdy;
    };

    struct VoodooTrex_Texture
    {
        const u32* lookup;
        u32 texture_mode;
        u32 format;
        u32 lod_offset[VOODOO_TREX_LODS];
        u32 lod_mask;
        u32 width_mask;
        u32 height_mask;
        s32 lod_min;
        s32 lod_max;
        s32 lod_bias;
        s32 detail_max;
        s32 detail_bias;
        s32 detail_scale;
        bool replace;
        bool dynamic_lookup;
        u8 rgb_form;
        u8 alpha_form;
        u32 split_filter;
        bool zero_fraction;
    };

    struct VoodooTrex_Lod
    {
        s32 base;
        double dsdx;
        double dsdy;
        double dtdx;
        double dtdy;
        double dwdx;
        double dwdy;
    };

public:
    VoodooTrex();
    ~VoodooTrex();
    void Init(int model, u8* memory, u8* dirty_pages);
    void Reset();
    void WriteRegister(int reg, u32 value);
    u32 DecodeTextureWrite(u32 offset, u32& value, u32& start, bool& wide);
    const VoodooTrex_Texture* GetTexture();
    u8* GetMemory();
    u32 GetMemorySize() const;
    u32 GetConfigOutput() const;
    bool IsConfigOutput() const;
    void SetDirtyTracking(bool enabled);
    u8* GetDirtyPages();
    void ClearDirtyPages();
    VoodooTrex_State* GetState();
    void SaveState(std::ostream& stream);
    void LoadState(std::istream& stream);

    static bool NeedsUpstream(const VoodooTrex_Texture& texture);
    static s32 GetLodBase(s64 dsdx, s64 dsdy, s64 dtdx, s64 dtdy);
    static s32 Log2(double value, int fraction_bits);
    template<int model>
    static u32 FetchTexel(const VoodooTrex_Texture& texture, const u8* memory, double iters, double itert, double iterw,
        const VoodooTrex_Lod& lod_params, u32 dither, s32& lod);
    template<int model, bool bilinear>
    static u32 FetchFiltered(const VoodooTrex_Texture& texture, const u8* memory, double iters, double itert,
        double iterw, const VoodooTrex_Lod& lod_params, u32 dither, s32& lod);
    template<int model>
    static u32 Combine(const VoodooTrex_Texture& texture, u32 local, u32 other, s32 lod);
    static u32 CombineChain(const VoodooTrex_Texture& texture, u32 local, u32 other, s32 lod);
    static u32 FetchSplit(const VoodooTrex_Texture& texture, const u8* memory, double iters, double itert, double iterw,
        const VoodooTrex_Lod& lod_params, u32 dither, s32& lod);

private:
    static s32 GetMipLevel(const VoodooTrex_Texture& texture, s32 lod);
    static void GetCoordinates(const VoodooTrex_Texture& texture, double iters, double itert, double iterw,
        const VoodooTrex_Lod& lod_params, u32 dither, s32& s, s32& t, s32& lod);
    template<int model>
    static u32 ReadTexel(const u32* lookup, const u8* memory, u32 base, u32 index, u32 format);
    template<int model>
    static u32 SamplePoint(const VoodooTrex_Texture& texture, const u8* memory, s32 s, s32 t, s32 ilod);
    template<int model>
    static u32 SampleBilinear(const VoodooTrex_Texture& texture, const u8* memory, s32 s, s32 t, s32 ilod);
    void UpdateTexture();
    void UpdateNCC(int table);
    void WritePalette(u32 index, u32 value);
    static u8 GetCombineForm(u32 field, bool alpha, bool trilinear);
    void BuildLookups();
    void Serialize(StateSerializer& serializer);
    void SanitizeState();

private:
    VoodooTrex_State m_state;
    VoodooTrex_Texture m_texture;
    int m_model;
    u8* m_memory;
    u32 m_memory_size;
    u32 m_pages;
    bool m_texture_dirty;
    bool m_dirty_tracking;
    u8* m_dirty_pages;
    u32 m_lookup_332[256];
    u32 m_lookup_a8[256];
    u32 m_lookup_i8[256];
    u32 m_lookup_ai44[256];
    u32 m_lookup_zero[256];
    u32 m_lookup_ncc[2][256];
    u32 m_lookup_palette[256];
    u32 m_lookup_palette_alpha[256];
    u32 m_lookup_565[65536];
    u32 m_lookup_1555[65536];
    u32 m_lookup_4444[65536];
};

static const u8 k_voodoo_trex_general = 0;
static const u8 k_voodoo_trex_local = 1;
static const u8 k_voodoo_trex_other = 2;
static const u8 k_voodoo_trex_modulate = 3;

#include "voodoo_trex_inline.h"

#endif /* VOODOO_TREX_H */
