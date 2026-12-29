// Microz.cpp - Microz: a monophonic analogue guitar / bass synthesizer pedal for standalone MPCs:
// ten sliders, four voices and a swept resonant filter.
//
// SPDX-License-Identifier: MIT
//
// The sound is in src/microz_engine.h (the signal flow is drawn at its top), the parameter list in
// src/microz_params.h. This file names the controls, formats their values, hands the transport to the engine and holds
// the programs. The plugin never calls the host from process() and never writes its own parameters.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "microz_engine.h"
#include "microz_params.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace mcr;

class Microz : public mpc::Plugin
{
public:
    Microz() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        auto slider = [&](const char* id, const char* name, float def) { addParam(floatParam(id, name, 0.0f, 10.0f, def, "", 1)); };
        auto pick = [&](const char* id, const char* name, std::vector<std::string> c, int def) { addParam(choiceParam(id, name, std::move(c), def)); };
        addParam(floatParam("level", "Level", -24.0f, 12.0f, 0.0f, "", 1));      // harmless output volume
        // the face, left to right
        slider("trigger", "Trigger", 6.0f);          // input level at which the filter sweep fires
        slider("sub", "Sub Octave", 7.0f);           // voice: one octave down
        slider("guitar", "Guitar", 3.0f);            // voice: the input itself, through the filter
        slider("octave", "Octave", 0.0f);            // voice: one octave up
        slider("square", "Square Wave", 5.5f);       // voice: hard-clipped, follows the picking
        slider("attack", "Attack Delay", 0.0f);      // fade-in of the voices on every new note
        slider("reso", "Resonance", 6.0f);           // filter sharpness
        slider("start", "Start Freq", 8.0f);         // where the sweep begins
        slider("stop", "Stop Freq", 3.0f);           // where it ends and rests
        slider("rate", "Rate", 5.0f);                // sweep speed: up = faster
        addParam(boolParam("engage", "Engage", true));                             // the footswitch
        // ours
        pick("voicing", "Voicing", { "Guitar", "Bass" }, 0);                       // which of the two pedals
        addParam(floatParam("gain", "Gain", -12.0f, 24.0f, 0.0f, "", 1));          // the trimmer inside the box
        pick("tracking", "Tracking", { "Raw", "Clean" }, 1);
        pick("retrig", "Retrig", { "Off", "1/4", "1/8", "1/8T", "1/16" }, 0);      // fire in time with the MPC
        slider("dry", "Dry", 0.0f);
        addParam(floatParam("width", "Width", 0.0f, 100.0f, 0.0f, "", 0));
        pick("curve", "Curve", { "RC", "Linear" }, 0);                             // shape of the sweep
        // BENT: circuit bends; every one is inert while Bend is Off
        slider("b_starve", "Starve", 0.0f);
        slider("b_divide", "Divide", 0.0f);
        slider("b_leak", "Leak", 0.0f);
        slider("b_finger", "Finger", 0.0f);
        slider("b_bleed", "Bleed", 0.0f);
        slider("b_cold", "Cold", 0.0f);
        pick("b_diode", "Diodes", { "Si", "Ge", "LED" }, 0);
        addParam(boolParam("b_bend", "Bend", false));
        if (numParams() != kNumParams) mpc::log("Microz: parameter count mismatch");
        addPrograms();
        engine_.prepare(48000.0);
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override { fs_ = sampleRate; engine_.prepare(sampleRate); }
    void reset() override { engine_.reset(); }

    void process(mpc::ProcessContext& ctx) override
    {
        Settings s;
        s.levelDb = get(kLevel);
        s.trigger = get(kTrigger); s.sub = get(kSub); s.guitar = get(kGuitar); s.octave = get(kOctave); s.square = get(kSquare);
        s.attack = get(kAttack); s.reso = get(kReso); s.start = get(kStart); s.stop = get(kStop); s.rate = get(kRate);
        s.engage = getBool(kEngage);
        s.voicing = getInt(kVoicing); s.gainDb = get(kGain); s.tracking = getInt(kTracking); s.retrig = getInt(kRetrig);
        s.dry = get(kDry); s.width = get(kWidth); s.curve = getInt(kCurve);
        s.bend = getBool(kBend);
        s.starve = get(kBStarve); s.divide = get(kBDivide); s.leak = get(kBLeak); s.finger = get(kBFinger);
        s.bleed = get(kBBleed); s.cold = get(kBCold); s.diode = getInt(kBDiode);
        engine_.set(s);

        const mpc::Transport& tr = ctx.transport;
        Clock c;
        c.tempoValid = tr.valid && tr.tempoValid; c.playing = tr.valid && tr.playing; c.ppqValid = tr.valid && tr.ppqValid;
        c.bpm = tr.bpm; c.ppq = tr.ppqPos;
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        engine_.process(inL, inR, outL, outR, ctx.numFrames, c);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char buf[32];
        switch (index)
        {
            case kLevel: case kGain: std::snprintf(buf, sizeof buf, "%+.1f dB", (double)v); break;
            case kStart: case kStop:
            {
                const double hz = startStopHz(v, getInt(kVoicing));
                if (hz >= 1000.0) std::snprintf(buf, sizeof buf, "%.2f kHz", hz / 1000.0);
                else std::snprintf(buf, sizeof buf, "%.0f Hz", hz);
                break;
            }
            case kRate:
            {
                const double s = sweepSeconds(v);
                if (s >= 1.0) std::snprintf(buf, sizeof buf, "%.2f s", s);
                else std::snprintf(buf, sizeof buf, "%.0f ms", s * 1000.0);
                break;
            }
            case kAttack:
            {
                const double s = attackSeconds(v);
                if (s <= 0.0) std::snprintf(buf, sizeof buf, "Off");
                else if (s >= 1.0) std::snprintf(buf, sizeof buf, "%.2f s", s);
                else std::snprintf(buf, sizeof buf, "%.0f ms", s * 1000.0);
                break;
            }
            case kWidth: std::snprintf(buf, sizeof buf, "%.0f %%", (double)v); break;
            default: return false;
        }
        out = buf;
        return true;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Microz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('M', 'c', 'r', 'z');
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        return i;
    }

    void addPrograms();

    Engine engine_;
    double fs_ = 48000.0;
};

#include "microz_programs.h"

GC_PLUGIN_ENTRY(Microz)
