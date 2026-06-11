#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <vector>
#include <utility>
//#include "submodules/ymfm/src/ymfm_opm.h"
//#include "submodules/Nuked-OPM/opm.h"
#include "YM2151/plugin-YM2151-core.hpp"

static uint8_t swap2and3(uint8_t input){ // func name refers to one-indexed op numbers. function takes and outputs zero-indexed numbers.
	switch(input){
		case 1:
			return 2;
			break;
		case 2:
			return 1;
			break;
		default:
			return input;
			break;
	}
}

int YM2151::writeReg(uint8_t reg /*address*/, uint8_t data){
	//printf("YM2151::writeReg\n");
	switch(chosenCore){
		case ID_ymfm:{
			std::unique_ptr<ymfm::ym2151>& tempPtr = std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt);
			tempPtr->write(0, reg);
			tempPtr->write(1, data);
			break;
		}
		case ID_Nuked_OPM:{ // TODO: TEST this busy check and make sure it's good.
			opm_t* tempPtr = std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt).get();
			YM2151regWrite curWrite = {reg, data};
			regWriteQueue.push(curWrite);
			break;
		}
		// case ID_Nuked_OPM:{ // TODO: TEST this busy check and make sure it's good.
		// 	opm_t* tempPtr = std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt).get();
		// 	if (tempPtr->write_busy){
		// 		//printf("Nuked_OPM is busy.\n");
		// 		YM2151regWrite curWrite = {reg, data};
		// 		regWriteQueue.push(curWrite);
		// 	} else {
		// 		//printf("Nuked_OPM is not busy.\n");
		// 		OPM_Write(tempPtr, 0, reg);
		// 		OPM_Write(tempPtr, 1, data);
		// 	}
		// 	break;
		// }
		default:
			printf("Warning: Unknown YM2151 emulation core\n");
			break;
	}
	return 0;
}

std::array<int16_t, 2> YM2151::renderSample(){
	//printf("YM2151::renderSample\n"); // running successfully
	std::array<int16_t, 2> output = {};
	switch(chosenCore){
		case ID_ymfm:{
			ymfm::ym2151::output_data out_ymfm;
			std::unique_ptr<ymfm::ym2151>& tempPtr = std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt);
			tempPtr->generate(&out_ymfm);
			// printf("tempPtr->generate(&out_ymfm);\n");
			output = {out_ymfm.data[0], out_ymfm.data[1]};
			break;
		}
		case ID_Nuked_OPM:{
			const int ADDRESS=1;
			const int DATA=2;
			opm_t* tempPtr = std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt).get();
			int32_t out_Nuked_OPM[2] = {0};
			//int mandatoryWait = 0;
			//int inProgress=0; // says weather an address write or data write is in progress. 
			for (int i = 0; i < 32; i++){ // have to run OPM_Clock this many times to get one sample.
				if (!(tempPtr->write_busy)){
					switch (inProgress){
						case 0:{
							if (regWriteQueue.size() > 0) {
								OPM_Write(tempPtr, 0, regWriteQueue.front().reg);
								//printf("Nuked_OPM address register written\n");
								inProgress=ADDRESS;
								mandatoryWait=8;
							}
							break;
						}
						case ADDRESS:{
							if (mandatoryWait<=0){
								OPM_Write(tempPtr, 1, regWriteQueue.front().data);
								//printf("Nuked_OPM data register written\n");
								regWriteQueue.pop();
								inProgress=DATA;
								mandatoryWait=64;
							}
							break;
						}
						case DATA:{
							if (mandatoryWait<=0){
								inProgress=0;
							}
							break;
						}
					}
				}
				OPM_Clock(tempPtr, out_Nuked_OPM, nullptr, nullptr, nullptr);
				if (mandatoryWait > 0) mandatoryWait--;
			}
			output = {out_Nuked_OPM[0], out_Nuked_OPM[1]};
			// if (output[0] != 0 || output[1] != 0){
			// 	printf("Narrowed output does not equal 0. %d, %d\n", output[0], output[1]);
			// } else if (out_Nuked_OPM[0] != 0 || out_Nuked_OPM[1] != 0) {
			// 	printf("Narrowed output equals 0, original 32 bit output does not equal 0. %d, %d\n", out_Nuked_OPM[0], out_Nuked_OPM[1]);
			// } else {
			// 	printf("All output equals 0. %d, %d\n", out_Nuked_OPM[0], out_Nuked_OPM[1]);
			// }
			break;
		}
		// case ID_Nuked_OPM:{
		// 	opm_t* tempPtr = std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt).get();
		// 	int32_t out_Nuked_OPM[2] = {0};
		// 	for (int i = 0; i < 32; i++){ // have to run OPM_Clock this many times to get one sample.
		// 		OPM_Clock(tempPtr, out_Nuked_OPM, nullptr, nullptr, nullptr);
		// 		int regWriteQueueSize = regWriteQueue.size();
		// 		for(int writeI = 0; writeI < regWriteQueueSize; writeI++){
		// 			if (!(tempPtr->write_busy)){ // if the OPM isn't busy, keep writing to it.
		// 				OPM_Write(tempPtr, 0, regWriteQueue.front().reg);
		// 				OPM_Write(tempPtr, 1, regWriteQueue.front().data);
		// 				regWriteQueue.pop();
		// 				//printf("Register written to Nuked_OPM during sample rendering.\n");
		// 			} else {break;} // The moment that the OPM becomes busy, stop attempting to write to it and go to the next OPM_Clock.
		// 		}
		// 	}
		// 	output = {out_Nuked_OPM[0], out_Nuked_OPM[1]};
		// 	if (output[0] != 0 || output[1] != 0){
		// 		printf("Narrowed output does not equal 0. %d, %d\n", output[0], output[1]);
		// 	} else if (out_Nuked_OPM[0] != 0 || out_Nuked_OPM[1] != 0) {
		// 		printf("Narrowed output equals 0, original 32 bit output does not equal 0. %d, %d\n", out_Nuked_OPM[0], out_Nuked_OPM[1]);
		// 	} else {
		// 		//printf("All output equals 0. %d, %d\n", out_Nuked_OPM[0], out_Nuked_OPM[1]);
		// 	}
		// 	break;
		// }
		default:
			printf("Warning: Unknown YM2151 emulation core\n");
			break;
	}
	return output;
}

