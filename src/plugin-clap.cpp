// https://nakst.gitlab.io/tutorial/clap-part-1.html
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <vector>
#include "clap/clap.h"
#include "plugin-core.hpp"

struct ThaumocPlugin {
	clap_plugin_t plugin;
	const clap_host_t *host;
	
	ThaumocCore core; // A standards agnostic core. This core will point to another core that emulates one sound chip.
	bool prevPlaying;
};

static const clap_plugin_descriptor_t pluginDescriptor = {
	.clap_version = CLAP_VERSION_INIT,
	.id = "Thysbelon.Thaumoc",
	.name = "Thaumoc",
	.vendor = "Thysbelon",
	.url = "https://github.com/Thysbelon/Thaumoc-VST",
	.manual_url = "https://github.com/Thysbelon/Thaumoc-VST",
	.support_url = "https://github.com/Thysbelon/Thaumoc-VST",
	.version = "1.0.0",
	.description = "A virtual instrument that can emulate many different retro soundchips.",

	.features = (const char *[]) {
		CLAP_PLUGIN_FEATURE_INSTRUMENT,
		CLAP_PLUGIN_FEATURE_SYNTHESIZER,
		CLAP_PLUGIN_FEATURE_STEREO,
		NULL,
	},
};

static const clap_plugin_note_ports_t extensionNotePorts = {
	.count = [] (const clap_plugin_t *plugin, bool isInput) -> uint32_t {
		return isInput ? 1 : 0;
	},

	.get = [] (const clap_plugin_t *plugin, uint32_t index, bool isInput, clap_note_port_info_t *info) -> bool {
		if (!isInput || index) return false;
		info->id = 0;
		info->supported_dialects = CLAP_NOTE_DIALECT_MIDI;
		info->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;
		snprintf(info->name, sizeof(info->name), "%s", "Note Port");
		return true;
	},
};

static const clap_plugin_audio_ports_t extensionAudioPorts = {
	.count = [] (const clap_plugin_t *plugin, bool isInput) -> uint32_t { 
		return isInput ? 0 : 1; 
	},

	.get = [] (const clap_plugin_t *plugin, uint32_t index, bool isInput, clap_audio_port_info_t *info) -> bool {
		if (isInput || index) return false;
		info->id = 0;
		info->channel_count = 2;
		info->flags = CLAP_AUDIO_PORT_IS_MAIN;
		info->port_type = CLAP_PORT_STEREO;
		info->in_place_pair = CLAP_INVALID_ID;
		snprintf(info->name, sizeof(info->name), "%s", "Audio Output");
		return true;
	},
};

