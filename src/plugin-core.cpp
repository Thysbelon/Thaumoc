#include <string.h>
#include <string>
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <vector>
#include <utility>
#include <chrono> // for measuring performance
#include "plugin-core.hpp"
#ifdef USE_GB_DMG
#include "GB_DMG/plugin-gameboy-core.hpp" // ?
#endif
#ifdef USE_YM2151
#include "YM2151/plugin-YM2151-core.hpp"
#endif

void resetInternalState(ThaumocCore* self, double rate, bool fullReset){
	if (rate) {
		printf("DAW sample rate: %lf\n", rate);
		self->sampleRate=rate;
	} else if (self->sampleRate) { 
		
	} else {
		printf("Warning: sample rate not set!\n");
	}
	if (self->chipCore){
		//printf("\"self->chipCore\" is \"true\".\n");
		self->chipCore->resetInternalState(self->sampleRate, fullReset);
		self->doRateConvert = (self->sampleRate != self->chipCore->emuSampleRate && self->chipCore->emuSampleRate != 0);
		printf("doRateConvert: %s, self->sampleRate: %lf, self->chipCore->emuSampleRate: %lf\n", self->doRateConvert ? "true" : "false", self->sampleRate, self->chipCore->emuSampleRate);
		if (self->doRateConvert) {
			if (self->resamplerState == nullptr)
				self->resamplerState = src_new(SRC_SINC_BEST_QUALITY, 2 /*stereo channels*/, nullptr /*pointer to write error numbers to. Null for now*/);
		} else {
			if (self->resamplerState != nullptr) {
				src_delete(self->resamplerState);
				self->resamplerState = nullptr;
			}
		}
	} else {
		//printf("\"self->chipCore\" is \"false\".\n");
		self->chipCore = std::make_unique<SoundChip>();
		printf("Successfully created base chipCore.\n");
	}
	src_reset(self->resamplerState);
}

uint8_t convertMidiValToRange(uint8_t inMidiVal, uint8_t outValMax){ // used to convert midi vals to register bit val range.
	const uint8_t MIDI_CC_MAX = 0x7F;
	return (uint8_t)round((float)outValMax * ((float)inMidiVal / MIDI_CC_MAX));
}