static double getNumOfEmuSamplesInOneDawSample(double DAWsampleRate, double emuSampleRate){ // TODO: Run this when resetInternalState and when a command to change the clock rate is received.
	//printf("getNumOfEmuSamplesInOneDawSample\n");
	double lenOfOneDawSample = 1 / DAWsampleRate; // in a fraction of a second.
	double lenOfOneEmuSample = 1 / emuSampleRate;
	return lenOfOneDawSample / lenOfOneEmuSample;
}

int YM2151::recalcSampleRates(){
	//printf("recalcSampleRates\n");
	switch(chosenCore){
		case ID_ymfm:{
			std::unique_ptr<ymfm::ym2151>& tempPtr = std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt);
			emuSampleRate = (double)(tempPtr->sample_rate(clock));
			break;
		}
		case ID_Nuked_OPM:{
			emuSampleRate = ((double)clock / 32) / 2; // 32 master clock cycles per sample.
			break;
		}
		default:
			printf("Warning: Unknown YM2151 emulation core\n");
			break;
	}
	numOfEmuSamplesInOneDawSample = getNumOfEmuSamplesInOneDawSample(DAWsampleRate, emuSampleRate);
	printf("emuSampleRate: %lf\n", emuSampleRate);
	return 0;
}

int YM2151::resetInternalState(double rate, bool fullReset){
	printf("YM2151 resetInternalState. fullReset: %d\n", fullReset);
	
	if (fullReset){
		lastMidiNote.fill(0xFF);
		lastMidiPitchBend.fill(0x2000);
		opMask.fill(0xF);
		totalLevel = {};
		multiply = {};
		detune1 = {};
		detune2 = {};
		keyScale = {};
		attack = {};
		decayRate1 = {};
		decayRate2 = {};
		decayLevel = {};
		releaseRate = {};
	}
	regWriteQueue = {};
	rateConvRemainder = 0;
	
	bool DAWsampleRateChanged = false;
	
	if (rate) {
		printf("DAW sample rate: %lf\n", rate);
		DAWsampleRate = rate;
		DAWsampleRateChanged = true;
		
	} else if (DAWsampleRate==0) {
		printf("Warning: YM2151 sample rate not set!\n");
	}
	
	switch(chosenCore){
		case ID_ymfm:{
			if (std::holds_alternative<std::unique_ptr<opm_t>>(emuCorePtrVrnt)){
				std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt) = nullptr; // try to safely delete pointer.
			}
			if (std::holds_alternative<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt)){
				if (!std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt)){
					ymfmInterface = std::make_unique<ymfm::ymfm_interface>();
					emuCorePtrVrnt = std::make_unique<ymfm::ym2151>(*ymfmInterface);
				}
			} else {
				ymfmInterface = std::make_unique<ymfm::ymfm_interface>();
				emuCorePtrVrnt = std::make_unique<ymfm::ym2151>(*ymfmInterface);
			}
			std::unique_ptr<ymfm::ym2151>& tempPtr = std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt);
			tempPtr->reset();
			printf("YM2151: ymfm emucore initialized. %p\n", tempPtr.get());
			break;
		}
		case ID_Nuked_OPM:{
			if (std::holds_alternative<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt)){
				std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt) = nullptr;
			}
			if (ymfmInterface){
				ymfmInterface = nullptr;
			}
			if (std::holds_alternative<std::unique_ptr<opm_t>>(emuCorePtrVrnt)){
				if (!std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt)){
					emuCorePtrVrnt = std::unique_ptr<opm_t>(new opm_t);  // TODO: is this correct?
				}
			} else {
				emuCorePtrVrnt = std::unique_ptr<opm_t>(new opm_t); 
			}
			opm_t* tempPtr = std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt).get();
			OPM_Reset(tempPtr, opm_flags_none);
			printf("YM2151: Nuked_OPM emucore initialized. %p\n", tempPtr);
			// any necessary register writes go here.
			break;
		}
		default:
			break;
	}
	
	if (DAWsampleRateChanged || fullReset)
		recalcSampleRates();
	
	writeReg(0x01, 0b10); // LFO reset
	writeReg(0x01, 0);
	
	if (fullReset == false){ // write current information to registers so that song can be paused and resumed.
		writeReg(0x0F, (noiseEnable << 7) | noiseFreq);
		writeReg(0x18, LFOfreq);
		writeReg(0x19, (PMDenable << 7) | LFO_PMD_AMDamount);
		for (int chan=0; chan<YM2151_MAX_CHANNELS; chan++) {
			std::array<uint8_t, 3> noteOctaveKeyfrac = midiNoteAndPitchBend2ymNoteOctaveKeyFrac(lastMidiNote[chan], lastMidiPitchBend[chan]);
			uint8_t OCTNOTEregIn = ((noteOctaveKeyfrac[1] & 0b111) << 4) | (noteOctaveKeyfrac[0] & 0xF);
			writeReg(0x28 + chan, OCTNOTEregIn);
			uint8_t KFregIn = (noteOctaveKeyfrac[2] & 0b111111) << 2;
			writeReg(0x30 + chan, KFregIn);
			
			writeReg(0x20 + chan, (pan[chan] << 6) | (feedbackLevel[chan] << 3) | con[chan]);
			writeReg(0x38 + chan, (LFO_PMS[chan] << 4) | LFO_AMS[chan]);
			for (int op=0; op<4; op++){
				writeReg(0x40 + chan + swap2and3(op)*0x8, (detune1[chan][op] << 4) | multiply[chan][op]);
				writeReg(0x60 + chan + swap2and3(op)*0x8, totalLevel[chan][op]);
				writeReg(0x80 + chan + swap2and3(op)*0x8, (keyScale[chan][op] << 6) | attack[chan][op]);
				writeReg(0xA0 + chan + swap2and3(op)*0x8, (AMSenable[chan][op] << 7) | decayRate1[chan][op]);
				writeReg(0xC0 + chan + swap2and3(op)*0x8, (detune2[chan][op] << 6) | decayRate2[chan][op]);
				writeReg(0xE0 + chan + swap2and3(op)*0x8, (decayLevel[chan][op] << 4) | releaseRate[chan][op]);
			}
		}
	}
	
	return 0;
}

