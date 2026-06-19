#pragma once

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <vector>
#include <utility>
#include <memory>
#include <array>
#include "submodules/libsamplerate/include/samplerate.h"

#define MAX_BLOCK_ARRAY_SIZE 4096

enum SoundChipID {
	ID_SN76489,
	ID_YM2413,
	ID_YM2612,
	ID_YM2151,
	ID_SegaPCM,
	ID_RF5C68,
	ID_YM2203,
	ID_YM2608,
	ID_YM2610, // or YM2610B
	ID_YM3812,
	ID_YM3526,
	ID_Y8950,
	ID_YMF262,
	ID_YMF278B,
	ID_YMF271,
	ID_YMZ280B,
	ID_RF5C164,
	ID_PWM,
	ID_AY8910,
	ID_GB_DMG,
	ID_NES_APU,
	ID_MultiPCM,
	ID_uPD7759,
	ID_MSM6258,
	ID_MSM6295,
	ID_K051649,
	ID_K054539,
	ID_HuC6280,
	ID_C140,
	ID_K053260,
	ID_Pokey,
	ID_QSound,
	ID_SCSP,
	ID_WonderSwan,
	ID_VSU,
	ID_SAA1099,
	ID_ES5503,
	ID_ES5506,
	ID_X1_010,
	ID_C352,
	ID_GA20,
	ID_Mikey,
	ID_BLANK=0x7F,
};

const uint8_t THYSBELON_SYSEX_MANUFACTURER_ID[3] = {0x00, 0x43, 0x16};
const uint8_t THAUMOC_SYSEX_PLUGIN_ID = 0x08;
const uint8_t GM_RESET_UNIVERSAL_SYSEX[4] = {0x7E, 0x7F, 0x09, 0x01};

struct midiMessage { // the code for specific plugin standards should convert their midi format to this generic midi format
	uint8_t statusByte;
	std::vector<uint8_t> dataBytes;
};

class SoundChip {
public:
	virtual ~SoundChip() = default;
	SoundChipID ID = ID_BLANK;
	double emuSampleRate = 0;
	uint32_t clock = 0;
	virtual int resetInternalState(double rate = 0, bool fullReset = false){printf("base SoundChip class resetInternalState\n"); return 0;}
	//bool calculateDoRateConvert();
	virtual std::vector<std::array<float, 2>> processFrame(std::vector<midiMessage>& curFrameMidiEvs){
		std::array<float, 2> tempArray = {0, 0};
		std::vector<std::array<float, 2>> tempVector = {tempArray};
		return tempVector;
	}
	virtual int gmReset(){printf("base SoundChip class gmReset\n"); return 0;}
	SoundChip(){}
};

struct ThaumocCore { // The part of the plugin that is standard agnostic
	std::unique_ptr<SoundChip> chipCore;
	double sampleRate;
	bool doRateConvert;
	SRC_STATE* resamplerState;
	float ThaumocOutAuBlockArray[MAX_BLOCK_ARRAY_SIZE]; // These need to be in a constant location for the resampler to function properly.
	float outputInterleavedArray[MAX_BLOCK_ARRAY_SIZE];
};

void resetInternalState(ThaumocCore* self, double rate = 0, bool fullReset = false);

void debugPrint(ThaumocCore* self);

uint8_t convertMidiValToRange(uint8_t inMidiVal, uint8_t outValMax);

// process function. This is run for each frame in the current audio block. Hopefully this works with most plugin standards
std::vector<std::array<float, 2>> processFrame(ThaumocCore* self, std::vector<midiMessage>& curFrameMidiEvs);

void renderAudioBlock(std::vector<std::vector<midiMessage>>& allFramesMidiEvs, const uint32_t frameCount, float* outputL, float* outputR, ThaumocCore* self); // Does rate conversion.