// process function. This is run for each frame in the current audio block. Hopefully this works with most plugin standards
std::vector<std::array<float, 2>> processFrame(ThaumocCore* self, std::vector<midiMessage>& curFrameMidiEvs){
	// these boolean arrays exist to make sure that simultaneous events don't accidently overwrite each other.
	for (uint32_t evI=0; evI<curFrameMidiEvs.size(); evI++) {
		uint8_t midiMessageType = curFrameMidiEvs[evI].statusByte & 0xF0; // the 4 least significant bits of the status byte contain the channel. Discard them to get just the midi event type
		
		uint8_t channel=0xFF;
		channel = (curFrameMidiEvs[evI].statusByte) & 0x0F; // https://michd.me/jottings/midi-message-format-reference/
		switch (midiMessageType) {
			
			case 0xF0: { // SYSEX
				printf("sysex message received.\n");
				//printf("sysexSize: %u\n", sysexSize);
				std::vector<uint8_t>& sysexData = curFrameMidiEvs[evI].dataBytes;
				if (sysexData[0] == 0x00) {
					std::vector<uint8_t> inManufacturerID(sysexData.begin(), sysexData.begin() + 3);
					std::vector<uint8_t> thysbeID(THYSBELON_SYSEX_MANUFACTURER_ID, THYSBELON_SYSEX_MANUFACTURER_ID + 3);
					if (inManufacturerID == thysbeID){
						printf("Thysbelon sysex.\n");
						if (sysexData[3] == THAUMOC_SYSEX_PLUGIN_ID){
							printf("Thaumoc sysex.\n");
							if (curFrameMidiEvs[evI].dataBytes.size() < 6){
								printf("sysex size too small.\n");
								continue;
							}
							uint8_t curChip = sysexData[4];
							uint8_t curChipCom = sysexData[5];
							switch (curChipCom){ // list of commands that every chip has.
								case 0x00:{ // initialize chip.
									printf("Init chip.\n");
									auto start = std::chrono::high_resolution_clock::now();
									switch (curChip){
#ifdef USE_GB_DMG
										case ID_GB_DMG:{
											printf("Initializing GB_DMG...\n");
											self->chipCore = std::make_unique<GB_DMG>(); // This safely deletes any previous sound chips https://cplusplus.com/reference/memory/unique_ptr/operator=/
											break;
										}
#endif
#ifdef USE_YM2151
										case ID_YM2151:{
											printf("Initializing YM2151...\n");
											self->chipCore = std::make_unique<YM2151>();
											break;
										}
#endif
										case ID_MSM6258:{
											break;
										}
										default:
											printf("Unknown/unsupported/disabled chip 0x%02X.\n", curChip);
											break;
									}
									if (self->chipCore){
										resetInternalState(self, 0, true);
									}
									auto stop = std::chrono::high_resolution_clock::now();
									auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(stop - start);
									printf("Chip initialized. %ld ms.\n", duration.count());
									break;
								}
								case 0x7F:{ // change chip clock. Applies to multiple chips, but may not be implemented for *every* chip
									if (sysexData.size() >= 7){
										std::vector<uint8_t> sysexDataClockSlice(sysexData.begin() + 6, sysexData.end());
										// example of command to set clock speed of a YM2151 to 3579545 Hz:
										// F0 00 43 16 08 03 7F 03 05 07 09 05 04 05 F7
										// example of command to set clock speed of a YM2151 to 4000000 Hz:
										// F0 00 43 16 08 03 7F 04 00 00 00 00 00 00 F7
										
										uint32_t calculatedClock = 0;
										unsigned int sysexDataClockSliceSize = sysexDataClockSlice.size();
										for (int i=sysexDataClockSliceSize-1; i>=0; i--){
											calculatedClock += (sysexDataClockSlice[i] * (uint32_t)pow(10, (sysexDataClockSliceSize-1) - i));
										}
										printf("calculatedClock: %u\n", calculatedClock);
										self->chipCore->clock = calculatedClock;
										
										resetInternalState(self, 0, true);
									}
									break;
								}
								default:
									break;
							}
						}
					}
				} else if (curFrameMidiEvs[evI].dataBytes.size() >= 4) {
					std::vector<uint8_t> gmResetVector(GM_RESET_UNIVERSAL_SYSEX, GM_RESET_UNIVERSAL_SYSEX + 4);
					if (sysexData == gmResetVector) {
						// reset all "userVol" and similar values (anything like CC7 Volume or CC11 Expression should be reset to max value. Everything else should be reset to 0). resetInternalState of chip to stop currently playing notes. Do not reset other "permanent" user parameters like current GB model and GB wavetable. https://www.sweetwater.com/insync/gm-reset/
						self->chipCore->gmReset(); // TODO: implement gmReset for all sound chips.
					}
				}
				printf("\nend of sysex\n");
				break;
			}
			default:
				break;
		}
	}
	if (self->chipCore){
		return self->chipCore->processFrame(curFrameMidiEvs);
	} else {
		std::array<float, 2> tempArray = {0, 0};
		std::vector<std::array<float, 2>> tempVector = {tempArray};
		return tempVector;
	}
}

