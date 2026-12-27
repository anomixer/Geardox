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

#ifndef VOODOO_TREX_INLINE_H
#define VOODOO_TREX_INLINE_H

#include "voodoo_trex.h"

INLINE u8* VoodooTrex::GetMemory()
{
    return m_memory;
}

INLINE u32 VoodooTrex::GetMemorySize() const
{
    return m_memory_size;
}

INLINE bool VoodooTrex::IsConfigOutput() const
{
    return (m_state.trex_init[1] & 0x40000) != 0;
}

INLINE VoodooTrex::VoodooTrex_State* VoodooTrex::GetState()
{
    return &m_state;
}

INLINE u8* VoodooTrex::GetDirtyPages()
{
    return m_dirty_pages;
}

INLINE const VoodooTrex::VoodooTrex_Texture* VoodooTrex::GetTexture()
{
    if (m_texture_dirty)
        UpdateTexture();

    return &m_texture;
}

INLINE s32 VoodooTrex::Log2(double value, int fraction_bits)
{
    static const u8 k_log2_fraction[128] =
    {
        0, 2, 5, 8, 11, 14, 16, 19, 22, 25, 27, 30, 33, 35, 38, 40,
        43, 46, 48, 51, 53, 56, 58, 61, 63, 65, 68, 70, 73, 75, 77, 80,
        82, 84, 87, 89, 91, 93, 96, 98, 100, 102, 104, 106, 109, 111, 113, 115,
        117, 119, 121, 123, 125, 127, 129, 132, 134, 136, 138, 140, 141, 143, 145, 147,
        149, 151, 153, 155, 157, 159, 161, 162, 164, 166, 168, 170, 172, 173, 175, 177,
        179, 181, 182, 184, 186, 188, 189, 191, 193, 194, 196, 198, 200, 201, 203, 205,
        206, 208, 209, 211, 213, 214, 216, 218, 219, 221, 222, 224, 225, 227, 229, 230,
        232, 233, 235, 236, 238, 239, 241, 242, 244, 245, 247, 248, 250, 251, 253, 254
    };

    if (value < 0.0)
        return 0;

    u64 bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    u32 top = (u32)(bits >> 45);
    s32 exponent = (s32)(top >> 7) - 1023 - fraction_bits;

    return (s32)((u32)exponent << 8) | k_log2_fraction[top & 127];
}

INLINE s32 VoodooTrex::GetLodBase(s64 dsdx, s64 dsdy, s64 dtdx, s64 dtdy)
{
    double sx = (double)dsdx;
    double sy = (double)dsdy;
    double tx = (double)dtdx;
    double ty = (double)dtdy;
    double texdx = sx * sx + tx * tx;
    double texdy = sy * sy + ty * ty;

    return Log2(MAX(texdx, texdy), 64) / 2;
}

INLINE void VoodooTrex::GetCoordinates(const VoodooTrex_Texture& texture, double iters, double itert, double iterw,
    const VoodooTrex_Lod& lod_params, u32 dither, s32& s, s32& t, s32& lod)
{
    u32 mode = texture.texture_mode;
    double recip = 0.0;
    double s_coord = 0.0;
    double t_coord = 0.0;

    if ((mode & 0x01) != 0)
    {
        recip = 1.0 / iterw;
        s_coord = iters * recip;
        t_coord = itert * recip;
        s = (s32)(s_coord * 256.0);
        t = (s32)(t_coord * 256.0);
    }
    else
    {
        s = (s32)(iters * (1.0 / (1 << 24)));
        t = (s32)(itert * (1.0 / (1 << 24)));
    }

    if (((mode & 0x08) != 0) && (iterw < 0.0))
    {
        s = 0;
        t = 0;
    }

    if (texture.lod_min == texture.lod_max)
    {
        lod = texture.lod_min;
        return;
    }

    lod = lod_params.base;

    if ((mode & 0x01) != 0)
    {
        double sx = lod_params.dsdx - s_coord * lod_params.dwdx;
        double tx = lod_params.dtdx - t_coord * lod_params.dwdx;
        double sy = lod_params.dsdy - s_coord * lod_params.dwdy;
        double ty = lod_params.dtdy - t_coord * lod_params.dwdy;
        double footprint = MAX(sx * sx + tx * tx, sy * sy + ty * ty) * recip * recip;
        lod = Log2(footprint, 0) / 2;
    }

    lod += texture.lod_bias;

    if ((mode & 0x10) != 0)
        lod += (s32)(dither << 6);

    lod = CLAMP(lod, texture.lod_min, texture.lod_max);
}

