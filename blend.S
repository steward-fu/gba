@ SPDX-License-Identifier: GPL-2.0-or-later

    .align 2
    .fpu neon
    .global expand_blend

@ NEON version of expand_blend
@
@ Input:
@   r0 = screen_src_ptr  (uint32_t pixel pairs: low = top, high = bottom)
@   r1 = screen_dest_ptr (uint16_t RGB565)
@   r2 = start
@   r3 = end
@
@ 8 pixels per iteration:
@   - palette lookups (gather) are done with ARM ldrh, packed into d regs
@   - the 0x04000200 blend test, per-channel multiply/add, >>4 and
@     saturation (vmin) are done in NEON on 8 x u16 lanes
@ When blend_a + blend_b <= 16 no channel can exceed its max, so vmin is a
@ no-op and one loop covers both the saturating and non-saturating cases
@ (bit-exact with the original scalar code).
@ The remaining (count % 8) pixels go through the original scalar loop.

6:
  .word io_registers
  .word palette_ram_converted
  .word 0x04000200                @ combine test mask
  .word 0x07E0F81F                @ clamp mask
  .word 0x000003FE                @ palette index mask
  .word 0x08010020                @ saturation mask

@ gather 4 pixels: tops -> d_top, bottoms -> d_bot
@ uses r5-r9, r11, r12; r10 = 0x3FE, r14 = palette_ram_converted
#define gather4(d_top, d_bot)                                                 ;\
  ldmia r0!, { r5, r6, r7, r8 }                                              ;\
  and r9, r10, r5, lsl #1                                                    ;\
  and r5, r10, r5, lsr #15                                                   ;\
  and r11, r10, r6, lsl #1                                                   ;\
  and r6, r10, r6, lsr #15                                                   ;\
  ldrh r9, [r14, r9]                                                         ;\
  ldrh r5, [r14, r5]                                                         ;\
  ldrh r11, [r14, r11]                                                       ;\
  ldrh r6, [r14, r6]                                                         ;\
  orr r9, r9, r11, lsl #16                                                   ;\
  orr r5, r5, r6, lsl #16                                                    ;\
  and r11, r10, r7, lsl #1                                                   ;\
  and r7, r10, r7, lsr #15                                                   ;\
  and r12, r10, r8, lsl #1                                                   ;\
  and r8, r10, r8, lsr #15                                                   ;\
  ldrh r11, [r14, r11]                                                       ;\
  ldrh r7, [r14, r7]                                                         ;\
  ldrh r12, [r14, r12]                                                       ;\
  ldrh r8, [r14, r8]                                                         ;\
  orr r11, r11, r12, lsl #16                                                 ;\
  orr r7, r7, r8, lsl #16                                                    ;\
  vmov d_top, r9, r11                                                        ;\
  vmov d_bot, r5, r7                                                         ;\

