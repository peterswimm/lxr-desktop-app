// The LXR as a CLAP instrument: notes in (CLAP or MIDI), the LXR's Main and Aux stereo
// outputs, every parameter (named "Module/Param", with the module set), remote-controls
// pages in the handheld app's grouping, presets (the starter set, in the plugin itself),
// the license, state, and optionally the sequencer's notes out. No GUI: a host that has no
// screen of its own for it uses the pages.
// clap-wrapper turns the same code into a VST3 (see native/CMakeLists.txt).
#include <clap/clap.h>
#include <clap/ext/draft/embedded-hardware.h>  // native/third_party/clap-draft
#include <clap/ext/draft/license.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "LxrInstrument.hpp"
#include "Pages.hpp"
#include "Starter.hpp"

#ifndef LXR_VERSION
#define LXR_VERSION "0.2.1"
#endif

namespace {

const char* const kFeatures[] = {CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_DRUM_MACHINE,
                                 CLAP_PLUGIN_FEATURE_SYNTHESIZER, CLAP_PLUGIN_FEATURE_STEREO, nullptr};

const clap_plugin_descriptor_t kDescriptor = {
	CLAP_VERSION_INIT,
	"io.github.peterswimm.lxr",
	"LXR",
	"Fux Capacity",
	"https://fuxcapacity.com/lxr/",
	"https://fuxcapacity.com/lxr/",
	"https://github.com/peterswimm/lxr-desktop-app",
	LXR_VERSION,
	"The LXR V2 drum machine's sound engine and sequencer, ported from its firmware",
	kFeatures,
};

// One remote-controls page: a section (a voice, the sequencer, the settings), a name, and
// up to eight parameters, in the order of the handheld app's knobs.
struct RemotePage {
	std::string section, name;
	clap_id ids[CLAP_REMOTE_CONTROLS_COUNT];
};

struct Plugin {
	clap_plugin_t plugin;
	const clap_host_t* host;
	const clap_host_params_t* hostParams = nullptr;
	const clap_host_preset_load_t* hostPresetLoad = nullptr;
	const clap_host_embedded_hardware_t* hostEh = nullptr;  // null: an ordinary host
	std::vector<RemotePage> pages;
	std::unique_ptr<lxr::LxrInstrument> lxr;
	std::mutex lock;  // the instrument's state, between audio and state calls
	bool active = false;
	bool processing = false;
};

Plugin* self(const clap_plugin_t* p) { return static_cast<Plugin*>(p->plugin_data); }

// ---------------------------------------------------------------- events
void sendChanges(Plugin* pl, const clap_output_events_t* out, uint32_t time) {
	if (!out) {
		pl->lxr->takeChanges();
		return;
	}
	for (auto& c : pl->lxr->takeChanges()) {
		clap_event_param_value_t ev = {};
		ev.header.size = sizeof ev;
		ev.header.time = time;
		ev.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
		ev.header.type = CLAP_EVENT_PARAM_VALUE;
		ev.param_id = c.first;
		ev.cookie = nullptr;
		ev.note_id = -1;
		ev.port_index = -1;
		ev.channel = -1;
		ev.key = -1;
		ev.value = c.second;
		out->try_push(out, &ev.header);
	}
}

void handleEvent(Plugin* pl, const clap_event_header_t* h) {
	if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
	switch (h->type) {
	case CLAP_EVENT_NOTE_ON: {
		auto* e = reinterpret_cast<const clap_event_note_t*>(h);
		int vel = static_cast<int>(e->velocity * 127.0 + 0.5);
		pl->lxr->note(e->channel < 0 ? 0 : e->channel, e->key, vel < 1 ? 1 : vel);
		break;
	}
	case CLAP_EVENT_MIDI: {
		auto* e = reinterpret_cast<const clap_event_midi_t*>(h);
		if ((e->data[0] & 0xf0) == 0x90) pl->lxr->note(e->data[0] & 0x0f, e->data[1], e->data[2]);
		break;
	}
	case CLAP_EVENT_PARAM_VALUE: {
		auto* e = reinterpret_cast<const clap_event_param_value_t*>(h);
		pl->lxr->setParam(e->param_id, e->value);
		break;
	}
	default:
		break;
	}
}

// ---------------------------------------------------------------- remote controls
// The pages are the handheld app's SOUND screen (sndstation/src/Pages.cpp), voice by voice,
// then the FX bus with a page for each FX type, then the sequencer's and the settings'
// parameters, which are not for performing.
RemotePage makePage(const char* section, const std::string& name, const std::vector<clap_id>& ids) {
	RemotePage pg;
	pg.section = section;
	pg.name = name;
	for (uint32_t i = 0; i < CLAP_REMOTE_CONTROLS_COUNT; i++) pg.ids[i] = i < ids.size() ? ids[i] : CLAP_INVALID_ID;
	return pg;
}

std::vector<clap_id> idsOf(const lxrapp::Page& page) {
	std::vector<clap_id> ids;
	for (const lxrapp::Knob& k : page.knobs) ids.push_back(k.id);
	return ids;
}

std::vector<RemotePage> buildPages(const lxr::LxrInstrument& in) {
	using namespace lxr;
	lxrapp::Pages pages;
	pages.resolve(in);
	std::vector<RemotePage> out;
	for (const lxrapp::Voice& v : pages.voices()) {
		if (v.track >= 0) {
			for (const lxrapp::Page& pg : v.pages) out.push_back(makePage(v.name, pg.title, idsOf(pg)));
			continue;
		}
		// the FX bus: the page of each FX type, then the kit-wide sample rate
		static const char* const kFxPages[] = {"FX", "Drive", "RingMod", "Comp", "Delay"};
		const std::vector<lxrapp::Page>& fx = pages.fxPages();
		for (size_t t = 0; t < fx.size(); t++) out.push_back(makePage(v.name, kFxPages[t], idsOf(fx[t])));
		out.push_back(makePage(v.name, v.pages[1].title, idsOf(v.pages[1])));
	}
	out.push_back(makePage("Sequencer", "Transport", {kIdBpm, kIdPlay, kIdPattern, kIdShuffle, kIdRecord}));
	std::vector<clap_id> mutes;
	for (int t = 0; t < 7; t++) mutes.push_back(kIdMute0 + t);
	out.push_back(makePage("Sequencer", "Mutes", mutes));
	out.push_back(makePage("Sequencer", "Step",
	                       {kIdEditTrack, kIdEditStep, kIdStepOn, kIdStepVelocity, kIdStepProbability, kIdStepNote,
	                        kIdStepFlam, kIdStepShift}));
	out.push_back(makePage("Sequencer", "Locks",
	                       {kIdLock1Dest, kIdLock1Value, kIdLock2Dest, kIdLock2Value, kIdTrackLength,
	                        kIdEuclidLength, kIdEuclidSteps, kIdEuclidRotation}));
	out.push_back(makePage("Settings", "Settings", {kIdSeqMode, kIdNoteMap, kIdOutputs, kIdMidiOut}));
	return out;
}

uint32_t remoteCount(const clap_plugin_t* p) { return static_cast<uint32_t>(self(p)->pages.size()); }

bool remoteGet(const clap_plugin_t* p, uint32_t index, clap_remote_controls_page_t* page) {
	const auto& pages = self(p)->pages;
	if (index >= pages.size()) return false;
	const RemotePage& pg = pages[index];
	memset(page, 0, sizeof *page);
	snprintf(page->section_name, sizeof page->section_name, "%s", pg.section.c_str());
	page->page_id = index + 1;
	snprintf(page->page_name, sizeof page->page_name, "%s", pg.name.c_str());
	for (uint32_t i = 0; i < CLAP_REMOTE_CONTROLS_COUNT; i++) page->param_ids[i] = pg.ids[i];
	page->is_for_preset = false;
	return true;
}

const clap_plugin_remote_controls_t kRemote = {remoteCount, remoteGet};

// ---------------------------------------------------------------- presets
// What the port has to offer is its starter set: the init kit, with the sixteen patterns of
// our own (sndstation/src/Starter.cpp), all of them or each style's four. The firmware's
// kits are files on its SD card, and none ships with the port, so there are no sounds to
// list beyond the init kit itself. A preset is a whole state, so loading one puts the init
// kit back; the host's settings (clock, note input, outputs, MIDI out) stay as they were.
// They are in the plugin (location kind PLUGIN), each named by a load key.
struct PresetInfo {
	std::string key, name, description;
	const lxrapp::StarterProject* project;  // null: the init kit alone
};

std::string titleCase(const std::string& s) {
	std::string r = s;
	bool start = true;
	for (char& c : r) {
		c = static_cast<char>(start ? toupper(static_cast<unsigned char>(c)) : tolower(static_cast<unsigned char>(c)));
		start = c == ' ';
	}
	return r;
}

const std::vector<PresetInfo>& presetList() {
	static const std::vector<PresetInfo> list = [] {
		std::vector<PresetInfo> l;
		l.push_back({"init", "Init Kit", "The init kit and empty patterns, as the plugin starts", nullptr});
		for (const lxrapp::StarterProject& sp : lxrapp::starterProjects()) {
			std::string key = sp.name;
			for (char& c : key) c = c == ' ' ? '-' : static_cast<char>(tolower(static_cast<unsigned char>(c)));
			std::string d = sp.count == lxrapp::kStarterPatterns
			                    ? "All sixteen starter patterns (house 1-4, techno 5-8, breakbeat 9-12, electro 13-16)"
			                    : "Four " + titleCase(sp.name) + " patterns, 1-4";
			l.push_back({key, titleCase(sp.name), d + " on the init kit, " + std::to_string(static_cast<int>(sp.bpm)) +
			                                          " BPM",
			             &sp});
		}
		return l;
	}();
	return list;
}

// the state of a preset: built on an instrument of its own, so the audio goes on while it
// is made; the host's settings are the live ones
std::string presetState(const lxr::LxrInstrument& live, const PresetInfo& pi) {
	auto in = std::make_unique<lxr::LxrInstrument>();
	if (pi.project) {
		for (int k = 0; k < pi.project->count; k++) lxrapp::writeStarterPattern(*in, pi.project->first + k, k);
		in->setParam(lxr::kIdBpm, pi.project->bpm);
	}
	for (uint32_t id : {lxr::kIdSeqMode, lxr::kIdPlay, lxr::kIdNoteMap, lxr::kIdOutputs, lxr::kIdMidiOut})
		in->setParam(id, live.value(id));
	in->dropChanges();
	return in->saveState();
}

bool presetFromLocation(const clap_plugin_t* p, uint32_t kind, const char* location, const char* loadKey) {
	Plugin* pl = self(p);
	auto fail = [&](const char* msg) {
		if (pl->hostPresetLoad) pl->hostPresetLoad->on_error(pl->host, kind, location, loadKey, 0, msg);
		return false;
	};
	if (kind != CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN) return fail("lxr: its presets are in the plugin");
	if (!loadKey) return fail("lxr: a preset needs its load key");
	for (const PresetInfo& pi : presetList()) {
		if (pi.key != loadKey) continue;
		const std::string state = presetState(*pl->lxr, pi);
		bool ok;
		{
			std::lock_guard<std::mutex> g(pl->lock);
			ok = pl->lxr->loadState(state);
		}
		if (!ok) return fail("lxr: could not load the preset");
		if (pl->hostParams) pl->hostParams->rescan(pl->host, CLAP_PARAM_RESCAN_VALUES);
		if (pl->hostPresetLoad) pl->hostPresetLoad->loaded(pl->host, kind, location, loadKey);
		return true;
	}
	return fail("lxr: no preset has that load key");
}

const clap_plugin_preset_load_t kPresetLoad = {presetFromLocation};

// preset discovery: one provider, one location (the plugin), the presets above
const clap_preset_discovery_provider_descriptor_t kProviderDescriptor = {
	CLAP_VERSION_INIT, "io.github.peterswimm.lxr.presets", "LXR starter set", "Fux Capacity"};

struct Provider {
	clap_preset_discovery_provider_t provider;
	const clap_preset_discovery_indexer_t* indexer;
};

bool providerInit(const clap_preset_discovery_provider_t* p) {
	auto* pr = static_cast<Provider*>(p->provider_data);
	clap_preset_discovery_location_t loc = {CLAP_PRESET_DISCOVERY_IS_FACTORY_CONTENT, "LXR",
	                                        CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN, nullptr};
	return pr->indexer->declare_location(pr->indexer, &loc);
}

void providerDestroy(const clap_preset_discovery_provider_t* p) { delete static_cast<Provider*>(p->provider_data); }

bool providerGetMetadata(const clap_preset_discovery_provider_t*, uint32_t kind, const char* location,
                         const clap_preset_discovery_metadata_receiver_t* rx) {
	if (kind != CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN || location != nullptr) return false;
	const clap_universal_plugin_id_t id = {"clap", kDescriptor.id};
	for (const PresetInfo& pi : presetList()) {
		if (!rx->begin_preset(rx, pi.name.c_str(), pi.key.c_str())) return true;  // heard enough
		rx->add_plugin_id(rx, &id);
		rx->set_flags(rx, CLAP_PRESET_DISCOVERY_IS_FACTORY_CONTENT);
		rx->add_creator(rx, "Fux Capacity");
		rx->set_description(rx, pi.description.c_str());
		rx->add_feature(rx, CLAP_PLUGIN_FEATURE_DRUM_MACHINE);
		if (pi.project && pi.project->count != lxrapp::kStarterPatterns) {
			std::string style = pi.key;
			rx->add_feature(rx, style.c_str());
		}
	}
	return true;
}

const void* providerGetExtension(const clap_preset_discovery_provider_t*, const char*) { return nullptr; }

uint32_t presetFactoryCount(const clap_preset_discovery_factory_t*) { return 1; }

const clap_preset_discovery_provider_descriptor_t* presetFactoryDescriptor(const clap_preset_discovery_factory_t*,
                                                                           uint32_t index) {
	return index == 0 ? &kProviderDescriptor : nullptr;
}

const clap_preset_discovery_provider_t* presetFactoryCreate(const clap_preset_discovery_factory_t*,
                                                            const clap_preset_discovery_indexer_t* indexer,
                                                            const char* id) {
	if (!indexer || !id || strcmp(id, kProviderDescriptor.id)) return nullptr;
	auto* pr = new Provider();
	pr->indexer = indexer;
	pr->provider = {&kProviderDescriptor, pr, providerInit, providerDestroy, providerGetMetadata, providerGetExtension};
	return &pr->provider;
}

const clap_preset_discovery_factory_t kPresetFactory = {presetFactoryCount, presetFactoryDescriptor,
                                                        presetFactoryCreate};

// ---------------------------------------------------------------- license
// The plugin is free software: GPL-3.0, as the repository is.
bool licenseGet(const clap_plugin_t*, clap_license_info_t* info) {
	info->kind = CLAP_LICENSE_OPEN_SOURCE;
	snprintf(info->name, sizeof info->name, "GPL-3.0-only");
	snprintf(info->url, sizeof info->url, "https://www.gnu.org/licenses/gpl-3.0.html");
	return true;
}

bool licenseInstall(const clap_plugin_t*, const char*, const void*, uint32_t) { return false; }
bool licenseChallenge(const clap_plugin_t*, char*, uint32_t) { return false; }
bool licenseOnline(const clap_plugin_t*, const char*, char*, uint32_t, void*, uint32_t*) { return false; }

const clap_plugin_license_t kLicense = {licenseGet, licenseInstall, licenseChallenge, licenseOnline};

// ---------------------------------------------------------------- embedded hardware
// Asked of a host that has hardware, as a handheld's launcher does; an ordinary host
// answers null and gets nothing. LXR knows it is on a unit and says which, in the host's
// log, and wants nothing of the unit's controls or screen: it does not opt in to the
// extension's events (no event space is asked for, so none is sent), claims no display
// and sends no outputs. Its sound is for the host to play, and the pages for it to show.
void logUnit(Plugin* pl) {
	const clap_host_log_t* log = static_cast<const clap_host_log_t*>(pl->host->get_extension(pl->host, CLAP_EXT_LOG));
	if (!log || !pl->hostEh) return;
	for (uint32_t i = 0, n = pl->hostEh->count_devices(pl->host); i < n; i++) {
		clap_embedded_hardware_device_info_t d = {};
		if (!pl->hostEh->get_device(pl->host, i, &d) || !(d.flags & CLAP_EMBEDDED_HARDWARE_DEVICE_HOST)) continue;
		char msg[3 * CLAP_NAME_SIZE];
		snprintf(msg, sizeof msg, "lxr: on %s %s (%s)", d.vendor, d.product, d.chip);
		log->log(pl->host, CLAP_LOG_INFO, msg);
		return;
	}
}

uint32_t ehInputRouting(const clap_plugin_t*, clap_id, uint16_t) { return 0; }
uint32_t ehOutputRouting(const clap_plugin_t*, clap_id, uint16_t) { return 0; }
void ehMainThread(const clap_plugin_t*, const clap_input_events_t*, const clap_output_events_t*) {}
void ehHardwareChanged(const clap_plugin_t*) {}
bool ehPreferredApi(const clap_plugin_t*, clap_id, const char**) { return false; }
bool ehDisplayOpen(const clap_plugin_t*, clap_id, const clap_embedded_hardware_display_config_t*) { return false; }
void ehDisplayVisible(const clap_plugin_t*, clap_id, bool) {}
uint32_t ehDisplayRender(const clap_plugin_t*, clap_id, const clap_embedded_hardware_frame_t*) {
	return CLAP_EMBEDDED_HARDWARE_RENDER_FAILED;
}
void ehDisplayClose(const clap_plugin_t*, clap_id) {}
void ehSuspend(const clap_plugin_t*) {}
void ehResume(const clap_plugin_t*) {}

const clap_plugin_embedded_hardware_t kEmbeddedHardware = {
	ehInputRouting, ehOutputRouting, ehMainThread, ehHardwareChanged, ehPreferredApi, ehDisplayOpen,
	ehDisplayVisible, ehDisplayRender, ehDisplayClose, ehSuspend, ehResume};

// ---------------------------------------------------------------- plugin
bool init(const clap_plugin_t* p) {
	Plugin* pl = self(p);
	pl->hostParams = static_cast<const clap_host_params_t*>(pl->host->get_extension(pl->host, CLAP_EXT_PARAMS));
	pl->hostPresetLoad =
		static_cast<const clap_host_preset_load_t*>(pl->host->get_extension(pl->host, CLAP_EXT_PRESET_LOAD));
	pl->hostEh = static_cast<const clap_host_embedded_hardware_t*>(
		pl->host->get_extension(pl->host, CLAP_EXT_EMBEDDED_HARDWARE));
	pl->pages = buildPages(*pl->lxr);
	logUnit(pl);
	return true;
}

void destroy(const clap_plugin_t* p) { delete self(p); }

bool activate(const clap_plugin_t* p, double sr, uint32_t, uint32_t) {
	Plugin* pl = self(p);
	std::lock_guard<std::mutex> g(pl->lock);
	pl->lxr->setSampleRate(sr);
	pl->active = true;
	return true;
}

void deactivate(const clap_plugin_t* p) { self(p)->active = false; }

bool startProcessing(const clap_plugin_t* p) {
	self(p)->processing = true;
	return true;
}

void stopProcessing(const clap_plugin_t* p) { self(p)->processing = false; }

void reset(const clap_plugin_t* p) {
	Plugin* pl = self(p);
	std::lock_guard<std::mutex> g(pl->lock);
	pl->lxr->reset();
}

clap_process_status process(const clap_plugin_t* p, const clap_process_t* pr) {
	Plugin* pl = self(p);
	const uint32_t frames = pr->frames_count;
	float* out[4] = {nullptr, nullptr, nullptr, nullptr};
	if (pr->audio_outputs_count > 0 && pr->audio_outputs[0].channel_count >= 2) {
		out[0] = pr->audio_outputs[0].data32[0];
		out[1] = pr->audio_outputs[0].data32[1];
	}
	if (pr->audio_outputs_count > 1 && pr->audio_outputs[1].channel_count >= 2) {
		out[2] = pr->audio_outputs[1].data32[0];
		out[3] = pr->audio_outputs[1].data32[1];
	}
	std::unique_lock<std::mutex> g(pl->lock, std::try_to_lock);
	if (!g.owns_lock() || !out[0]) {
		for (int c = 0; c < 4; c++)
			if (out[c]) memset(out[c], 0, frames * sizeof(float));
		return CLAP_PROCESS_CONTINUE;
	}

	lxr::Transport t;
	if (pr->transport) {
		const clap_event_transport_t* tr = pr->transport;
		t.valid = (tr->flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE) && (tr->flags & CLAP_TRANSPORT_HAS_TEMPO);
		t.playing = (tr->flags & CLAP_TRANSPORT_IS_PLAYING) != 0;
		t.tempo = tr->tempo;
		t.beats = static_cast<double>(tr->song_pos_beats) / CLAP_BEATTIME_FACTOR;
	}
	pl->lxr->setTransport(t);

	const clap_input_events_t* in = pr->in_events;
	const uint32_t n = in ? in->size(in) : 0;
	uint32_t ev = 0, pos = 0;
	while (pos < frames) {
		while (ev < n) {
			const clap_event_header_t* h = in->get(in, ev);
			if (h->time > pos) break;
			handleEvent(pl, h);
			ev++;
		}
		uint32_t end = frames;
		if (ev < n) {
			const clap_event_header_t* h = in->get(in, ev);
			if (h->time < end) end = h->time;
		}
		if (end <= pos) end = pos + 1;
		pl->lxr->render(out[0] + pos, out[1] + pos, out[2] ? out[2] + pos : nullptr, out[3] ? out[3] + pos : nullptr,
		                end - pos);
		if (pr->out_events) {
			for (const lxr::MidiEvent& m : pl->lxr->midiOut()) {
				clap_event_midi_t me = {};
				me.header.size = sizeof me;
				me.header.time = pos + m.frame;
				me.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
				me.header.type = CLAP_EVENT_MIDI;
				me.port_index = 0;
				me.data[0] = m.data[0];
				me.data[1] = m.size > 1 ? m.data[1] : 0;
				me.data[2] = m.size > 2 ? m.data[2] : 0;
				pr->out_events->try_push(pr->out_events, &me.header);
			}
		}
		sendChanges(pl, pr->out_events, end - 1);
		pos = end;
	}
	while (ev < n) handleEvent(pl, in->get(in, ev++));
	sendChanges(pl, pr->out_events, frames ? frames - 1 : 0);
	return CLAP_PROCESS_CONTINUE;
}

// ---------------------------------------------------------------- audio and note ports
uint32_t audioPortsCount(const clap_plugin_t*, bool isInput) { return isInput ? 0 : 2; }

bool audioPortsGet(const clap_plugin_t*, uint32_t index, bool isInput, clap_audio_port_info_t* info) {
	if (isInput || index > 1) return false;
	info->id = index;
	snprintf(info->name, sizeof info->name, "%s", index == 0 ? "Main" : "Aux");
	info->flags = index == 0 ? CLAP_AUDIO_PORT_IS_MAIN : 0;
	info->channel_count = 2;
	info->port_type = CLAP_PORT_STEREO;
	info->in_place_pair = CLAP_INVALID_ID;
	return true;
}

const clap_plugin_audio_ports_t kAudioPorts = {audioPortsCount, audioPortsGet};

uint32_t notePortsCount(const clap_plugin_t*, bool) { return 1; }

bool notePortsGet(const clap_plugin_t*, uint32_t index, bool isInput, clap_note_port_info_t* info) {
	if (index != 0) return false;
	info->id = 0;
	info->supported_dialects = isInput ? (CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI) : CLAP_NOTE_DIALECT_MIDI;
	info->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;
	snprintf(info->name, sizeof info->name, "%s", isInput ? "Notes" : "Sequencer");
	return true;
}

const clap_plugin_note_ports_t kNotePorts = {notePortsCount, notePortsGet};

// ---------------------------------------------------------------- parameters
// "Module/Param", so a host that ignores the module still reads the group: the module path
// and the display name, less the module's own name where the display starts with it
// ("Drum1 Wave" in Drum1 is Drum1/Wave).
std::string paramName(const lxr::ParamDef& d) {
	const std::string last = d.module.substr(d.module.rfind('/') == std::string::npos ? 0 : d.module.rfind('/') + 1);
	std::string shown = d.display;
	if (shown.size() > last.size() + 1 && shown.compare(0, last.size(), last) == 0 && shown[last.size()] == ' ')
		shown.erase(0, last.size() + 1);
	return d.module + "/" + shown;
}

uint32_t paramsCount(const clap_plugin_t* p) { return static_cast<uint32_t>(self(p)->lxr->params().size()); }

bool paramsGetInfo(const clap_plugin_t* p, uint32_t index, clap_param_info_t* info) {
	const auto& defs = self(p)->lxr->params();
	if (index >= defs.size()) return false;
	const lxr::ParamDef& d = defs[index];
	memset(info, 0, sizeof *info);
	info->id = d.id;
	info->flags = CLAP_PARAM_IS_STEPPED;
	if (d.automatable) info->flags |= CLAP_PARAM_IS_AUTOMATABLE;
	if (!d.enumTexts.empty()) info->flags |= CLAP_PARAM_IS_ENUM;
	info->cookie = nullptr;
	snprintf(info->name, sizeof info->name, "%s", paramName(d).c_str());
	snprintf(info->module, sizeof info->module, "%s", d.module.c_str());
	info->min_value = d.min;
	info->max_value = d.max;
	info->default_value = d.def;
	return true;
}

bool paramsGetValue(const clap_plugin_t* p, clap_id id, double* value) {
	Plugin* pl = self(p);
	if (pl->lxr->indexOf(id) < 0) return false;
	*value = pl->lxr->value(id);
	return true;
}

bool paramsValueToText(const clap_plugin_t* p, clap_id id, double value, char* out, uint32_t size) {
	Plugin* pl = self(p);
	if (pl->lxr->indexOf(id) < 0 || size == 0) return false;
	snprintf(out, size, "%s", pl->lxr->valueText(id, value).c_str());
	return true;
}

bool paramsTextToValue(const clap_plugin_t* p, clap_id id, const char* text, double* value) {
	return self(p)->lxr->textValue(id, text, *value);
}

void paramsFlush(const clap_plugin_t* p, const clap_input_events_t* in, const clap_output_events_t* out) {
	Plugin* pl = self(p);
	std::lock_guard<std::mutex> g(pl->lock);
	const uint32_t n = in ? in->size(in) : 0;
	for (uint32_t i = 0; i < n; i++) handleEvent(pl, in->get(in, i));
	sendChanges(pl, out, 0);
}

const clap_plugin_params_t kParams = {paramsCount, paramsGetInfo, paramsGetValue, paramsValueToText,
                                      paramsTextToValue, paramsFlush};

// ---------------------------------------------------------------- state
bool stateSave(const clap_plugin_t* p, const clap_ostream_t* stream) {
	Plugin* pl = self(p);
	std::string s;
	{
		std::lock_guard<std::mutex> g(pl->lock);
		s = pl->lxr->saveState();
	}
	const char* data = s.data();
	size_t left = s.size();
	while (left > 0) {
		int64_t w = stream->write(stream, data, left);
		if (w <= 0) return false;
		data += w;
		left -= static_cast<size_t>(w);
	}
	return true;
}

bool stateLoad(const clap_plugin_t* p, const clap_istream_t* stream) {
	Plugin* pl = self(p);
	std::string s;
	char buf[4096];
	for (;;) {
		int64_t r = stream->read(stream, buf, sizeof buf);
		if (r < 0) return false;
		if (r == 0) break;
		s.append(buf, static_cast<size_t>(r));
	}
	bool ok;
	{
		std::lock_guard<std::mutex> g(pl->lock);
		ok = pl->lxr->loadState(s);
	}
	if (ok && pl->hostParams) pl->hostParams->rescan(pl->host, CLAP_PARAM_RESCAN_VALUES);
	return ok;
}

const clap_plugin_state_t kState = {stateSave, stateLoad};

const void* getExtension(const clap_plugin_t* p, const char* id) {
	if (!strcmp(id, CLAP_EXT_REMOTE_CONTROLS)) return &kRemote;
	if (!strcmp(id, CLAP_EXT_PRESET_LOAD) || !strcmp(id, CLAP_EXT_PRESET_LOAD_COMPAT)) return &kPresetLoad;
	if (!strcmp(id, CLAP_EXT_LICENSE)) return &kLicense;
	if (!strcmp(id, CLAP_EXT_EMBEDDED_HARDWARE)) return self(p)->hostEh ? &kEmbeddedHardware : nullptr;
	if (!strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &kAudioPorts;
	if (!strcmp(id, CLAP_EXT_NOTE_PORTS)) return &kNotePorts;
	if (!strcmp(id, CLAP_EXT_PARAMS)) return &kParams;
	if (!strcmp(id, CLAP_EXT_STATE)) return &kState;
	return nullptr;
}

void onMainThread(const clap_plugin_t*) {}

const clap_plugin_t* create(const clap_host_t* host) {
	auto* pl = new Plugin();
	pl->host = host;
	pl->lxr.reset(new lxr::LxrInstrument());
	pl->plugin.desc = &kDescriptor;
	pl->plugin.plugin_data = pl;
	pl->plugin.init = init;
	pl->plugin.destroy = destroy;
	pl->plugin.activate = activate;
	pl->plugin.deactivate = deactivate;
	pl->plugin.start_processing = startProcessing;
	pl->plugin.stop_processing = stopProcessing;
	pl->plugin.reset = reset;
	pl->plugin.process = process;
	pl->plugin.get_extension = getExtension;
	pl->plugin.on_main_thread = onMainThread;
	return &pl->plugin;
}

// ---------------------------------------------------------------- factory
uint32_t factoryCount(const clap_plugin_factory_t*) { return 1; }

const clap_plugin_descriptor_t* factoryDescriptor(const clap_plugin_factory_t*, uint32_t index) {
	return index == 0 ? &kDescriptor : nullptr;
}

const clap_plugin_t* factoryCreate(const clap_plugin_factory_t*, const clap_host_t* host, const char* id) {
	if (!clap_version_is_compatible(host->clap_version) || strcmp(id, kDescriptor.id)) return nullptr;
	return create(host);
}

const clap_plugin_factory_t kFactory = {factoryCount, factoryDescriptor, factoryCreate};

} // namespace

// the three functions the CLAP entry points to (see lxr_clap_entry.cpp)
bool lxr_clap_init(const char*) { return true; }
void lxr_clap_deinit() {}
const void* lxr_clap_get_factory(const char* id) {
	if (!strcmp(id, CLAP_PLUGIN_FACTORY_ID)) return &kFactory;
	if (!strcmp(id, CLAP_PRESET_DISCOVERY_FACTORY_ID) || !strcmp(id, CLAP_PRESET_DISCOVERY_FACTORY_ID_COMPAT))
		return &kPresetFactory;
	return nullptr;
}