template<int model>
INLINE u32 VoodooTrex::ReadTexel(const u32* lookup, const u8* memory, u32 base, u32 index, u32 format)
{
    const u32 size = model == GDOX_VOODOO_2 ? VOODOO2_TREX_MEMORY_SIZE : VOODOO_TREX_MEMORY_SIZE;

    if (format < 8)
        return lookup[memory[(base + index) & (size - 1)]];

    u32 address = (base + index * 2) & (size - 2);
    u32 texel = read_u16_le(memory + address);

    if ((format >= 10) && (format <= 12))
        return lookup[texel];

    return (lookup[texel & 0xFF] & 0x00FFFFFF) | ((texel & 0xFF00) << 16);
}

template<int model>
INLINE u32 VoodooTrex::SamplePoint(const VoodooTrex_Texture& texture, const u8* memory, s32 s, s32 t, s32 ilod)
{
    u32 mode = texture.texture_mode;
    s32 smax = (s32)(texture.width_mask >> ilod);
    s32 tmax = (s32)(texture.height_mask >> ilod);
    s >>= ilod + 8;
    t >>= ilod + 8;

    if ((mode & 0x40) != 0)
        s = CLAMP(s, 0, smax);

    if ((mode & 0x80) != 0)
        t = CLAMP(t, 0, tmax);

    u32 index = (u32)((t & tmax) * (smax + 1) + (s & smax));
    return ReadTexel<model>(texture.lookup, memory, texture.lod_offset[ilod], index, texture.format);
}

template<int model>
INLINE u32 VoodooTrex::SampleBilinear(const VoodooTrex_Texture& texture, const u8* memory, s32 s, s32 t, s32 ilod)
{
    u32 mode = texture.texture_mode;
    s32 smax = (s32)(texture.width_mask >> ilod);
    s32 tmax = (s32)(texture.height_mask >> ilod);
    s >>= ilod;
    t >>= ilod;
    s -= 0x80;
    t -= 0x80;

    u32 sfrac = (u32)s & 0xF0;
    u32 tfrac = (u32)t & 0xF0;
    s >>= 8;
    t >>= 8;
    s32 s1 = s + 1;
    s32 t1 = t + 1;

    if ((mode & 0x40) != 0)
    {
        if (s < 0)
        {
            s = 0;
            s1 = 0;
        }
        else if (s >= smax)
        {
            s = smax;
            s1 = smax;
        }
    }

    if ((mode & 0x80) != 0)
    {
        if (t < 0)
        {
            t = 0;
            t1 = 0;
        }
        else if (t >= tmax)
        {
            t = tmax;
            t1 = tmax;
        }
    }

    s &= smax;
    s1 &= smax;
    t = (t & tmax) * (smax + 1);
    t1 = (t1 & tmax) * (smax + 1);

    u32 base = texture.lod_offset[ilod];
    const u32* lookup = texture.lookup;
    u32 format = texture.format;
    u32 texel0 = ReadTexel<model>(lookup, memory, base, (u32)(t + s), format);
    u32 texel1 = ReadTexel<model>(lookup, memory, base, (u32)(t + s1), format);
    u32 texel2 = ReadTexel<model>(lookup, memory, base, (u32)(t1 + s), format);
    u32 texel3 = ReadTexel<model>(lookup, memory, base, (u32)(t1 + s1), format);

    u32 rb0 = (texel0 & 0x00FF00FF) + ((((texel1 & 0x00FF00FF) - (texel0 & 0x00FF00FF)) * sfrac) >> 8);
    u32 rb1 = (texel2 & 0x00FF00FF) + ((((texel3 & 0x00FF00FF) - (texel2 & 0x00FF00FF)) * sfrac) >> 8);
    u32 ag0 = ((texel0 >> 8) & 0x00FF00FF) +
        (((((texel1 >> 8) & 0x00FF00FF) - ((texel0 >> 8) & 0x00FF00FF)) * sfrac) >> 8);
    u32 ag1 = ((texel2 >> 8) & 0x00FF00FF) +
        (((((texel3 >> 8) & 0x00FF00FF) - ((texel2 >> 8) & 0x00FF00FF)) * sfrac) >> 8);
    rb0 = (rb0 & 0x00FF00FF) + ((((rb1 & 0x00FF00FF) - (rb0 & 0x00FF00FF)) * tfrac) >> 8);
    ag0 = (ag0 & 0x00FF00FF) + ((((ag1 & 0x00FF00FF) - (ag0 & 0x00FF00FF)) * tfrac) >> 8);

    return ((ag0 << 8) & 0xFF00FF00) | (rb0 & 0x00FF00FF);
}

