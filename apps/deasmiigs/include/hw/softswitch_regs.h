/**
 * @file softswitch_regs.h
 * @brief Apple IIgs Soft Switch Register Definitions ($C000-$C0FF)
 *
 * Complete definitions for all Apple IIgs soft switches and I/O registers.
 * Includes symbol names, descriptions, and access flags.
 *
 * Part of Rosetta v2 Phase 1: IIgs Hardware Foundation
 */

#ifndef SOFTSWITCH_REGS_H
#define SOFTSWITCH_REGS_H

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Keyboard ($C000-$C01F)
 *===========================================================================*/

#define KEYBOARD        0xC000  /* Keyboard data (read) / 80STORE off (write) */
#define KBD             0xC000  /* Alias for KEYBOARD */
#define SS_80STORECLR   0xC000  /* 80STORE off (write) */
#define SS_80STORESET   0xC001  /* 80STORE on */
#define RDMAINRAM       0xC002  /* Read main RAM */
#define RDCARDRAM       0xC003  /* Read aux RAM */
#define WRMAINRAM       0xC004  /* Write main RAM */
#define WRCARDRAM       0xC005  /* Write aux RAM */
/* Ledger DSM-15.  These two were swapped.  docs/hardware/iigs/IO_REGISTER_REFERENCE.md
 * states $C006 turns INTCXROM OFF (slot ROM) and $C007 turns it ON (internal ROM).
 * The sibling pair $C00A/$C00B below is correct in all three files that define it,
 * which is what shows this is a flip rather than a house convention. */
#define SETSLOTCXROM    0xC006  /* INTCXROM off: peripheral-card ROM at $C100-$CFFF */
#define SETINTCXROM     0xC007  /* INTCXROM on:  internal ROM at $C100-$CFFF */
#define SETSTDZP        0xC008  /* Use main zero page */
#define SETALTZP        0xC009  /* Use aux zero page */
#define SETINTC3ROM     0xC00A  /* Use internal slot 3 ROM */
#define SETSLOTC3ROM    0xC00B  /* Use slot 3 ROM */
#define CLR80VID        0xC00C  /* 80-column mode off */
#define SET80VID        0xC00D  /* 80-column mode on */
#define CLRALTCHAR      0xC00E  /* Use primary character set */
#define SETALTCHAR      0xC00F  /* Use alternate character set */

#define KBDSTRB         0xC010  /* Keyboard strobe (clear keyboard) */
#define RDLCBNK2        0xC011  /* Read LC bank 2 status */
#define RDLCRAM         0xC012  /* Read LC RAM status */
#define RDRAMRD         0xC013  /* Read RAMRD status */
#define RDRAMWRT        0xC014  /* Read RAMWRT status */
#define RDCXROM         0xC015  /* Read INTCXROM status */
#define RDALTZP         0xC016  /* Read ALTZP status */
#define RDC3ROM         0xC017  /* Read SLOTC3ROM status */
#define RD80STORE       0xC018  /* Read 80STORE status */
#define RDVBL           0xC019  /* Read vertical blank status */
#define VBL             0xC019  /* Alias: Vertical blank */
#define RDTEXT          0xC01A  /* Read TEXT status */
#define RDMIXED         0xC01B  /* Read MIXED status */
#define RDPAGE2         0xC01C  /* Read PAGE2 status */
#define RDHIRES         0xC01D  /* Read HIRES status */
#define RDALTCHAR       0xC01E  /* Read ALTCHAR status */
#define RD80VID         0xC01F  /* Read 80VID status */

/*===========================================================================
 * Tape and Utility Strobes ($C020-$C02F)
 *===========================================================================*/

#define TAPEOUT         0xC020  /* Cassette output toggle */
#define MONOCOLOR       0xC021  /* Color/mono mode (IIgs) */
#define TBCOLOR         0xC022  /* Text background color (IIgs) */
#define VGCINT          0xC023  /* VGC interrupt status (IIgs) */
#define MOUSEDATA       0xC024  /* Mouse data (IIgs) */
#define KEYMODREG       0xC025  /* Keyboard modifier register (IIgs) */
#define DATAREG         0xC026  /* ADB data register (IIgs) */
#define KMSTATUS        0xC027  /* ADB status register (IIgs) */
#define ROMBANK         0xC028  /* ROM bank select (IIgs) */
#define NEWVIDEO        0xC029  /* New video mode register (IIgs) */
#define SHR_NEWVIDEO    0xC029  /* Alias for NEWVIDEO */
#define LANGSEL         0xC02B  /* Language select (IIgs) */
#define CHARROM         0xC02C  /* Character ROM select (IIgs) */
#define SLTROMSEL       0xC02D  /* Slot ROM select (IIgs) */
#define VERTCNT         0xC02E  /* Vertical counter (IIgs) */
#define HORIZCNT        0xC02F  /* Horizontal counter (IIgs) */

