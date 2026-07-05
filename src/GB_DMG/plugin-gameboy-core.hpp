#pragma once

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <vector>
#include <utility>
#include <array>
#include "gb.h"
#include "gb_struct_def.h"
#include "plugin-core.hpp"

#define GB_CLOCK_RATE 0x400000 // cycles per second
#define MAX_WAVES 0x3FFF
#define GB_MAX_CHANNELS 4

enum GB_DMG_commands {
	SET_GB_MODEL,
};

class GB_DMG : public SoundChip {
private:
	std::array<uint8_t, 127> setUpNoisePitchList();
	void writeWaveToAPU();
public:
	//SoundChipID ID = ID_GB_DMG;
	// temporary properties
	GB_gameboy_t gb;
	std::array<uint8_t, 127> NOISE_PITCH_LIST = setUpNoisePitchList();
	uint16_t curWaveIndex = 0;
	uint8_t curWaveIndexLSB = 0;
	uint8_t curWaveIndexMSB = 0;
	uint8_t userVol[GB_MAX_CHANNELS] = {0x0F, 0x0F, 1, 0x0F}; // DAW users expect that if they set a CC07 vol, it will remain until the next CC07 vol. This plugin has to overwrite the vol setting in the APU to handle noteOffs, so the user's set vol will be saved here. Every time a noteOn happens, if the vol in the APU is different than the user's set vol, re-write the user's set vol to the APU. userVol store volume in GB format, not midi format.
	uint8_t userEnvLen[GB_MAX_CHANNELS]={0}; // index 2 of this array will never be used because the wave channel doesn't have an envelope.
	uint8_t userEnvDirec[GB_MAX_CHANNELS]={0};
	uint8_t userSoundLen[GB_MAX_CHANNELS]={0};
	// new
	uint8_t userPan=0xFF; // fill with all 1 on fullReset
	uint8_t userSoundLenEn[GB_MAX_CHANNELS]={};
	uint8_t userSweepReg = 0; // square one only
	// uint8_t userSweepSpeed=0; // square one only
	// uint8_t userSweepShift=0;
	// uint8_t userSweepDir=0;
	uint8_t userDutyCycle[2]={}; // square channels only
	uint8_t userNoiseLen=0; // noise channel only
	bool legacyCC21onlyWaveIndexSelector = false;
	// end of new
	uint8_t lastMidiNote[GB_MAX_CHANNELS] = {0xFF};
	uint16_t lastMidiPitchBend[GB_MAX_CHANNELS]={0x2000}; // 14-bit value
	// permanent parameters
	uint8_t songWaveArray[MAX_WAVES][16] = {0}; // all wave data to be used by the song should be stored in a sysex message at the beginning. During the `run` method, if a sysex message is found, the plugin will take the sysex message, parse it as an array of wavetables, and store the result in this songWaveArray variable. Every time a CC21 message is detected, the plugin will use songWaveArray to write the correct wave to the APU.
	// to save space in memory, waves will be stored in the same format as gb: 32 samples long, with two 4-bit samples stored in each byte. However, the sysex message should store each 4-bit sample in its own byte, or else a wave containing the samples 0x0F and 0x07 right next to each other will be confused for the sysex end byte 0xF7.
	GB_model_t curModel=GB_MODEL_DMG_B; // Whether the plugin is emulating original DMG Game Boy, Game Boy Color, Super Game Boy, Super Game Boy 2, Game Boy Advance, etc
	// methods
	int resetInternalState(double rate = 0, bool fullReset = false);
	std::vector<std::array<float, 2>> processFrame(std::vector<midiMessage>& curFrameMidiEvs);
	//using SoundChip::SoundChip;
	GB_DMG(){printf("GB_DMG constructor.\n"); ID = ID_GB_DMG;}
};