INLINE s32 VoodooTrex::GetMipLevel(const VoodooTrex_Texture& texture, s32 lod)
{
    s32 ilod = lod >> 8;
    ilod += (s32)((~texture.lod_mask >> ilod) & 1);
    return MIN(ilod, VOODOO_TREX_LODS - 1);
}

template<int model>
INLINE u32 VoodooTrex::FetchTexel(const VoodooTrex_Texture& texture, const u8* memory, double iters, double itert,
    double iterw, const VoodooTrex_Lod& lod_params, u32 dither, s32& lod)
{
    s32 s;
    s32 t;
    GetCoordinates(texture, iters, itert, iterw, lod_params, dither, s, t, lod);

    s32 ilod = GetMipLevel(texture, lod);
    u32 mode = texture.texture_mode;
    bool magnify = lod == texture.lod_min;

    if ((magnify && ((mode & 0x04) == 0)) || (!magnify && ((mode & 0x02) == 0)))
        return SamplePoint<model>(texture, memory, s, t, ilod);

    return SampleBilinear<model>(texture, memory, s, t, ilod);
}

template<int model, bool bilinear>
INLINE u32 VoodooTrex::FetchFiltered(const VoodooTrex_Texture& texture, const u8* memory, double iters, double itert,
    double iterw, const VoodooTrex_Lod& lod_params, u32 dither, s32& lod)
{
    s32 s;
    s32 t;
    GetCoordinates(texture, iters, itert, iterw, lod_params, dither, s, t, lod);

    s32 ilod = GetMipLevel(texture, lod);

    if (bilinear)
        return SampleBilinear<model>(texture, memory, s, t, ilod);

    return SamplePoint<model>(texture, memory, s, t, ilod);
}

template<int model>
INLINE u32 VoodooTrex::Combine(const VoodooTrex_Texture& texture, u32 local, u32 other, s32 lod)
{
    u32 mode = texture.texture_mode;
    s32 local_c[4] = { (s32)(local & 0xFF), (s32)((local >> 8) & 0xFF), (s32)((local >> 16) & 0xFF), (s32)(local >> 24) };
    s32 other_c[4] = { (s32)(other & 0xFF), (s32)((other >> 8) & 0xFF), (s32)((other >> 16) & 0xFF), (s32)(other >> 24) };
    s32 detail = 0;

    if (texture.detail_bias > lod)
    {
        detail = ((texture.detail_bias - lod) << texture.detail_scale) >> 8;
        detail = MIN(model == GDOX_VOODOO_2 ? detail : (s32)(u8)detail, texture.detail_max);
    }

    u32 result = 0;

    for (int i = 0; i < 4; i++)
    {
        bool alpha = i == 3;
        u32 shift = alpha ? 9 : 0;
        s32 color = ((mode >> (12 + shift)) & 0x01) != 0 ? 0 : other_c[i];

        if (((mode >> (13 + shift)) & 0x01) != 0)
            color -= local_c[i];

        s32 factor;

        switch ((mode >> (14 + shift)) & 0x07)
        {
            case 1:
                factor = local_c[i];
                break;
            case 2:
                factor = other_c[3];
                break;
            case 3:
                factor = local_c[3];
                break;
            case 4:
                factor = detail;
                break;
            case 5:
                factor = (model == GDOX_VOODOO_2) && texture.zero_fraction ? 0 : lod & 0xFF;
                break;
            default:
                factor = 0;
                break;
        }

        bool reverse = ((mode >> (17 + shift)) & 0x01) != 0;

        if ((model == GDOX_VOODOO_2) && ((mode & 0x40000000) != 0) && ((lod & 0x100) != 0))
            reverse = !reverse;

        if (!reverse)
            factor ^= 0xFF;

        color = (color * (factor + 1)) >> 8;

        u32 add = (mode >> (18 + shift)) & 0x03;

        if (alpha)
            color += add != 0 ? local_c[3] : 0;
        else if (add == 1)
            color += local_c[i];
        else if (add == 2)
            color += local_c[3];

        color = CLAMP(color, 0, 255);

        if (((mode >> (20 + shift)) & 0x01) != 0)
            color ^= 0xFF;

        result |= (u32)color << (i * 8);
    }

    return result;
}