/*===========================================================================
 * Speaker ($C030)
 *===========================================================================*/

#define SPKR            0xC030  /* Speaker toggle */
#define SS_SPEAKER      0xC030  /* Alias for SPKR */

/*===========================================================================
 * Disk Motor Timing ($C031)
 *===========================================================================*/

#define DISKREG         0xC031  /* Disk motor timing (IIgs) */

/*===========================================================================
 * Scan Line Interrupt ($C032-$C033)
 *===========================================================================*/

#define SCANINT         0xC032  /* Scan line interrupt (IIgs) */
#define CLOCKDATA       0xC033  /* Clock data register (IIgs) */
#define CLOCKCTL        0xC034  /* Clock control register (IIgs) */
#define BORDCOLOR       0xC034  /* Border color (IIgs) */

/*===========================================================================
 * Shadow Register ($C035)
 *===========================================================================*/

#define SHADOW          0xC035  /* Shadow register (IIgs) */

/*===========================================================================
 * Speed Register ($C036)
 *===========================================================================*/

#define CYAREG          0xC036  /* Speed register / paddle counter (IIgs) */
#define SPEED           0xC036  /* Alias for speed control */

/*===========================================================================
 * SCC Registers ($C038-$C03B)
 *===========================================================================*/

#define SCCBREG         0xC038  /* SCC channel B register */
#define SCCBDATA        0xC039  /* SCC channel B data */
#define SCCAREG         0xC03A  /* SCC channel A register */
#define SCCADATA        0xC03B  /* SCC channel A data */

/*===========================================================================
 * Ensoniq DOC Sound ($C03C-$C03F)
 *===========================================================================*/

#define SOUNDCTL        0xC03C  /* Sound control register */
#define SOUNDDATA       0xC03D  /* Sound data register */
#define SOUNDADRL       0xC03E  /* Sound address low */
#define SOUNDADRH       0xC03F  /* Sound address high */

/*===========================================================================
 * Utility Strobes ($C040-$C04F)
 *===========================================================================*/

#define STROBE          0xC040  /* Utility strobe (IIe) */
/* Ledger DSM-15: was RDXYMSK, an invented name. */
#define MMDELTAX        0xC044  /* Mega II mouse delta X */
#define RDVBLMSK        0xC046  /* VBL mask (IIgs) */
/* Ledger DSM-15: was RDSLOTMSK, an invented name. */
#define CLRVBLINT       0xC047  /* Clear VBL interrupt */

/* Ledger DSM-15: $C048 is CLRXYINT; CLRROM is $C04F. */
#define CLRXYINT        0xC048  /* Clear mouse-movement interrupt */
#define CLRROM          0xC04F  /* Disable slot-ROM shadowing */
#define INTFLAG         0xC046  /* Interrupt flag (IIgs) */

/*===========================================================================
 * Video Switches ($C050-$C05F)
 *===========================================================================*/

#define TXTCLR          0xC050  /* Text mode off (enable graphics) */
#define TXTSET          0xC051  /* Text mode on */
#define MIXCLR          0xC052  /* Mixed mode off (full screen) */
#define MIXSET          0xC053  /* Mixed mode on (4 lines text) */
#define LOWSCR          0xC054  /* Page 1 display */
#define PAGE1           0xC054  /* Alias for LOWSCR */
#define HISCR           0xC055  /* Page 2 display */
#define PAGE2           0xC055  /* Alias for HISCR */
#define LORES           0xC056  /* Lo-res graphics mode */
#define HIRES           0xC057  /* Hi-res graphics mode */
/* Ledger DSM-15.  $C058/$C059 are ANNUNCIATOR 0, not 3 -- AN3 is $C05E/$C05F --
 * and the sense was inverted on top of that: $C058 CLEARS the annunciator.
 * Wrong number and wrong direction in one pair of names. */
#define CLRAN0          0xC058  /* Annunciator 0 off */
#define SETAN0          0xC059  /* Annunciator 0 on */
/* Ledger DSM-15.  IO_REGISTER_REFERENCE.md:212-213: accessing $C05E (AN3 clear)
 * ENABLES double hi-res and $C05F (AN3 set) DISABLES it -- the pair runs opposite
 * to $C050-$C057, and the reference calls that out explicitly.  These were the
 * other way round, which made the canonical `STA $C05E` enable compute HIRES
 * instead of DHIRES: a verdict change, not a cosmetic one. */
