/**
 * @file doc_regs.h
 * @brief Apple IIgs Ensoniq DOC Sound Chip Definitions
 *
 * Defines registers and constants for the Ensoniq 5503 DOC
 * (Digital Oscillator Chip) used in the Apple IIgs for
 * wavetable synthesis audio.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef DOC_REGS_H
#define DOC_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * DOC I/O Registers ($C03C-$C03F)
 *===========================================================================*/

#define DOC_SOUND_CTRL      0xC03C  /* Sound control register */
#define DOC_SOUND_DATA      0xC03D  /* Sound data register */
#define DOC_SOUND_ADDR_LO   0xC03E  /* Sound address low */
#define DOC_SOUND_ADDR_HI   0xC03F  /* Sound address high */

/*===========================================================================
 * Sound Control Register ($C03C) Bits
 *===========================================================================*/

/* Ledger DSM-15.  IO_REGISTER_REFERENCE.md:156-166, marked VERIFIED against the
 * Apple IIGS Hardware Reference: bit 7 is Busy and bit 6 is DOC/RAM access.
 * These two were swapped.  AUTO_INC at 0x20 matches the reference exactly,
 * which is what identifies this as a swap of the pair rather than the whole
 * field being shifted. */
#define DOC_CTRL_AUTO_INC   0x20    /* Auto-increment address pointer */
#define DOC_CTRL_RAM_ACCESS 0x40    /* 0 = DOC registers, 1 = sound RAM */
#define DOC_CTRL_BUSY       0x80    /* DOC is busy (read-only) */

/* Volume levels (bits 0-3) */
#define DOC_CTRL_VOL_MASK   0x0F    /* Volume mask */
#define DOC_CTRL_VOL_MAX    0x0F    /* Maximum volume */
#define DOC_CTRL_VOL_OFF    0x00    /* Volume off */

/*===========================================================================
 * DOC Internal Registers (accessed via SOUND_ADDR/SOUND_DATA)
 *===========================================================================*/

/* Each oscillator has 8 registers at base + (osc * 32) */
#define DOC_OSC_FREQ_LO(osc)    (0xE000 + ((osc) << 5) + 0x00)  /* Frequency low */
#define DOC_OSC_FREQ_HI(osc)    (0xE000 + ((osc) << 5) + 0x02)  /* Frequency high */
#define DOC_OSC_VOL(osc)        (0xE000 + ((osc) << 5) + 0x04)  /* Volume */
#define DOC_OSC_WAVEDATA(osc)   (0xE000 + ((osc) << 5) + 0x06)  /* Waveform data pointer */
#define DOC_OSC_WAVESIZE(osc)   (0xE000 + ((osc) << 5) + 0x08)  /* Waveform size */
#define DOC_OSC_CTRL(osc)       (0xE000 + ((osc) << 5) + 0x0A)  /* Control register */
#define DOC_OSC_WAVEPTR(osc)    (0xE000 + ((osc) << 5) + 0x0C)  /* Current wave pointer */

/* Global DOC registers */
#define DOC_REG_ENABLE      0xE1E0  /* Oscillator enable register */
#define DOC_REG_IRQ_STATUS  0xE1E1  /* Interrupt status */

/*===========================================================================
 * Oscillator Control Register Bits
 *===========================================================================*/

#define DOC_OSC_HALT        0x01    /* Halt oscillator */
#define DOC_OSC_MODE_MASK   0x06    /* Mode select mask */
#define DOC_OSC_MODE_FREE   0x00    /* Free-running mode */
#define DOC_OSC_MODE_ONE    0x02    /* One-shot mode */
#define DOC_OSC_MODE_SYNC   0x04    /* Sync mode */
#define DOC_OSC_MODE_SWAP   0x06    /* Swap mode */
#define DOC_OSC_IRQ_ENABLE  0x08    /* Interrupt enable */
#define DOC_OSC_8BIT        0x00    /* 8-bit resolution */
#define DOC_OSC_CHANNEL     0x10    /* Output channel select */

/*===========================================================================
 * DOC Constants
 *===========================================================================*/

#define DOC_NUM_OSCILLATORS 32      /* Total oscillators available */
#define DOC_RAM_SIZE        0x10000 /* 64KB sound RAM */
#define DOC_RAM_BASE        0x0000  /* Sound RAM base address */
#define DOC_RAM_END         0xDFFF  /* Sound RAM end */

/* Waveform size constants */
#define DOC_WAVE_256        0x00    /* 256 bytes */
#define DOC_WAVE_512        0x01    /* 512 bytes */
#define DOC_WAVE_1K         0x02    /* 1024 bytes */
#define DOC_WAVE_2K         0x03    /* 2048 bytes */
#define DOC_WAVE_4K         0x04    /* 4096 bytes */
#define DOC_WAVE_8K         0x05    /* 8192 bytes */
#define DOC_WAVE_16K        0x06    /* 16384 bytes */
#define DOC_WAVE_32K        0x07    /* 32768 bytes */

/* Master clock and sample rate */
#define DOC_MASTER_CLOCK    894886  /* ~894.886 kHz master clock */
#define DOC_SAMPLE_RATE     26320   /* ~26.32 kHz sample rate */

/*===========================================================================
 * Sound Interrupt Flags
 *===========================================================================*/

#define DOC_IRQ_OSC0        0x01    /* Oscillator 0 interrupt */
#define DOC_IRQ_OSC1        0x02    /* Oscillator 1 interrupt */
#define DOC_IRQ_PENDING     0x80    /* Any interrupt pending */

/*===========================================================================
 * Helper Macros
 *===========================================================================*/

/**
 * Calculate frequency value for a given Hz
 * freq_reg = (desired_hz * 2^16) / (sample_rate / num_active_osc)
 */
#define DOC_HZ_TO_FREQ(hz, active_osc) \
    (((uint32_t)(hz) << 16) / (DOC_SAMPLE_RATE / (active_osc)))

/**
 * Calculate volume from 0-255 scale to DOC 0-15
 */
#define DOC_SCALE_VOLUME(vol) (((vol) >> 4) & 0x0F)

/**
 * Get oscillator pair (for stereo channels)
 */
#define DOC_OSC_PAIR(osc) ((osc) ^ 0x01)

/**
 * Check if DOC address is in RAM range
 */
#define DOC_IS_RAM_ADDR(addr) ((addr) < DOC_RAM_END)

/**
 * Check if DOC address is register space
 */
#define DOC_IS_REG_ADDR(addr) ((addr) >= 0xE000)

#ifdef __cplusplus
}
#endif

#endif /* DOC_REGS_H */