static const int8_t SemitoneToYM2151note[16] = { // Notes in the YM2151 registers are coded in an unintuitive way, thus a lookup table is needed.
//  midi note numbers:
// 0    1    2    3    4    5    6    7    8    9    10   11
// the notes:
// C    C#   D    D#   E    F    F#   G    G#   A    A#   B
// The opm register value that will produce the same note:
	0xC, 0xD, 0xE, 0x0, 0x1, 0x2, 0x4, 0x5, 0x6, 0x8, 0x9, 0xA
};

static std::array<uint8_t, 2> midiNoteToYM2151noteAndOctave(uint8_t midiNote){ // takes the current octave and note in the YM2151 object and converts it into a midi note.
	//printf("midiNoteToYM2151noteAndOctave\n");
	uint8_t noteInOctave = SemitoneToYM2151note[midiNote % 12];
	uint8_t octave = midiNote / (int)12; // intentionally leaving out decimal area (remainder) by using int instead of float.
	// C, C#, D (semitones 0, 1, 2) sit at the top of the scale
	// but the YM2151 octave register treats them as the bottom,
	// so compensate by decrementing the octave for these notes.
	if ((midiNote % 12) <= 2 && octave >= 1)
		octave -= 1;
	std::array<uint8_t, 2> output = {noteInOctave, octave};
	return output;
}