#define DHIRESSET       0xC05E  /* Double hi-res ON  (AN3 clear, IOUDIS active) */
#define DHIRES          0xC05E  /* Alias for the enable */
#define DHIRESCLR       0xC05F  /* Double hi-res OFF (AN3 set) */

/*===========================================================================
 * Joystick/Paddle ($C060-$C06F)
 *===========================================================================*/

#define TAPEIN          0xC060  /* Cassette input */
#define BUTN0           0xC061  /* Button 0 / Open Apple */
#define PB0             0xC061  /* Alias for BUTN0 */
#define OPNAPPLE        0xC061  /* Alias for Open Apple key */
#define BUTN1           0xC062  /* Button 1 / Closed Apple */
#define PB1             0xC062  /* Alias for BUTN1 */
#define CLSAPPLE        0xC062  /* Alias for Closed Apple key */
#define BUTN2           0xC063  /* Button 2 / Shift key status */
#define PB2             0xC063  /* Alias for BUTN2 */
#define PADDL0          0xC064  /* Paddle 0 value */
#define PDL0            0xC064  /* Alias for PADDL0 */
#define PADDL1          0xC065  /* Paddle 1 value */
#define PDL1            0xC065  /* Alias for PADDL1 */
#define PADDL2          0xC066  /* Paddle 2 value */
#define PDL2            0xC066  /* Alias for PADDL2 */
#define PADDL3          0xC067  /* Paddle 3 value */
#define PDL3            0xC067  /* Alias for PADDL3 */

#define STATEREG        0xC068  /* State register (IIgs) */

/*===========================================================================
 * Paddle Trigger ($C070)
 *===========================================================================*/

#define PTRIG           0xC070  /* Paddle trigger (start conversion) */
#define PDLTRIG         0xC070  /* Alias for PTRIG */

/*===========================================================================
 * Language Card Switches ($C080-$C08F)
 *===========================================================================*/

/* Bank 2, read RAM, no write */
#define LCBANK2_RDRAM   0xC080
/* Bank 2, read ROM, write RAM */
#define LCBANK2_RDROM   0xC081
/* Bank 2, read ROM, no write */
#define LCBANK2_RDROM2  0xC082
/* Bank 2, read/write RAM (two accesses) */
#define LCBANK2_RWRAM   0xC083

/* Bank 1, read RAM, no write */
#define LCBANK1_RDRAM   0xC088
/* Bank 1, read ROM, write RAM */
#define LCBANK1_RDROM   0xC089
/* Bank 1, read ROM, no write */
#define LCBANK1_RDROM2  0xC08A
/* Bank 1, read/write RAM (two accesses) */
#define LCBANK1_RWRAM   0xC08B

/*===========================================================================
 * IWM Disk Controller ($C0E0-$C0EF)
 *===========================================================================*/

#define IWM_SLOT6_BASE  0xC0E0  /* IWM base address (slot 6) */

#define IWM_PH0OFF      0xC0E0  /* Phase 0 off */
#define IWM_PH0ON       0xC0E1  /* Phase 0 on */
#define IWM_PH1OFF      0xC0E2  /* Phase 1 off */
#define IWM_PH1ON       0xC0E3  /* Phase 1 on */
#define IWM_PH2OFF      0xC0E4  /* Phase 2 off */
#define IWM_PH2ON       0xC0E5  /* Phase 2 on */
#define IWM_PH3OFF      0xC0E6  /* Phase 3 off */
#define IWM_PH3ON       0xC0E7  /* Phase 3 on */
#define IWM_MOTOR_OFF   0xC0E8  /* Motor off */
#define MTROFF          0xC0E8  /* Alias */
#define IWM_MOTOR_ON    0xC0E9  /* Motor on */
#define MTRON           0xC0E9  /* Alias */
#define IWM_DRIVE1      0xC0EA  /* Select drive 1 */
#define IWM_DRIVE2      0xC0EB  /* Select drive 2 */
#define IWM_Q6L         0xC0EC  /* Q6 low - read data */
#define IWM_Q6H         0xC0ED  /* Q6 high */
#define IWM_Q7L         0xC0EE  /* Q7 low - read mode */
#define IWM_Q7H         0xC0EF  /* Q7 high - write mode */

#ifdef __cplusplus
}
#endif

#endif /* SOFTSWITCH_REGS_H */