INLINE bool VoodooTrex::NeedsUpstream(const VoodooTrex_Texture& texture)
{
    u32 rgb = (texture.texture_mode >> 12) & 0x1FF;
    u32 alpha = (texture.texture_mode >> 21) & 0x1FF;
    return ((rgb & 0x01) == 0) || ((alpha & 0x01) == 0) || ((rgb & 0x1C) == 0x08) || ((alpha & 0x1C) == 0x08);
}

INLINE u32 VoodooTrex::CombineChain(const VoodooTrex_Texture& texture, u32 local, u32 other, s32 lod)
{
    u32 rgb_form = texture.rgb_form;
    u32 alpha_form = texture.alpha_form;

    if ((rgb_form == k_voodoo_trex_general) || (alpha_form == k_voodoo_trex_general))
        return Combine<GDOX_VOODOO_2>(texture, local, other, lod);

    u32 result;

    if (rgb_form == k_voodoo_trex_modulate)
    {
        result = (((other & 0xFF) * ((local & 0xFF) + 1)) >> 8) |
            ((((other >> 8) & 0xFF) * (((local >> 8) & 0xFF) + 1)) & 0xFF00) |
            (((((other >> 16) & 0xFF) * (((local >> 16) & 0xFF) + 1)) & 0xFF00) << 8);
    }
    else
        result = (rgb_form == k_voodoo_trex_local ? local : other) & 0x00FFFFFF;

    if (alpha_form == k_voodoo_trex_modulate)
        return result | ((((other >> 24) * ((local >> 24) + 1)) & 0xFF00) << 16);

    return result | ((alpha_form == k_voodoo_trex_local ? local : other) & 0xFF000000);
}

INLINE u32 VoodooTrex::FetchSplit(const VoodooTrex_Texture& texture, const u8* memory, double iters, double itert,
    double iterw, const VoodooTrex_Lod& lod_params, u32 dither, s32& lod)
{
    if (texture.split_filter == 0)
        return FetchTexel<GDOX_VOODOO_2>(texture, memory, iters, itert, iterw, lod_params, dither, lod);

    s32 s;
    s32 t;
    GetCoordinates(texture, iters, itert, iterw, lod_params, dither, s, t, lod);

    s32 ilod = GetMipLevel(texture, lod);
    u32 filter = texture.split_filter >> (lod == texture.lod_min ? 1 : 0);
    bool rgb = (filter & 0x01) != 0;
    bool alpha = (filter & 0x04) != 0;
    u32 point = !rgb || !alpha ? SamplePoint<GDOX_VOODOO_2>(texture, memory, s, t, ilod) : 0;
    u32 bilinear = rgb || alpha ? SampleBilinear<GDOX_VOODOO_2>(texture, memory, s, t, ilod) : 0;

    return ((rgb ? bilinear : point) & 0x00FFFFFF) | ((alpha ? bilinear : point) & 0xFF000000);
}

#endif /* VOODOO_TREX_INLINE_H */
