#pragma once

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <vector>
#include <utility>
#include <array>
#include <variant>
#include <queue>
#include "plugin-core.hpp"
#include "submodules/ymfm/src/ymfm_opm.h"
#include "submodules/Nuked-OPM/opm.h"

#define YM2151_MAX_CHANNELS 8

enum YM2151_emu_core_ID {
	ID_ymfm,
	ID_Nuked_OPM,
};

struct YM2151regWrite {
	uint8_t reg; // address
	uint8_t data;
};

class YM2151 : public SoundChip {
public:
	// temporary properties
	std::variant<std::unique_ptr<ymfm::ym2151> /*ymfm*/, std::unique_ptr<opm_t> /*Nuked OPM*/> emuCorePtrVrnt;
	uint32_t clock = 4000000; // TODO: should this be the default clock?
	double DAWsampleRate = 0;
	double emuSampleRate = 0;
	double numOfEmuSamplesInOneDawSample = 0;
	//uint8_t userVol[4] = {0x0F, 0x0F, 1, 0x0F}; // values like this should be in YM2151 format.
	// uint8_t lastMidiNote[8] = {0xFF};
	std::array<uint8_t, YM2151_MAX_CHANNELS> lastMidiNote = {};
	// uint16_t lastMidiPitchBend[8]={0x2000}; // 14-bit value
	std::array<uint16_t, YM2151_MAX_CHANNELS> lastMidiPitchBend = {};
	// semi permanent
	std::array<uint8_t, YM2151_MAX_CHANNELS> opMask={};
	uint8_t LFOfreq=0;
	uint8_t LFO_PMD_AMDamount = 0;
	bool PMDenable = false;
	std::array<uint8_t, YM2151_MAX_CHANNELS> pan={}; // 0b10 is right, 0b01 is left 0b11 is centered.
	std::array<uint8_t, YM2151_MAX_CHANNELS> con={};
	std::array<uint8_t, YM2151_MAX_CHANNELS> feedbackLevel={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> totalLevel={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> multiply={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> detune1={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> detune2={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> keyScale={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> attack={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> decayRate1={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> decayRate2={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> decayLevel={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> releaseRate={};
	std::array<std::array<uint8_t, 4>, YM2151_MAX_CHANNELS> AMSenable={};
	std::array<uint8_t, YM2151_MAX_CHANNELS> LFO_PMS={};
	std::array<uint8_t, YM2151_MAX_CHANNELS> LFO_AMS={};
	uint8_t noiseEnable={};
	uint8_t noiseFreq={};
	uint8_t pitchBendRange=2; // "2" means that notes can be pitched bended two semitones up or down.
private:
	std::queue<YM2151regWrite> regWriteQueue;
	double rateConvRemainder = 0;
	int mandatoryWait = 0;
	int inProgress=0; // says weather an address write or data write is in progress.
public:
	// permanent parameters
	YM2151_emu_core_ID chosenCore = ID_ymfm;
	std::unique_ptr<ymfm::ymfm_interface> ymfmInterface; // ?
	// methods
private:
	int writeReg(uint8_t reg, uint8_t data);
	// uint8_t readReg(uint8_t reg);
	int recalcSampleRates();
	std::array<int16_t, 2> renderSample(); // used to render one sample. Not rate converted.
	std::array<uint8_t, 3> midiNoteAndPitchBend2ymNoteOctaveKeyFrac(uint8_t midiNote, uint16_t midiPitchBend);
public:
	int resetInternalState(double rate = 0, bool fullReset = false);
	std::vector<std::array<float, 2>> processFrame(std::vector<midiMessage>& curFrameMidiEvs);
	YM2151(){printf("YM2151 constructor.\n"); ID = ID_YM2151;}
};