void renderAudioBlock(std::vector<std::vector<midiMessage>>& allFramesMidiEvs, const uint32_t frameCount, float* outputL, float* outputR, ThaumocCore* self){ //TODO: is this way of handling output compatible with other plugin frameworks like LV2?
	std::vector<std::array<float, 2>> ThaumocOutAuBlock = {};
	for (int i=0; i<frameCount; i++){
		std::vector<std::array<float, 2>> frameOutputs = processFrame(self, allFramesMidiEvs[i]); // for example: if the host sample rate is 44100 Hz, and the emulated chip has a sample rate of 88200 Hz, that's 2 emuFrames for every host frame, so the length of this frameOutputs vector will always be 2. All of these frames are added onto ThaumocOutAuBlock, then ThaumocOutAuBlock gets rate converted to the proper frameCount and sample rate that the host needs.
		//printf("Successfully ran processFrame.\n");
		ThaumocOutAuBlock.reserve(ThaumocOutAuBlock.size() + frameOutputs.size()); // might improve performance
		//printf("ThaumocOutAuBlock.reserve(ThaumocOutAuBlock.size() + frameOutputs.size()); success.\n");
		ThaumocOutAuBlock.insert(ThaumocOutAuBlock.end(), frameOutputs.begin(), frameOutputs.end());
	}
	
	if (self->doRateConvert) {
		//bool ThaumocOutIsZero = true;
		unsigned int thaumocBlockSize = ThaumocOutAuBlock.size();
		//printf("thaumocBlockSize: %u, frameCount: %u\n", thaumocBlockSize, frameCount);
		for (int i=0; i<thaumocBlockSize; i++){
			//if ((ThaumocOutAuBlock[i][0] != 0 || ThaumocOutAuBlock[i][1] != 0) && ThaumocOutIsZero == true) ThaumocOutIsZero = false;
			self->ThaumocOutAuBlockArray[i*2] = ThaumocOutAuBlock[i][0];
			self->ThaumocOutAuBlockArray[(i*2)+1] = ThaumocOutAuBlock[i][1];
		}
		if (/*ThaumocOutIsZero == false*/ true) { // src_process may need to be run constantly, even during silence, to properly rate convert.
			SRC_DATA src_data;
			memset (&src_data, 0, sizeof (src_data)) ;
			src_data.data_in = self->ThaumocOutAuBlockArray;
			src_data.data_out = self->outputInterleavedArray;
			src_data.input_frames = thaumocBlockSize;
			src_data.output_frames = frameCount;
			src_data.src_ratio = self->sampleRate /*outputRate*/ / self->chipCore->emuSampleRate /*inputRate*/; // TODO: only do this division on resetInternalState?
			
			int errorNum = src_process(self->resamplerState, &src_data);
			
			if (errorNum != 0) printf("Resampler error: %s\n", src_strerror( errorNum ) );
			
			//if (src_data.output_frames_gen == 0) printf("Resampler: no output frames generated\n");
			
			// send audio to host.
			for (int i=0; i<frameCount; i++){
				outputL[i] = self->outputInterleavedArray[i*2];
				outputR[i] = self->outputInterleavedArray[(i*2)+1];
			}
		}
	} else {
		unsigned int thaumocBlockSize = ThaumocOutAuBlock.size();
		//printf("frameCount: %u, thaumocBlockSize: %u.\n", frameCount, thaumocBlockSize);
		for (int i=0; i<frameCount && i<thaumocBlockSize; i++){
			outputL[i] = ThaumocOutAuBlock[i][0];
			outputR[i] = ThaumocOutAuBlock[i][1];
		}
	}
}

void debugPrint(ThaumocCore* self){
	printf("debugPrint\n");
	/*
	if (self->chipCore->ID == ID_GB_DMG){
		GB_DMG* GB_DMG_Core = dynamic_cast<GB_DMG*>(self->chipCore.get());
		for (int i=0; i<4; i++){
			printf("GB_DMG_Core->userVol[%d] == %u\n", i, GB_DMG_Core->userVol[i]); 
			printf("GB_DMG_Core->userEnvLen[%d] == %u\n", i, GB_DMG_Core->userEnvLen[i]); 
			printf("GB_DMG_Core->userEnvDirec[%d] == %u\n", i, GB_DMG_Core->userEnvDirec[i]); 
		}
	}
	*/
}