static const clap_plugin_t pluginClass = { // contains all of the plugin methods that will be called by the DAW
	.desc = &pluginDescriptor,
	.plugin_data = nullptr,

	.init = [] (const clap_plugin *_plugin) -> bool {
		ThaumocPlugin *self = (ThaumocPlugin *) _plugin->plugin_data;
		
		(void)self; // silence compiler warning about unused variable. This variable is here in case I need to use it later.
		
		return true;
	},

	.destroy = [] (const clap_plugin *_plugin) {
		printf("Destroy\n");
		ThaumocPlugin *plugin = (ThaumocPlugin *) _plugin->plugin_data;
		free(plugin);
	},

	.activate = [] (const clap_plugin *_plugin, double sampleRate, uint32_t minimumFramesCount, uint32_t maximumFramesCount) -> bool { 
		printf("Activate\n");
		ThaumocPlugin *self = (ThaumocPlugin *) _plugin->plugin_data;
		resetInternalState(&(self->core), sampleRate, true); // !
		printf("resetInternalState success.\n");
		self->prevPlaying=false;
		printf("Activate success.\n");
		return true;
	},

	.deactivate = [] (const clap_plugin *_plugin) {
		printf("Deactivate\n");
	},

	.start_processing = [] (const clap_plugin *_plugin) -> bool {
		printf("start_processing\n");
		return true;
	},

	.stop_processing = [] (const clap_plugin *_plugin) {
		printf("stop_processing\n");
	},

	.reset = [] (const clap_plugin *_plugin) {
		printf("Reset\n");
		ThaumocPlugin *self = (ThaumocPlugin *) _plugin->plugin_data;
		resetInternalState(&(self->core));
		self->prevPlaying=false;
	},

	.process = [] (const clap_plugin *_plugin, const clap_process_t *process) -> clap_process_status {
		//printf("process\n");
		ThaumocPlugin *self = (ThaumocPlugin *) _plugin->plugin_data;
		
		assert(process->audio_outputs_count == 1);
		assert(process->audio_inputs_count == 0);

		const uint32_t frameCount = process->frames_count;
		//printf("got frameCount.\n");
		float *outputL;
		float *outputR;
		outputL = process->audio_outputs[0].data32[0];
		outputR = process->audio_outputs[0].data32[1];
		//printf("got outputL and outputR.\n");
		
		std::vector<std::array<float, 2>> ThaumocOutAuBlock = {};
		
		// put this block's midi events in a regular array to make processing easier.
		std::vector<const clap_event_header_t*> midiEvArray; // contains both CLAP_EVENT_MIDI and CLAP_EVENT_MIDI_SYSEX
		{
			const uint32_t inputEventCount = process->in_events->size(process->in_events); // transport events are NEVER contained here. Only one transport event is sent per block, in process->transport
			for (uint32_t eventIndex = 0; eventIndex<inputEventCount; eventIndex++){
				const clap_event_header_t *event = process->in_events->get(process->in_events, eventIndex);
				if (event->type == CLAP_EVENT_MIDI || event->type == CLAP_EVENT_MIDI_SYSEX){
					midiEvArray.push_back(event);
				}
			}
		}
		
		for (uint32_t curFrame = 0; curFrame<frameCount; curFrame++){
			// output silence
			outputL[curFrame] = 0;
			outputR[curFrame] = 0;
			
			// store all midi events that happen at the same frame in a sub-vector
			std::vector<const clap_event_header_t*> curFrameMidiEvs; // use this to reorder conflicting simultaneous midi events
			for (uint32_t evI=0; evI<midiEvArray.size(); evI++) {
				if (midiEvArray[evI]==NULL) continue;
				if (curFrame >= midiEvArray[evI]->time) {
					curFrameMidiEvs.push_back(midiEvArray[evI]);
					midiEvArray[evI]=NULL;
				} /* else if (midiEvArray[evI]->time.frames > pos) {
					break; // events in midiEvArray are stored in chronological order, so once we reach the first event that is scheduled after the current position, we can assume that the rest of the events in the array are also not ready to be played.
				}
				*/
			}
			
			std::vector<midiMessage> curFrameMidiEvsGeneric;
			for (uint32_t evI=0; evI<curFrameMidiEvs.size(); evI++) { // convert
				midiMessage newEv;
				newEv.statusByte = 0; // marker for an invalid event
				if (curFrameMidiEvs[evI]->type == CLAP_EVENT_MIDI_SYSEX) {
					newEv.statusByte = 0xF0;
					const uint8_t* sysexData = ((clap_event_midi_sysex_t*)curFrameMidiEvs[evI])->buffer;
					const uint32_t sysexSize = ((clap_event_midi_sysex_t*)curFrameMidiEvs[evI])->size;
					if (sysexData[0] == 0xF0) {
						sysexData++; // move the pointer forward one byte.
						//printf("Had to advance sysexData pointer\n");
					}
					for (uint32_t i=0; i<sysexSize; i++){
						if (sysexData[i]==0xF7) break;
						newEv.dataBytes.push_back(sysexData[i]);
					}
				} else if (curFrameMidiEvs[evI]->type == CLAP_EVENT_MIDI) {
					newEv.statusByte = (((clap_event_midi_t*)curFrameMidiEvs[evI])->data)[0];
					if (newEv.statusByte == 0xFF){
						printf("Received CLAP midi text event.\n");
						if ( (((clap_event_midi_t*)curFrameMidiEvs[evI])->data)[1] == 0x01 || (((clap_event_midi_t*)curFrameMidiEvs[evI])->data)[1] == 0x06 ){
							uint8_t len =(((clap_event_midi_t*)curFrameMidiEvs[evI])->data)[2];
							for (int i=0; i<len; i++){
								newEv.dataBytes.push_back((((clap_event_midi_t*)curFrameMidiEvs[evI])->data)[i+3]);
							}
						} else {
							continue;
						}
					} else {
						for (int i=0; i<2; i++){
							newEv.dataBytes.push_back((((clap_event_midi_t*)curFrameMidiEvs[evI])->data)[i+1]);
						}
					}
				}
				curFrameMidiEvsGeneric.push_back(newEv);
			}
			
			// now that we have collected all the midi events that happen simultaneously on this position, we can convert them into APU writes.
			//std::pair<float, float> outputs = processFrame(&(self->core), curFrameMidiEvsGeneric);
			//printf("About to run processFrame.\n");
			std::vector<std::array<float, 2>> frameOutputs = processFrame(&(self->core), curFrameMidiEvsGeneric); // for example: if the host sample rate is 44100 Hz, and the emulated chip has a sample rate of 88200 Hz, that's 2 emuFrames for every host frame, so the length of this frameOutputs vector will always be 2. All of these frames are added onto ThaumocOutAuBlock, then ThaumocOutAuBlock gets rate converted to the proper frameCount and sample rate that the host needs.
			//printf("Successfully ran processFrame.\n");
			ThaumocOutAuBlock.reserve(ThaumocOutAuBlock.size() + frameOutputs.size()); // might improve performance
			//printf("ThaumocOutAuBlock.reserve(ThaumocOutAuBlock.size() + frameOutputs.size()); success.\n");
			ThaumocOutAuBlock.insert(ThaumocOutAuBlock.end(), frameOutputs.begin(), frameOutputs.end());
			//printf("ThaumocOutAuBlock.insert(ThaumocOutAuBlock.end(), frameOutputs.begin(), frameOutputs.end()); success.\n");
			//outputL[curFrame] = outputs.first;
			//outputR[curFrame] = outputs.second;
		}
		bool doRateConvert = false;
		if (doRateConvert) {
			/*
			std::vector<std::array<float, 2>> rateConvertedAuBlock = rateConvert(ThaumocOutAuBlock); // TODO: implement.
			// send audio to host.
			for (int i=0; i<frameCount; i++){
				outputL[i] = rateConvertedAuBlock[i][0];
				outputR[i] = rateConvertedAuBlock[i][1];
			}
			*/
		} else {
			unsigned int thaumocBlockSize = ThaumocOutAuBlock.size();
			//printf("frameCount: %u, thaumocBlockSize: %u.\n", frameCount, thaumocBlockSize);
			for (int i=0; i<frameCount && i<thaumocBlockSize; i++){
				outputL[i] = ThaumocOutAuBlock[i][0];
				//if (outputL[i] != 0)
				//	printf("outputL[%d] is %f\n", i, outputL[i]);
				outputR[i] = ThaumocOutAuBlock[i][1];
				//if (outputR[i] != 0)
				//	printf("outputR[%d] is %f\n", i, outputR[i]);
			}
		}
		
		
		
		
		// check if the DAW has just paused. If true, call resetInternalState
		const clap_event_transport_t* blockTransportEvent;
		blockTransportEvent = process->transport;
		if (blockTransportEvent != nullptr) {
			bool isPlaying = ((blockTransportEvent->flags) & CLAP_TRANSPORT_IS_PLAYING) ? true : false;
			if (isPlaying != self->prevPlaying) {
				if (isPlaying == false) {
					printf("isPlaying == false\n");
					//debugPrint(&(self->core));
					resetInternalState(&(self->core));
					self->prevPlaying=false;
					//debugPrint(&(self->core));
				} else {
					printf("isPlaying == true\n");
					self->prevPlaying = isPlaying;
				}
			}
		}
		
		return CLAP_PROCESS_CONTINUE;
	},

	.get_extension = [] (const clap_plugin *plugin, const char *id) -> const void * {
		//printf("get_extension\n");
		if (0 == strcmp(id, CLAP_EXT_NOTE_PORTS )) return &extensionNotePorts;
		if (0 == strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &extensionAudioPorts;
		return nullptr;
	},

	.on_main_thread = [] (const clap_plugin *_plugin) {
		printf("on_main_thread\n");
	},
};

static const clap_plugin_factory_t pluginFactory = {
	.get_plugin_count = [] (const clap_plugin_factory *factory) -> uint32_t { 
		return 1; 
	},

	.get_plugin_descriptor = [] (const clap_plugin_factory *factory, uint32_t index) -> const clap_plugin_descriptor_t * { 
		return index == 0 ? &pluginDescriptor : nullptr; 
	},

	.create_plugin = [] (const clap_plugin_factory *factory, const clap_host_t *host, const char *pluginID) -> const clap_plugin_t * {
		if (!clap_version_is_compatible(host->clap_version) || strcmp(pluginID, pluginDescriptor.id)) {
			return nullptr;
		}

		ThaumocPlugin *plugin = (ThaumocPlugin *) calloc(1, sizeof(ThaumocPlugin));
		plugin->host = host;
		plugin->plugin = pluginClass;
		plugin->plugin.plugin_data = plugin;
		return &plugin->plugin;
	},
};

extern "C" const clap_plugin_entry_t clap_entry = {
	.clap_version = CLAP_VERSION_INIT,

	.init = [] (const char *path) -> bool { 
		return true; 
	},

	.deinit = [] () {},

	.get_factory = [] (const char *factoryID) -> const void * {
		return strcmp(factoryID, CLAP_PLUGIN_FACTORY_ID) ? nullptr : &pluginFactory;
	},
};
