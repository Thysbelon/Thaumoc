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
		printf("\"self->chipCore\" is \"true\".\n");
		self->chipCore->resetInternalState(self->sampleRate, fullReset);
	} else {
		printf("\"self->chipCore\" is \"false\".\n");
		self->chipCore = std::make_unique<SoundChip>();
		printf("Successfully created base chipCore.\n");
	}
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
		// Process text events to change the curent sound chip.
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
							//const uint32_t sysexSize = curFrameMidiEvs[evI].dataBytes.size();
							if (curFrameMidiEvs[evI].dataBytes.size() < 6){
								printf("sysex size too small.\n");
								continue;
							}
							uint8_t curChip = sysexData[4];
							uint8_t curChipCom = sysexData[5];
							if(curChipCom==0x00){ // init chip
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
								if (self->chipCore)
									self->chipCore->resetInternalState(self->sampleRate, true); // Crash here on YM2151.
								auto stop = std::chrono::high_resolution_clock::now();
								auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(stop - start);
								printf("Chip initialized. %ld ms.\n", duration.count());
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