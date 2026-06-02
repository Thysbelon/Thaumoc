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

int YM2151::writeReg(uint8_t reg /*address*/, uint8_t data){
	printf("YM2151::writeReg\n");
	switch(chosenCore){
		case ID_ymfm:{
			std::unique_ptr<ymfm::ym2151>& tempPtr = std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt);
			tempPtr->write(0, reg);
			tempPtr->write(1, data);
			break;
		}
		case ID_Nuked_OPM:{ // TODO: TEST this busy check and make sure it's good.
			opm_t* tempPtr = std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt).get();
			if (tempPtr->write_busy){
				YM2151regWrite curWrite = {reg, data};
				regWriteQueue.push(curWrite);
			} else {
				OPM_Write(tempPtr, 0, reg);
				OPM_Write(tempPtr, 1, data);
			}
			break;
		}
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
			opm_t* tempPtr = std::get<std::unique_ptr<opm_t>>(emuCorePtrVrnt).get();
			int32_t out_Nuked_OPM[2] = {0};
			for (int i = 0; i < 32; i++){ // have to run OPM_Clock this many times to get one sample.
				OPM_Clock(tempPtr, out_Nuked_OPM, nullptr, nullptr, nullptr);
				int regWriteQueueSize = regWriteQueue.size();
				for(int writeI = 0; writeI < regWriteQueueSize; writeI++){
					if (!(tempPtr->write_busy)){ // if the OPM isn't busy, keep writing to it.
						OPM_Write(tempPtr, 0, regWriteQueue.front().reg);
						OPM_Write(tempPtr, 1, regWriteQueue.front().data);
						regWriteQueue.pop();
					} else {break;} // The moment that the OPM becomes busy, stop attempting to write to it and go to the next OPM_Clock.
				}
			}
			output = {out_Nuked_OPM[0], out_Nuked_OPM[1]};
			break;
		}
		default:
			printf("Warning: Unknown YM2151 emulation core\n");
			break;
	}
	return output;
}

static double getNumOfEmuSamplesInOneDawSample(double DAWsampleRate, double emuSampleRate){ // TODO: Run this when resetInternalState and when a command to change the clock rate is received.
	printf("getNumOfEmuSamplesInOneDawSample\n");
	double lenOfOneDawSample = 1 / DAWsampleRate; // in a fraction of a second.
	double lenOfOneEmuSample = 1 / emuSampleRate;
	return lenOfOneDawSample / lenOfOneEmuSample;
}

int YM2151::recalcSampleRates(){
	printf("recalcSampleRates\n");
	switch(chosenCore){
		case ID_ymfm:{
			std::unique_ptr<ymfm::ym2151>& tempPtr = std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt);
			emuSampleRate = (double)(tempPtr->sample_rate(clock));
			break;
		}
		case ID_Nuked_OPM:{
			emuSampleRate = (double)clock / 32; // 32 master clock cycles per sample.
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
			break;
		}
		case ID_Nuked_OPM:{
			if (std::holds_alternative<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt)){
				std::get<std::unique_ptr<ymfm::ym2151>>(emuCorePtrVrnt) = nullptr;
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
			// any necessary register writes go here.
			break;
		}
		default:
			break;
	}
	
	if (DAWsampleRateChanged)
		recalcSampleRates();
	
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
	printf("midiNoteToYM2151noteAndOctave\n");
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

static std::array<uint8_t, 3> midiNoteAndPitchBend2ymNoteOctaveKeyFrac(uint8_t midiNote, uint16_t midiPitchBend){
	printf("midiNoteAndPitchBend2ymNoteOctaveKeyFrac\n");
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
			const int pitchBendRange = 2; // TODO: have this be set by RPN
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
			}
				break;
				
			case 0xB0: // MIDI_MSG_CONTROLLER
				switch (curFrameMidiEvs[evI].dataBytes[0]){
					case 7:{ // MIDI_CTL_MSB_MAIN_VOLUME
						printf("MIDI_CTL_MSB_MAIN_VOLUME. value: %u, channel: %u.\n", curFrameMidiEvs[evI].dataBytes[1], channel);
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
						writeReg(
							calcCommonOpParamReg(baseCC, 0x60, curFrameMidiEvs[evI].dataBytes, channel), 
							handleCommonOpParam(7, true, curFrameMidiEvs[evI].dataBytes)
						);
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
						break;
					}
					case 24:
					case 25:
					case 26:
					case 27:{ // detune1
						uint8_t baseCC = 24;
						uint8_t op = curFrameMidiEvs[evI].dataBytes[0] - baseCC;
						uint8_t opmVal = handleCommonOpParam(3, false, curFrameMidiEvs[evI].dataBytes);
						writeReg(
							calcCommonOpParamReg(baseCC, 0x40, curFrameMidiEvs[evI].dataBytes, channel),
							(opmVal << 4) | multiply[channel][op]
						);
						detune1[channel][op] = opmVal;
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
						break;
					}
					default:
						break;
				}
				break;
			case 0x80:{ // MIDI_MSG_NOTE_OFF
				printf("MIDI_MSG_NOTE_OFF. channel: %u.\n", channel);
				if (noteOn[channel]==false){ // This noteOn variable only tracks if a noteOn has been sent at this exact time. If a Note On and a Note Off occur at the same time on the same channel, the Note On should take priority.
					uint8_t SNCNregIn = 0x00;
					writeReg(0x08, SNCNregIn);
				}
				break;
			}
			case 0x90:{ // MIDI_MSG_NOTE_ON
				printf("MIDI_MSG_NOTE_ON. note: %u, velocity: %u, channel: %u.\n", curFrameMidiEvs[evI].dataBytes[0], curFrameMidiEvs[evI].dataBytes[1], channel);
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
				printf("MIDI_MSG_PITCH. note: %u, channel: %u.\n", curFrameMidiEvs[evI].dataBytes[0], channel);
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
