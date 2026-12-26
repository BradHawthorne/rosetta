/* sound.h - IIgs Sound Manager (Tool $08) for cciigs */
#ifndef _IIGS_SOUND_H
#define _IIGS_SOUND_H

#include <iigs/types.h>

/* Sound modes */
#define smFreeForm  0x0000
#define smNoteSync  0x0001
#define smNoInterp  0x0002

/* Sound parameter block */
typedef struct {
    Word waveStart;
    Word waveSize;
    Word freqOffset;
    Word docBuffer;
    Word bufferSize;
    Word nextPtr;
    Word volSetting;
} SoundPBRec, *SoundPBPtr;

/* Sound Manager calls */
Word SoundStartUp(Word dPageAddr);
void SoundShutDown(void);
Word SoundVersion(void);

/* Playback */
void FFStartSound(Word genNum, SoundPBPtr pBlock);
void FFStopSound(Word genMask);
void FFSoundDoneStatus(Word genNum);
void FFGeneratorStatus(Word genNum);
void SetSoundMIRQV(Pointer vector);
void SetSoundVolume(Word volume, Word genNum);
Word GetSoundVolume(Word genNum);

/* DOC register access */
void FFSetUpSound(Word channelNum, SoundPBPtr pBlock);
void ReadRamBlock(Pointer buffer, Word docStart, Word count);
void WriteRamBlock(Pointer buffer, Word docStart, Word count);

/* Note sequencer */
void SetUserSoundIRQV(Pointer vector);
void NoteOn(Word genNum, Word semitone, Word volume, Pointer instPtr);
void NoteOff(Word genNum);
void AllNotesOff(void);

#endif /* _IIGS_SOUND_H */