expand_blend:
  stmdb sp!, { r4, r5, r6, r7, r8, r9, r10, r11, r14 }

  add r0, r0, r2, lsl #2          @ screen_src_ptr += start
  add r1, r1, r2, lsl #1          @ screen_dest_ptr += start
  sub r2, r3, r2                  @ r2 = end - start
  ldr r3, 6b                      @ r3 = io_registers
  ldrh r3, [r3, #0x52]            @ r3 = bldalpha
  mov r4, r3, lsr #8              @ r4 = bldalpha >> 8
  and r3, r3, #0x1F               @ r3 = blend_a
  and r4, r4, #0x1F               @ r4 = blend_b
  cmp r3, #16                     @ if(blend_a > 16)
  movgt r3, #16                   @   blend_a = 16
  cmp r4, #16                     @ if(blend_b > 16)
  movgt r4, #16                   @   blend_b = 16

  ldr r14, 6b + 4                 @ r14 = palette_ram_converted
  ldr r10, 6b + 16                @ r10 = 0x000003FE

  cmp r2, #8
  blt 7f                          @ fewer than 8 pixels: scalar only

  vdup.16 q14, r3                 @ q14 = blend_a
  vdup.16 q15, r4                 @ q15 = blend_b
  vmov.i16 q13, #0x1F             @ 5 bit channel max
  vmov.i16 q12, #0x3F             @ 6 bit channel max

8:
  @ q0 = low halves (top index + flags), q1 = high halves (bottom)
  vld2.16 { d0, d1, d2, d3 }, [r0]

  gather4(d16, d18)               @ pixels 0-3 (advances r0)
  gather4(d17, d19)               @ pixels 4-7 (q8 = top, q9 = bottom)

  @ blend test: (pair & 0x04000200) == 0x04000200
  @ low half bit 9, high half bit 10 -> move both to bit 15
  vshl.i16 q0, q0, #6
  vshl.i16 q1, q1, #5
  vand q0, q0, q1
  vshr.s16 q0, q0, #15            @ q0 = 0xFFFF where blending

  @ blue (bits 0-4)
  vand q2, q8, q13
  vand q3, q9, q13
  vmul.i16 q2, q2, q14
  vmla.i16 q2, q3, q15
  vshr.u16 q2, q2, #4
  vmin.u16 q2, q2, q13

  @ green (bits 5-10)
  vshr.u16 q3, q8, #5
  vshr.u16 q10, q9, #5
  vand q3, q3, q12
  vand q10, q10, q12
  vmul.i16 q3, q3, q14
  vmla.i16 q3, q10, q15
  vshr.u16 q3, q3, #4
  vmin.u16 q3, q3, q12

  @ red (bits 11-15)
  vshr.u16 q10, q8, #11
  vshr.u16 q11, q9, #11
  vmul.i16 q10, q10, q14
  vmla.i16 q10, q11, q15
  vshr.u16 q10, q10, #4
  vmin.u16 q10, q10, q13

  vsli.16 q2, q3, #5              @ pack RGB565
  vsli.16 q2, q10, #11

  vbsl q0, q2, q8                 @ blend ? blended : top
  vst1.16 { d0, d1 }, [r1]!

  sub r2, r2, #8
  cmp r2, #8
  bge 8b

7:
  cmp r2, #0
  beq 9f

  @ scalar tail (saturating loop is exact for all blend_a/blend_b)
  ldr r12, 6b + 8                 @ r12 = 0x04000200
  ldr r11, 6b + 12                @ r11 = 0x07E0F81F
  ldr r9, 6b + 20                 @ r9 = 0x08010020

4:
  ldr r5, [r0], #4                @ r5 = pixel_pair, screen_src_ptr++
  and r6, r5, r12                 @ r6 = r5 & 0x04000200
  cmp r6, r12                     @ if(r6 != 0x4000200)
  bne 5f                          @   goto no_blend

  and r6, r10, r5, lsl #1         @ r6 = (pixel_pair & 0x1FF) << 1
  ldrh r6, [r14, r6]              @ r6 = pixel_top
  orr r6, r6, r6, lsl #16         @ r6 = pixel_top | (pixel_top << 16)
  and r6, r6, r11                 @ r6 = pixel_top_dilated

  and r5, r10, r5, lsr #15        @ r5 = ((pixel_pair >> 16) & 0x1FF) << 1
  ldrh r5, [r14, r5]              @ r5 = pixel_bottom
  orr r5, r5, r5, lsl #16         @ r5 = pixel_bottom | (pixel_bottom << 16)
  and r5, r5, r11                 @ r5 = pixel_bottom_dilated

  mul r5, r4, r5                  @ r5 = pixel_bottom * blend_b = bottom_mul
  mla r5, r3, r6, r5              @ r5 = (pixel_top * blend_a) + bottom_mul

  and r6, r9, r5, lsr #4          @ r6 = saturation bits
  orr r6, r6, r6, lsr #1          @ propogate saturation down msb
  orr r6, r6, r6, lsr #2          @ propogate down next two bits
  orr r6, r6, r6, lsr #3          @ propogate down next three bits
  orr r5, r6, r5, lsr #4          @ mask over result w/saturation

  and r5, r11, r5                 @ r5 = (color_dilated >> 4) & 0x07E0F81F
  orr r5, r5, r5, lsr #16         @ r5 = color_dilated | (color_dilated >> 16)
  strh r5, [r1], #2               @ *screen_dest_ptr = r5, screen_dest_ptr++

  subs r2, r2, #1                 @ counter--
  bne 4b                          @ go again
  b 9f

5:
  and r5, r10, r5, lsl #1         @ r5 = (pixel_pair & 0x1FF) << 1
  ldrh r5, [r14, r5]              @ r5 = pixel_top
  strh r5, [r1], #2               @ *screen_dest_ptr = r5, screen_dest_ptr++

  subs r2, r2, #1                 @ counter--
  bne 4b                          @ go again

9:
  ldmia sp!, { r4, r5, r6, r7, r8, r9, r10, r11, pc }

