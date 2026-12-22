/*
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#ifndef __COMMON_H__
#define __COMMON_H__

#define ror(dest, value, shift) dest = ((value) >> shift) | ((value) << (32 - shift))

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdarg.h>
#include <time.h>
#include <sys/time.h>

// Huge thanks to pollux for the heads up on using native file I/O
// functions on PSP for vastly improved memstick performance.

    #include "SDL.h"

    #define function_cc

    #include <stdint.h>
    typedef unsigned long long int u64;
    typedef signed long long int s64;


    #define stdio_file_open_read "rb"
    #define stdio_file_open_write "wb"

#define float_to_fp16_16(value) (uint32_t)((value)*65536.0)

#define fp16_16_to_float(value) (float)((value) / 65536.0)

#define u32_to_fp16_16(value) ((value) << 16)

#define fp16_16_to_u32(value) ((value) >> 16)

#define fp16_16_fractional_part(value) ((value)&0xFFFF)

#define float_to_fp8_24(value) (uint32_t)((value)*16777216.0)

#define fp8_24_fractional_part(value) ((value)&0xFFFFFF)

#define fixed_div(numerator, denominator, bits) (((numerator * (1 << bits)) + (denominator / 2)) / denominator)

#include <unistd.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "SDL.h"
#include "cpu.h"
#include "memory.h"
#include "video.h"
#include "input.h"
#include "sound.h"
#include "main.h"
#include "menu.h"
#include "zip.h"
#include "cheat.h"

int SDL_ChangeShaderCode(const char *n);

#endif