std::array<uint8_t, 3> YM2151::midiNoteAndPitchBend2ymNoteOctaveKeyFrac(uint8_t midiNote, uint16_t midiPitchBend){
	//printf("midiNoteAndPitchBend2ymNoteOctaveKeyFrac\n");
	if (midiNote > 127) midiNote = 127;
	std::array<uint8_t, 3> output;
	{
		std::array<uint8_t, 2> noteAndOctave = midiNoteToYM2151noteAndOctave(midiNote);
		output = {noteAndOctave[0], noteAndOctave[1], 0};
	}
	#define MIDI_PITCH_CENTER 0x2000
	// The absolute value of MIDI_PITCH_CENTER is a centered pitch bend, AKA no pitch bend. In addition, MIDI_PITCH_CENTER also represents the maximum amount that you can go up or down from a centered pitch. MIDI_PITCH_MAX == MIDI_PITCH_CENTER + MIDI_PITCH_CENTER. MIDI_PITCH_MIN == MIDI_PITCH_CENTER - MIDI_PITCH_CENTER. Roughly.
		if (midiPitchBend == MIDI_PITCH_CENTER) {
			return output;
		} else {
			// float bendSemitones = ((float)midiPitchBend - (float)MIDI_PITCH_CENTER) * ((float)pitchBendRange / MIDI_PITCH_CENTER); // if pitchBendRange is 2, this will be a number between -2 and +2.
			float bendSemitones = ((float)midiPitchBend - (float)MIDI_PITCH_CENTER /*subtract center value from pitch bend value, so that a positive represents going up and a negative represents going down*/) / (MIDI_PITCH_CENTER /*used to represent the max amount that that a centered pitch can be increased or decreased by*/ / (float)pitchBendRange); // if pitchBendRange is 2, this will be a number between -2 and +2.
			if (midiPitchBend > MIDI_PITCH_CENTER) {
				std::array<uint8_t, 2> noteAndOctave = midiNoteToYM2151noteAndOctave(midiNote + floor(bendSemitones)); // first, recalc noteAndOctave to account for a bendSemitones >= 1.
				uint8_t keyFraction = (bendSemitones - floor(bendSemitones)) * 64; // 64 is one full semitone in keyFraction value. keyFraction can't actually reach 64; it's maximum, 63, is just 1/64th below a full semitone.
				output = {noteAndOctave[0], noteAndOctave[1], keyFraction};
			} else { // midiPitchBend < MIDI_PITCH_CENTER
				std::array<uint8_t, 2> noteAndOctave = midiNoteToYM2151noteAndOctave(midiNote + floor(bendSemitones)); // first, recalc noteAndOctave. bendSemitones will be negative here, so midiNote will be decreased. We're using floor() here because an OPM keyFraction can only increase pitch.
				uint8_t keyFraction = ((bendSemitones - ceil(bendSemitones)/*isolate decimal place*/) + 1 /*change the value increase pitch instead of decrease*/) * 64; // 64 is one full semitone in keyFraction value. keyFraction can't actually reach 64; it's maximum, 63, is just 1/64th below a full semitone.
				output = {noteAndOctave[0], noteAndOctave[1], keyFraction};
			}
			return output;
		}
}

static uint8_t CCtoRegister(uint8_t inputCC, uint8_t bits /*number of bits that the register value uses*/){
	uint8_t output = inputCC;
	uint8_t bitShiftAmount = 7 - bits;
	output >>= bitShiftAmount;
	return output;
	// this is equivalent to:
	// return ((double)input / (double)max) * MIDI_CC_MAX
	// this function converts one range of values to another range.
	// using bit shifts is probably more performant than doubles and division.
	// This function was written by referencing VOPMex's source code.
}

static uint8_t maxValForBitWidth(uint8_t bits){
	uint8_t output=0;
	for (int i=0; i<bits; i++){
		output |= (0b1 << i);
	}
	return output;
}

static uint8_t calcCommonOpParamReg(uint8_t baseCC, uint8_t baseReg, std::vector<uint8_t>& midiEvData, uint8_t channel){ // address
	uint8_t op = midiEvData[0] - baseCC;
	op = swap2and3(op);
	return baseReg + channel + op * 8;
}

static uint8_t handleCommonOpParam(uint8_t paramBitWidth, bool isInvert, std::vector<uint8_t>& midiEvData){
	uint8_t midiVal = midiEvData[1];
	uint8_t opmVal = CCtoRegister(midiVal, paramBitWidth);
	if (isInvert)
		opmVal = maxValForBitWidth(paramBitWidth) - opmVal;
	return opmVal;
}

// process function. This is run for each frame in the current audio block.
std::vector<std::array<float, 2>> YM2151::processFrame(std::vector<midiMessage>& curFrameMidiEvs){
	// printf("YM2151::processFrame\n"); // running successfully
	std::array<bool, YM2151_MAX_CHANNELS> noteOn={false}; // a note on was sent at this position
	for (uint32_t evI=0; evI<curFrameMidiEvs.size(); evI++) { // TODO: because curFrameMidiEvs doesn't need to be modified, use a For Each loop instead.
		// TODO: make this plugin compatible with almost all VOPMex extended mode midi messages. Support for VOPM and VOPMex compatibility mode, and support for register accurate non-inverted ranges for Total Level (unintuitive range where 0 is loud) and others, will be indefinitely delayed.
		uint8_t midiMessageType = curFrameMidiEvs[evI].statusByte & 0xF0; // the 4 least significant bits of the status byte contain the channel. Discard them to get just the midi event type
		
		uint8_t channel=0xFF;
		channel = (curFrameMidiEvs[evI].statusByte) & 0x0F; // https://michd.me/jottings/midi-message-format-reference/
		if (channel > 7) // if channel is higher than the number of channels the YM2151 has, don't process this event and skip to the next.
			continue;

		// convert midi event to register write
		switch (midiMessageType) {
			case 0xF0:{ // SYSEX
				//printf("sysex message received.\n");
				std::vector<uint8_t>& sysexData = curFrameMidiEvs[evI].dataBytes;
				if (sysexData.size() >= 6){
					std::vector<uint8_t> sysexDataStartSlice(sysexData.begin(), sysexData.begin() + 5);
					std::vector<uint8_t> testVector(THYSBELON_SYSEX_MANUFACTURER_ID, THYSBELON_SYSEX_MANUFACTURER_ID + 3);
					testVector.push_back(THAUMOC_SYSEX_PLUGIN_ID);
					testVector.push_back(ID_YM2151);
					if (sysexDataStartSlice == testVector){
						switch (sysexData[5]){
							case 0x01:{ // set YM2151 emulator core to ymfm
								if (chosenCore != ID_ymfm){
									chosenCore = ID_ymfm;
									resetInternalState(0, true);
								}
								break;
							}
							case 0x02:{ // set YM2151 emulator core to Nuked_OPM
								if (chosenCore != ID_Nuked_OPM){
									chosenCore = ID_Nuked_OPM;
									resetInternalState(0, true);
								}
								break;
							}
						}
					}
				}
				break;
			}
				
			case 0xB0: // MIDI_MSG_CONTROLLER
				switch (curFrameMidiEvs[evI].dataBytes[0]){
					case 1:{ // LFOfreq MSB
						uint8_t opmVal = handleCommonOpParam(1, false, curFrameMidiEvs[evI].dataBytes);
						LFOfreq = (opmVal << 7) | (LFOfreq & 0x7F);
						writeReg(0x18, LFOfreq);
						//printf("LFOfreq: %u\n", LFOfreq);
						break;
					}
					case 33:{ // LFOfreq LSB
						uint8_t opmVal = curFrameMidiEvs[evI].dataBytes[1] & 0x7F;
						LFOfreq = (LFOfreq & 0x80) | opmVal;
						writeReg(0x18, LFOfreq);
						//printf("LFOfreq: %u\n", LFOfreq);
						break;
					}
					case 2:{ // LFO_PMD
						uint8_t opmVal = curFrameMidiEvs[evI].dataBytes[1];
						writeReg(0x19, (1 << 7) | opmVal);
						PMDenable = true;
						LFO_PMD_AMDamount = opmVal;
						//printf("PMDenable: %u\n", PMDenable);
						//printf("LFO_PMD_AMDamount: %u\n", LFO_PMD_AMDamount);
						break;
					}
					case 3:{ // LFO_AMD
						uint8_t opmVal = curFrameMidiEvs[evI].dataBytes[1];
						writeReg(0x19, (0 << 7) | opmVal);
						PMDenable = false;
						LFO_PMD_AMDamount = opmVal;
						//printf("PMDenable: %u\n", PMDenable);
						//printf("LFO_PMD_AMDamount: %u\n", LFO_PMD_AMDamount);
						break;
					}
					case 10:{ // pan
						uint8_t opmVal = 0b11;
						if (curFrameMidiEvs[evI].dataBytes[1] < 43) {
							opmVal = 0b01;
						} else if (curFrameMidiEvs[evI].dataBytes[1] >= 43 && curFrameMidiEvs[evI].dataBytes[1] <= 86 ) {
							opmVal = 0b11;
						} else { // x > 86
							opmVal = 0b10;
						}
						writeReg(
							0x20 + channel,
							(opmVal << 6) | (feedbackLevel[channel] << 3) | con[channel]
						);
						pan[channel] = opmVal;
						//printf("pan[channel %u]: %u\n", channel, pan[channel]);
						break;
					}
					case 14:{ // con
						uint8_t opmVal = handleCommonOpParam(3, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							0x20 + channel,
							(pan[channel] << 6) | (feedbackLevel[channel] << 3) | opmVal
						);
						con[channel] = opmVal;
						//printf("con[channel %u]: %u\n", channel, con[channel]);
						break;
					}
					case 15:{ // feedbackLevel
						uint8_t opmVal = handleCommonOpParam(3, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							0x20 + channel,
							(pan[channel] << 6) | (opmVal << 3) | con[channel]
						);
						feedbackLevel[channel] = opmVal;
						//printf("feedbackLevel[channel %u]: %u\n", channel, feedbackLevel[channel]);
						break;
					}
					case 16:
					case 17:
					case 18:
					case 19:{ // totalLevel
						/*
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - 16;
						op = swap2and3(op);
						uint8_t totalLevel = curFrameMidiEvs[evI].dataBytes[1];
						uint8_t TLregIn = 0x7F - totalLevel;
						writeReg(0x60 + channel + op * 8, TLregIn);
						*/
						uint8_t baseCC = 16;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(7, true, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0x60, curFrameMidiEvs[evI].dataBytes, channel), 
							opmVal
						);
						totalLevel[channel][op] = opmVal;
						//printf("totalLevel[channel %u][op %u]: %u\n", channel, op,  totalLevel[channel][op]);
						break;
					}
					case 20:
					case 21:
					case 22:
					case 23:{ // multiply
						uint8_t baseCC = 20;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(4, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0x40, curFrameMidiEvs[evI].dataBytes, channel),
							(detune1[channel][op] << 4) | opmVal
						);
						multiply[channel][op] = opmVal;
						//printf("multiply[channel %u][op %u]: %u\n", channel, op, multiply[channel][op]);
						break;
					}
					case 24:
					case 25:
					case 26:
					case 27:{ // detune1 // TODO: is detune1 register signed or unsigned????
						uint8_t baseCC = 24;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(3, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0x40, curFrameMidiEvs[evI].dataBytes, channel),
							(opmVal << 4) | multiply[channel][op]
						);
						detune1[channel][op] = opmVal;
						//printf("detune1[channel %u][op %u]: %u\n", channel, op, detune1[channel][op]);
						break;
					}
					case 28:
					case 29:
					case 30:
					case 31:{ // detune2
						uint8_t baseCC = 28;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(2, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0xC0, curFrameMidiEvs[evI].dataBytes, channel),
							(opmVal << 6) | decayRate2[channel][op]
						);
						detune2[channel][op] = opmVal;
						//printf("detune2[channel %u][op %u]: %u\n", channel, op, detune2[channel][op]);
						break;
					}
					case 39:
					case 40:
					case 41:
					case 42:{ // keyScale
						uint8_t baseCC = 39;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(2, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0x80, curFrameMidiEvs[evI].dataBytes, channel),
							(opmVal << 6) | attack[channel][op]
						);
						keyScale[channel][op] = opmVal;
						//printf("keyScale[channel %u][op %u]: %u\n", channel, op, keyScale[channel][op]);
						break;
					}
					case 43:
					case 44:
					case 45:
					case 46:{ // attack
						uint8_t baseCC = 43;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(5, true, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0x80, curFrameMidiEvs[evI].dataBytes, channel),
							(keyScale[channel][op] << 6) | opmVal
						);
						attack[channel][op] = opmVal;
						//printf("attack[channel %u][op %u]: %u\n", channel, op, attack[channel][op]);
						break;
					}
					case 47:
					case 48:
					case 49:
					case 50:{ // decayRate1
						uint8_t baseCC = 47;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(5, true, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0xA0, curFrameMidiEvs[evI].dataBytes, channel),
							(AMSenable[channel][op] << 7) | opmVal
						);
						decayRate1[channel][op] = opmVal;
						//printf("decayRate1[channel %u][op %u]: %u\n", channel, op, decayRate1[channel][op]);
						break;
					}
					case 51:
					case 52:
					case 53:
					case 54:{ // decayRate2
						uint8_t baseCC = 51;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(5, true, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0xC0, curFrameMidiEvs[evI].dataBytes, channel),
							(detune2[channel][op] << 6) | opmVal
						);
						decayRate2[channel][op] = opmVal;
						//printf("decayRate2[channel %u][op %u]: %u\n", channel, op, decayRate2[channel][op]);
						break;
					}
					case 55:
					case 56:
					case 57:
					case 58:{ // decayLevel
						uint8_t baseCC = 55;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(4, true, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0xE0, curFrameMidiEvs[evI].dataBytes, channel),
							(opmVal << 4) | releaseRate[channel][op]
						);
						decayLevel[channel][op] = opmVal;
						//printf("decayLevel[channel %u][op %u]: %u\n", channel, op, decayLevel[channel][op]);
						break;
					}
					case 59:
					case 60:
					case 61:
					case 62:{ // releaseRate
						uint8_t baseCC = 59;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(4, true, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0xE0, curFrameMidiEvs[evI].dataBytes, channel),
							(decayLevel[channel][op] << 4) | opmVal
						);
						releaseRate[channel][op] = opmVal;
						//printf("releaseRate[channel %u][op %u]: %u\n", channel, op, releaseRate[channel][op]);
						break;
					}
					case 70:
					case 71:
					case 72:
					case 73:{ // AMSenable
						uint8_t baseCC = 70;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(1, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0xA0, curFrameMidiEvs[evI].dataBytes, channel),
							(opmVal << 7) | decayRate1[channel][op]
						);
						AMSenable[channel][op] = opmVal;
						//printf("AMSenable[channel %u][op %u]: %u\n", channel, op, AMSenable[channel][op]);
						break;
					}
					case 74:{ // LFO force reset
						if (curFrameMidiEvs[evI].dataBytes[1] >= 86) {
							writeReg(0x01, 0b10);
						} else {
							writeReg(0x01, 0);
						}
						//printf("LFO force reset: %u\n", curFrameMidiEvs[evI].dataBytes[1]);
						break;
					}
					case 75:{ // LFO_PMS
						uint8_t opmVal = handleCommonOpParam(3, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							0x38 + channel,
							(opmVal << 4) | LFO_AMS[channel]
						);
						LFO_PMS[channel] = opmVal;
						//printf("LFO_PMS[channel %u]: %u\n", channel, LFO_PMS[channel]);
						break;
					}
					case 76:{ // LFO_AMS
						uint8_t opmVal = handleCommonOpParam(2, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							0x38 + channel,
							(LFO_PMS[channel] << 4) | opmVal
						);
						LFO_AMS[channel] = opmVal;
						//printf("LFO_AMS[channel %u]: %u\n", channel, LFO_AMS[channel]);
						break;
					}
					case 80:{ // noiseEnable
						uint8_t opmVal = handleCommonOpParam(1, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							0x0F,
							(opmVal << 7) | noiseFreq
						);
						noiseEnable = opmVal;
						//printf("noiseEnable: %u\n", noiseEnable);
						break;
					}
					case 81:{ // pitchBendRange
						pitchBendRange = curFrameMidiEvs[evI].dataBytes[1];
						break;
					}
					case 82:{ // noiseFreq
						uint8_t opmVal = handleCommonOpParam(5, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							0x0F,
							(noiseEnable << 7) | opmVal
						);
						noiseFreq = opmVal;
						//printf("noiseFreq: %u\n", noiseFreq);
						break;
					}
					case 93:{ // opMask
						opMask[channel] = curFrameMidiEvs[evI].dataBytes[1] >> 3;
						//printf("opMask[channel %u]: %u\n", channel, opMask[channel]);
						break;
					}
					default:
						break;
				}
				break;
			case 0x80:{ // MIDI_MSG_NOTE_OFF
				//printf("MIDI_MSG_NOTE_OFF. channel: %u.\n", channel);
				if (noteOn[channel]==false && curFrameMidiEvs[evI].dataBytes[0] == lastMidiNote[channel]){ // This noteOn variable only tracks if a noteOn has been sent at this exact time. If a Note On and a Note Off occur at the same time on the same channel, the Note On should take priority. If this note-off message is for a different note than the most recently played note (trailing note end), then don't send a note-off to the OPM.
					// uint8_t SNCNregIn = ((opMask[channel] & 0xF) << 3) | (channel & 0b111);
					uint8_t SNCNregIn = 0x00 | (channel & 0b111);
					writeReg(0x08, SNCNregIn);
					//printf("MIDI_MSG_NOTE_OFF. channel: %u, SNCNregIn: %u.\n", channel, SNCNregIn);
				}
				break;
			}
			case 0x90:{ // MIDI_MSG_NOTE_ON
				//printf("MIDI_MSG_NOTE_ON. note: %u, velocity: %u, channel: %u.\n", curFrameMidiEvs[evI].dataBytes[0], curFrameMidiEvs[evI].dataBytes[1], channel);
				noteOn[channel] = true;
				uint8_t noteNumber = curFrameMidiEvs[evI].dataBytes[0];
				if (noteNumber != lastMidiNote[channel]){
					std::array<uint8_t, 3> noteOctaveKeyfrac = midiNoteAndPitchBend2ymNoteOctaveKeyFrac(noteNumber, lastMidiPitchBend[channel]);
					uint8_t OCTNOTEregIn = ((noteOctaveKeyfrac[1] & 0b111) << 4) | (noteOctaveKeyfrac[0] & 0xF);
					writeReg(0x28 + channel, OCTNOTEregIn);
					uint8_t KFregIn = (noteOctaveKeyfrac[2] & 0b111111) << 2; // TODO: read what's currently in the register, and choose not to write to it if it's the same as this calculated value?
					writeReg(0x30 + channel, KFregIn);
					lastMidiNote[channel] = noteNumber;
				}
				uint8_t velocity = curFrameMidiEvs[evI].dataBytes[1];
				if (velocity >= 64) { // only send a note on if velocity is high; if velocity is low, just change pitch.
					uint8_t SNCNregIn = ((opMask[channel] & 0xF) << 3) | (channel & 0b111);
					writeReg(0x08, SNCNregIn);
				}
				break;
			}
			case 0xE0:{ // MIDI_MSG_PITCH
				//printf("MIDI_MSG_PITCH. note: %u, channel: %u.\n", curFrameMidiEvs[evI].dataBytes[0], channel);
				//uint8_t pitchBend = curFrameMidiEvs[evI].dataBytes[0];
				uint16_t pitchBend = (((uint16_t)curFrameMidiEvs[evI].dataBytes[1] & 0x7F)<<7) | (curFrameMidiEvs[evI].dataBytes[0] & 0x7F);
				if (pitchBend != lastMidiPitchBend[channel]){
					std::array<uint8_t, 3> noteOctaveKeyfrac = midiNoteAndPitchBend2ymNoteOctaveKeyFrac(lastMidiNote[channel], pitchBend);
					uint8_t OCTNOTEregIn = ((noteOctaveKeyfrac[1] & 0b111) << 4) | (noteOctaveKeyfrac[0] & 0xF);
					writeReg(0x28 + channel, OCTNOTEregIn);
					uint8_t KFregIn = (noteOctaveKeyfrac[2] & 0b111111) << 2;
					writeReg(0x30 + channel, KFregIn);
					lastMidiPitchBend[channel] = pitchBend;
				}
				break;
			}
			default:
				break;
		}
	}
	
	// run the emulator for one audio frame, then send the output to the DAW
	//float outputL = 0;
	//float outputR = 0;
	std::vector<std::array<float, 2>> output = {};
	std::vector<std::array<int16_t, 2>> output16 = {};
	// TODO: rate conversion sounds awful. Fix it. It is impossible to do rate conversion by only going sample by sample. Rate conversion has to be done with an entire audio block, and the value of every individual sample needs to be adjusted. I need to rewrite much of this plugin's structure, so that each soundchip returns audio in blocks rather than single samples. As for this YM2151 core cpp, I might be able to keep the logic that clocks the OPM a certain number of times for each DAW frame to go at roughly the same speed as the DAW; but instead of using this logic for audio, it should ONLY be used to write to the OPM's registers at the correct time. For audio, I should capture every single sample the opm generates every time renderSample() is run, and store them all in an audio block; I will return this audio block to the generic plugin core, where it will use a rate conversion library to convert the audio block from 62500 Hz (or whatever the OPM's sample rate currently is) to 44100 Hz (or whatever the DAW's sample rate currently is).
	if (numOfEmuSamplesInOneDawSample >= 1){
		for (double i = numOfEmuSamplesInOneDawSample; i >= 1; i--){
			//output16 = renderSample();
			output16.push_back(renderSample());
		}
	}
	rateConvRemainder += (numOfEmuSamplesInOneDawSample - floor(numOfEmuSamplesInOneDawSample));
	if (rateConvRemainder >= 1) {
		for (double i = rateConvRemainder; i >= 1; i--){
			output16.push_back(renderSample());
		}
		rateConvRemainder = (rateConvRemainder - floor(rateConvRemainder));
	}
	/*
	if (output16.first != 0 || output16.second != 0){
		printf("output16 is not 0\n");
	}
	*/
	//outputL = (float)output16.first / (float)32768;
	//outputR = (float)output16.second / (float)32768;
	unsigned int output16size = output16.size();
	output.resize(output16size); // might improve performance. .reserve() does NOT work here, because unlike in other high-level programming languages like JavaScript, myVector[3]=1 will *never* add new elements to the vector; it just writes into an area of memory, without updating the vector's size and other properties.
	for (int i=0; i<output16size; i++){
		std::array<float, 2> tempArray = {0, 0};
		output[i] = tempArray;
		for (int stereo=0; stereo<2; stereo++) {
			output[i][stereo] = (float)output16[i][stereo] / (float)32768;
			//if (output[i][stereo] != 0)
			//	printf("YM2151 output is %f.\n", output[i][stereo]);
		}
	}
	//printf("YM2151: output16size: %u, output.size(): %lu.\n", output16size, output.size());
	return output;
}
