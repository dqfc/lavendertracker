#include "starter_sounds.h"
#include "sample_ops.h"

#include "../io/recorded_sounds.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <random>

namespace {

constexpr int kRate = 44100;
constexpr double kC5 = 261.6256;               // middle C in Hz
constexpr double kTau = 2 * 3.14159265358979323846;
using Buf = std::vector<double>;

Buf buffer(double seconds) { return Buf(size_t(seconds * kRate), 0.0); }

Buf render(double seconds, const std::function<double(double)> &f)
{
    Buf b = buffer(seconds);
    for (size_t i = 0; i < b.size(); ++i) b[i] = f(double(i) / kRate);
    return b;
}

Buf noise(double seconds, unsigned seed)
{
    std::minstd_rand rng(seed);
    std::uniform_real_distribution<double> d(-1, 1);
    Buf b = buffer(seconds);
    for (double &v : b) v = d(rng);
    return b;
}

// Second-order filters (the well known "audio EQ cookbook" formulas).
enum class Filter { Low, High, Band };
Buf filtered(const Buf &in, Filter type, double hz, double q = 0.707)
{
    const double w = kTau * std::min(hz, kRate * 0.45) / kRate, cs = std::cos(w);
    const double alpha = std::sin(w) / (2 * q), a0 = 1 + alpha;
    double b0, b1, b2;
    if (type == Filter::Low) { b1 = 1 - cs; b0 = b2 = b1 / 2; }
    else if (type == Filter::High) { b1 = -(1 + cs); b0 = b2 = (1 + cs) / 2; }
    else { b0 = alpha; b1 = 0; b2 = -alpha; }
    Buf out(in.size());
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (size_t i = 0; i < in.size(); ++i) {
        const double y = (b0 * in[i] + b1 * x1 + b2 * x2 + 2 * cs * y1 - (1 - alpha) * y2) / a0;
        x2 = x1; x1 = in[i];
        y2 = y1; y1 = y;
        out[i] = y;
    }
    return out;
}

Buf shaped(Buf b, const std::function<double(double)> &envelope)
{
    for (size_t i = 0; i < b.size(); ++i) b[i] *= envelope(double(i) / kRate);
    return b;
}

Buf mixed(Buf a, const Buf &b, double levelB)
{
    a.resize(std::max(a.size(), b.size()), 0.0);
    for (size_t i = 0; i < b.size(); ++i) a[i] += b[i] * levelB;
    return a;
}

void softenEnd(Buf &b, double seconds = 0.01)
{
    const size_t n = std::min(b.size(), size_t(seconds * kRate));
    for (size_t i = 0; i < n; ++i) b[b.size() - 1 - i] *= double(i) / double(n);
}

std::function<double(double)> decay(double seconds)
{
    return [seconds](double t) { return std::exp(-t / seconds * 4.6); };
}

// ------------------------------------------------------------- packaging ---

Sample toSample(const QString &name, const Buf &b, double peak = 0.92)
{
    Sample s;
    s.name = name;
    s.data = SampleOps::fromFloats(b, peak);
    s.c5speed = kRate;
    s.loop.end = s.sustain.end = s.frames();
    return s;
}

Instrument oneShot(const QString &name, Buf b, int volume = 64)
{
    softenEnd(b);
    Instrument ins;
    ins.name = name;
    ins.samples.push_back(toSample(name, b));
    ins.samples[0].volume = volume;
    return ins;
}

// An exactly repeating sound: partial k has frequency k * base, in whole Hz, so
// a one-second (or one-cycle) loop has no seam.
Instrument looped(const QString &name, const Buf &b, double baseHz, int volume, int fadeOut)
{
    Instrument ins;
    ins.name = name;
    Sample s = toSample(name, b);
    s.c5speed = int(std::lround(kRate * kC5 / baseHz));
    s.loop = {LoopMode::Forward, 0, s.frames()};
    s.volume = volume;
    ins.samples.push_back(s);
    ins.fadeOut = fadeOut;
    return ins;
}

// One cycle of a wave built from harmonics.
Instrument singleCycle(const QString &name, int harmonics,
                       const std::function<double(int)> &level, int volume, int fadeOut = 128)
{
    constexpr int len = 168;
    Buf b(len, 0.0);
    for (int h = 1; h <= harmonics; ++h) {
        const double a = level(h);
        if (a == 0) continue;
        for (int i = 0; i < len; ++i) b[size_t(i)] += a * std::sin(kTau * h * i / len);
    }
    return looped(name, b, double(kRate) / len, volume, fadeOut);
}

// Many slightly detuned copies of a tone: thick and moving, like an ensemble.
Buf ensemble(const std::vector<int> &hz, int harmonics, const std::function<double(double, int)> &level,
             int seconds, unsigned seed)
{
    std::minstd_rand rng(seed);
    std::uniform_real_distribution<double> phase(0, kTau);
    Buf b = buffer(seconds);
    for (int f : hz)
        for (int h = 1; h <= harmonics; ++h) {
            const double a = level(double(f) * h, h);
            if (std::abs(a) < 1e-4) continue;
            // A rotating pair (c, s) gives a sine without calling sin() each time.
            const double w = kTau * f * h / kRate, p = phase(rng);
            const double cw = std::cos(w), sw = std::sin(w);
            double c = std::cos(p), s = std::sin(p);
            for (double &v : b) {
                v += a * s;
                const double next = s * cw + c * sw;
                c = c * cw - s * sw;
                s = next;
            }
        }
    return b;
}

void setEnvelope(Envelope &e, std::vector<EnvPoint> points, int sustainPoint = -1)
{
    e.enabled = true;
    e.points = std::move(points);
    if (sustainPoint >= 0) {
        e.sustain = true;
        e.susStart = e.susEnd = sustainPoint;
    }
}

// ----------------------------------------------------------------- drums ---

Buf kickWave(double top, double bottom, double drop, double length, double click)
{
    double phase = 0;
    Buf b = render(length, [&](double t) {
        const double hz = bottom + (top - bottom) * std::exp(-t / drop);
        phase += hz / kRate;
        const double body = std::sin(kTau * phase) * std::exp(-t / length * 4.6);
        return std::tanh(body * 1.8);
    });
    return mixed(b, shaped(filtered(noise(0.02, 7), Filter::High, 1500), decay(0.012)), click);
}

Buf metal(double seconds, double highpass, double ring, unsigned seed)
{
    // Six clashing square waves plus noise, like classic drum machines.
    static const double hz[6] = {205.3, 304.4, 369.6, 522.7, 540.0, 800.0};
    Buf tone = render(seconds, [](double t) {
        double v = 0;
        for (double f : hz) v += std::fmod(t * f * 2.0, 1.0) < 0.5 ? 1 : -1;
        return v / 6;
    });
    Buf b = mixed(tone, noise(seconds, seed), 0.45);
    return shaped(filtered(filtered(b, Filter::High, highpass), Filter::High, highpass), decay(ring));
}

Buf snareWave()
{
    double phase = 0;
    Buf body = render(0.22, [&](double t) {
        phase += (180 + 90 * std::exp(-t / 0.015)) / kRate;
        return std::sin(kTau * phase) * std::exp(-t / 0.045);
    });
    Buf wires = shaped(filtered(noise(0.28, 11), Filter::High, 1800), [](double t) { return std::exp(-t / 0.065); });
    return mixed(body, wires, 0.75);
}

Buf clapWave()
{
    Buf n = filtered(noise(0.35, 23), Filter::Band, 1250, 0.9);
    return shaped(n, [](double t) {
        double v = 0;
        for (double start : {0.0, 0.011, 0.022})
            if (t >= start) v = std::max(v, std::exp(-(t - start) / 0.0045));
        if (t >= 0.031) v = std::max(v, 0.85 * std::exp(-(t - 0.031) / 0.06));
        return v;
    });
}

Buf rimWave()
{
    return mixed(render(0.09, [](double t) {
        return (std::sin(kTau * 1720 * t) + 0.6 * std::sin(kTau * 480 * t)) * std::exp(-t / 0.012);
    }), shaped(noise(0.02, 5), decay(0.006)), 0.4);
}

Buf tomWave()
{
    double phase = 0;
    return render(0.5, [&](double t) {
        phase += (115 + 75 * std::exp(-t / 0.05)) / kRate;
        return std::sin(kTau * phase) * std::exp(-t / 0.13);
    });
}

Instrument kick() { return oneShot("Kick", kickWave(230, 50, 0.028, 0.38, 0.35)); }
Instrument deepKick() { return oneShot("Deep kick", kickWave(150, 43, 0.045, 1.0, 0.12)); }
Instrument snare() { return oneShot("Snare", snareWave(), 56); }
Instrument clap() { return oneShot("Clap", clapWave(), 50); }
Instrument rim() { return oneShot("Rimshot", rimWave(), 46); }
Instrument tom() { return oneShot("Tom", tomWave(), 58); }
Instrument closedHat() { return oneShot("Closed hi-hat", metal(0.09, 6500, 0.075, 31), 40); }
Instrument openHat() { return oneShot("Open hi-hat", metal(0.6, 6000, 0.5, 37), 38); }
Instrument crash() { return oneShot("Crash cymbal", metal(2.4, 3800, 2.2, 41), 44); }
Instrument shaker()
{
    return oneShot("Shaker", shaped(filtered(noise(0.12, 53), Filter::Band, 6800, 1.1), [](double t) {
        return std::min(1.0, t / 0.025) * std::exp(-t / 0.035);
    }), 40);
}
Instrument cowbell()
{
    return oneShot("Cowbell", filtered(render(0.4, [](double t) {
        const double sq = (std::fmod(t * 545, 1.0) < 0.5 ? 1 : -1) + (std::fmod(t * 815, 1.0) < 0.5 ? 1 : -1);
        return sq * (0.6 * std::exp(-t / 0.02) + 0.4 * std::exp(-t / 0.1));
    }), Filter::Band, 1100, 0.8), 42);
}

Instrument drumKit()
{
    // One instrument, a different drum on each key: shows what a key map does.
    struct Part { const char *name; Buf wave; int key; int volume; };
    const std::vector<Part> parts = {
        {"Kick", kickWave(230, 50, 0.028, 0.38, 0.35), 0, 64}, {"Rimshot", rimWave(), 1, 46},
        {"Snare", snareWave(), 2, 56},                        {"Clap", clapWave(), 3, 50},
        {"Tom", tomWave(), 5, 58},                            {"Closed hi-hat", metal(0.09, 6500, 0.075, 31), 6, 40},
        {"Open hi-hat", metal(0.6, 6000, 0.5, 37), 10, 38},   {"Crash", metal(2.4, 3800, 2.2, 41), 11, 44}};
    Instrument ins;
    ins.name = "Drum kit";
    ins.nna = NewNoteAction::Continue;
    ins.dupCheck = DupCheck::Sample;
    for (const Part &p : parts) {
        Buf b = p.wave;
        softenEnd(b);
        Sample s = toSample(p.name, b);
        s.volume = p.volume;
        ins.samples.push_back(s);
    }
    // Repeat the kit in every octave; keys without a drum of their own borrow
    // the one below.
    for (int note = 0; note < kNumNotes; ++note) {
        int best = 0;
        for (int i = 0; i < int(parts.size()); ++i)
            if (parts[size_t(i)].key <= note % 12) best = i;
        ins.keymap[size_t(note)] = {kNoteMiddleC, uint8_t(best)};
    }
    return ins;
}

// ------------------------------------------------------------------ bass ---

Instrument subBass()
{
    Instrument ins = singleCycle("Sub bass", 3, [](int h) { return h == 1 ? 1.0 : h == 2 ? 0.12 : 0.05; }, 64, 160);
    setEnvelope(ins.volEnv, {{0, 0}, {1, 64}, {40, 56}}, 2);
    return ins;
}
Instrument sawBass()
{
    Instrument ins = singleCycle("Saw bass", 40, [](int h) { return 1.0 / h; }, 52, 160);
    setEnvelope(ins.pitchEnv, {{0, 30}, {6, 8}, {24, -6}}, 2);
    ins.pitchEnvIsFilter = true;
    ins.cutoff = 96;
    ins.resonance = 45;
    return ins;
}
Instrument pluckBass()
{
    Instrument ins = singleCycle("Pluck bass", 30, [](int h) { return h % 2 ? 1.0 / h : 0.35 / h; }, 60, 200);
    setEnvelope(ins.volEnv, {{0, 64}, {5, 46}, {22, 18}, {48, 0}});
    setEnvelope(ins.pitchEnv, {{0, 24}, {8, -6}, {30, -14}});
    ins.pitchEnvIsFilter = true;
    ins.cutoff = 100;
    return ins;
}

// ----------------------------------------------------------- chip & lead ---

Instrument pulse(const QString &name, double width, int volume)
{
    return singleCycle(name, 36, [width](int h) { return std::sin(h * width * kTau / 2) / h; }, volume, 200);
}
Instrument chipSquare() { return pulse("Chip square", 0.5, 40); }
Instrument chipPulse() { return pulse("Chip pulse (thin)", 0.125, 40); }
Instrument chipTriangle()
{
    return singleCycle("Chip triangle", 15, [](int h) {
        return h % 2 ? ((h / 2) % 2 ? -1.0 : 1.0) / (h * h) : 0.0;
    }, 60, 200);
}
Instrument chipNoise()
{
    Buf n = noise(0.75, 97);
    for (size_t i = 0; i < n.size(); ++i) n[i] = n[i - i % 4] > 0 ? 1 : -1;
    Instrument ins = looped("Chip noise", n, kC5, 34, 256);
    setEnvelope(ins.volEnv, {{0, 64}, {4, 24}, {10, 0}});
    return ins;
}
Instrument superLead()
{
    Instrument ins = looped("Super lead", ensemble({259, 260, 262, 264, 265}, 34,
        [](double, int h) { return 1.0 / h; }, 1, 3), 262, 44, 90);
    setEnvelope(ins.volEnv, {{0, 0}, {1, 64}, {30, 50}}, 2);
    return ins;
}
Instrument softLead()
{
    Instrument ins = singleCycle("Soft lead", 8, [](int h) {
        static const double a[9] = {0, 1, 0.42, 0.22, 0.08, 0.05, 0.02, 0.01, 0.01};
        return a[h];
    }, 54, 70);
    setEnvelope(ins.volEnv, {{0, 0}, {3, 64}, {40, 54}}, 2);
    Sample &s = ins.samples[0];
    s.vibSpeed = 14; s.vibDepth = 9; s.vibRate = 40;  // eases in after the start
    return ins;
}

// ------------------------------------------------------------------ keys ---

Instrument electricPiano()
{
    Instrument ins = oneShot("Electric piano", render(3.0, [](double t) {
        const double tine = std::sin(kTau * kC5 * 14 * t) * std::exp(-t / 0.09) * 0.55;
        const double mod = std::sin(kTau * kC5 * t) * (0.25 + 1.3 * std::exp(-t / 0.5));
        return (std::sin(kTau * kC5 * t + mod) + 0.35 * std::sin(kTau * kC5 * t + tine)) * std::exp(-t / 0.85);
    }), 56);
    ins.fadeOut = 60;
    return ins;
}
Instrument bell()
{
    Instrument ins = oneShot("Bell", render(3.2, [](double t) {
        const double mod = 2.6 * std::exp(-t / 0.9) * std::sin(kTau * kC5 * 3.5 * t);
        return std::sin(kTau * kC5 * 2 * t + mod) * std::exp(-t / 0.9) +
               0.4 * std::sin(kTau * kC5 * t) * std::exp(-t / 1.1);
    }), 42);
    ins.nna = NewNoteAction::Continue;
    ins.dupCheck = DupCheck::Note;
    return ins;
}
Instrument musicBox()
{
    Instrument ins = oneShot("Music box", render(2.2, [](double t) {
        return std::sin(kTau * kC5 * t) * std::exp(-t / 0.6) +
               0.45 * std::sin(kTau * kC5 * 4.02 * t) * std::exp(-t / 0.22) +
               0.2 * std::sin(kTau * kC5 * 9.1 * t) * std::exp(-t / 0.06);
    }), 52);
    ins.nna = NewNoteAction::Continue;
    ins.dupCheck = DupCheck::Note;
    return ins;
}
Instrument marimba()
{
    return oneShot("Marimba", render(0.9, [](double t) {
        return std::sin(kTau * kC5 * t) * std::exp(-t / 0.2) +
               0.3 * std::sin(kTau * kC5 * 3.93 * t) * std::exp(-t / 0.05) +
               0.12 * std::sin(kTau * kC5 * 9.6 * t) * std::exp(-t / 0.018);
    }), 60);
}
Instrument pluckedString()
{
    // Karplus-Strong: a burst of noise going round a short, slightly leaky
    // delay behaves very much like a plucked string.
    const int len = 168;
    Buf line = filtered(noise(double(len) / kRate + 1e-6, 3), Filter::Low, 5000);
    line.resize(size_t(len));
    Buf out = buffer(2.6);
    size_t p = 0;
    for (double &v : out) {
        const size_t next = (p + 1) % line.size();
        v = line[p];
        line[p] = 0.4985 * (line[p] + line[next]);
        p = next;
    }
    Instrument ins = oneShot("Plucked string", filtered(out, Filter::High, 60), 56);
    ins.samples[0].c5speed = int(std::lround((len + 0.5) * kC5));
    ins.fadeOut = 80;
    return ins;
}
Instrument organ()
{
    Instrument ins = singleCycle("Organ", 16, [](int h) {
        static const double a[17] = {0, 1, .8, .6, .45, 0, .3, 0, .25, 0, .05, 0, .12, 0, 0, 0, .1};
        return a[h];
    }, 44, 200);
    setEnvelope(ins.volEnv, {{0, 0}, {1, 64}, {2, 64}}, 1);
    return ins;
}

// ------------------------------------------------------------------ pads ---

Instrument warmPad()
{
    Instrument ins = looped("Warm pad", ensemble({260, 261, 262, 263, 264}, 14, [](double, int h) {
        return 1.0 / std::pow(h, 1.7);
    }, 2, 5), 262, 46, 24);
    setEnvelope(ins.volEnv, {{0, 0}, {25, 52}, {60, 64}, {120, 56}}, 3);
    ins.nna = NewNoteAction::Fade;
    return ins;
}
Instrument strings()
{
    Instrument ins = looped("Strings", ensemble({259, 261, 262, 263, 265}, 26, [](double hz, int h) {
        return 1.0 / h / (1 + std::pow(hz / 3200, 2));
    }, 2, 9), 262, 44, 36);
    setEnvelope(ins.volEnv, {{0, 6}, {10, 56}, {24, 64}, {90, 54}}, 3);
    ins.nna = NewNoteAction::Fade;
    return ins;
}
Instrument choir()
{
    Instrument ins = looped("Choir (aah)", ensemble({260, 261, 262, 263, 264}, 18, [](double hz, int h) {
        const auto hump = [hz](double centre, double width) {
            const double d = (hz - centre) / width;
            return std::exp(-d * d);
        };
        return (0.12 + hump(740, 260) + 0.6 * hump(1150, 220) + 0.28 * hump(2750, 380)) / std::pow(h, 0.55);
    }, 2, 13), 262, 46, 30);
    setEnvelope(ins.volEnv, {{0, 0}, {16, 56}, {40, 64}, {100, 56}}, 3);
    ins.nna = NewNoteAction::Fade;
    ins.samples[0].vibSpeed = 12;
    ins.samples[0].vibDepth = 5;
    ins.samples[0].vibRate = 20;
    return ins;
}

// --------------------------------------------------------------- effects ---

Instrument riser()
{
    Buf n = noise(3.0, 61), out(n.size());
    double low = 0, band = 0;
    for (size_t i = 0; i < n.size(); ++i) {
        const double t = double(i) / double(n.size());
        const double f = 2 * std::sin(kTau / 2 * (200 * std::pow(35.0, t)) / kRate);
        low += f * band;
        band += f * (n[i] - low - 0.5 * band);
        out[i] = band * t * t;
    }
    return oneShot("Riser", out, 48);
}
Instrument laser()
{
    double phase = 0;
    return oneShot("Laser zap", render(0.35, [&](double t) {
        phase += (140 + 2600 * std::exp(-t / 0.055)) / kRate;
        return (std::fmod(phase, 1.0) < 0.5 ? 1 : -1) * std::exp(-t / 0.12);
    }), 40);
}
Instrument coin()
{
    return oneShot("Coin", render(0.55, [](double t) {
        const double hz = t < 0.07 ? 987.77 : 1318.5;
        return (std::fmod(t * hz, 1.0) < 0.5 ? 1 : -1) * (t < 0.07 ? 1 : std::exp(-(t - 0.07) / 0.16));
    }), 36);
}
Instrument wind()
{
    Buf n = filtered(noise(3.0, 71), Filter::Band, 520, 1.4);
    // Fold the first second under the last so that the loop has no seam.
    const size_t fold = kRate;
    Buf b(n.begin() + long(fold), n.end());
    for (size_t i = 0; i < fold; ++i) {
        const double t = double(i) / double(fold);
        double &tail = b[b.size() - fold + i];
        tail = tail * std::sqrt(1 - t) + n[i] * std::sqrt(t);
    }
    Instrument ins = looped("Wind", b, kC5, 40, 20);
    setEnvelope(ins.volEnv, {{0, 0}, {60, 64}, {140, 40}, {220, 60}, {300, 34}, {380, 64}});
    ins.volEnv.loop = true;
    ins.volEnv.loopStart = 1;
    ins.volEnv.loopEnd = 5;
    return ins;
}

// ------------------------------------------------------------ recordings ---

Instrument acousticKit()
{
    return Recorded::kit("Acoustic drum kit",
        {{"Kick", "kick", 0, 64}, {"Side stick", "sidestick", 1, 50}, {"Snare", "snare", 2, 56}, {"Rimshot", "rimshot", 3, 56},
         {"Low tom", "lowtom", 5, 58}, {"Closed hi-hat", "closedhat", 6, 54}, {"High tom", "hightom", 7, 58},
         {"Ride bell", "ridebell", 8, 50}, {"Ride", "ride", 9, 54}, {"Open hi-hat", "openhat", 10, 50}, {"Crash", "crash", 11, 46}});
}

// Lets the old note fade while the new one starts, as in a group of players.
Instrument holding(Instrument ins)
{
    ins.nna = NewNoteAction::Fade;
    return ins;
}

// Lets notes ring on together, unless the same one is played again.
Instrument ringing(Instrument ins)
{
    ins.nna = NewNoteAction::Continue;
    ins.dupCheck = DupCheck::Note;
    return ins;
}

} // namespace

const std::vector<StarterSound> &starterSounds()
{
    static const std::vector<StarterSound> list = {
        {"kick", "Kick", "Drums", "The low thump that keeps the beat. Usually on rows 0, 4, 8 and 12.", kick},
        {"deepkick", "Deep kick", "Drums", "A long, booming kick that also works as a bass note.", deepKick},
        {"snare", "Snare", "Drums", "The sharp crack that answers the kick. Usually on rows 4 and 12.", snare},
        {"clap", "Clap", "Drums", "Hand clap. Use it instead of the snare, or on top of it.", clap},
        {"rim", "Rimshot", "Drums", "A short, dry click. Good for quiet or busy rhythms.", rim},
        {"tom", "Tom", "Drums", "A tuned drum. Play it at different pitches to make drum fills.", tom},
        {"hat", "Closed hi-hat", "Drums", "A short 'tss' that adds speed. Try it on every second row.", closedHat},
        {"openhat", "Open hi-hat", "Drums", "A longer 'tssss'. Nice halfway between two kicks.", openHat},
        {"crash", "Crash cymbal", "Drums", "A big splash. Use it once, to mark the start of a new part.", crash},
        {"shaker", "Shaker", "Drums", "A soft shuffle that fills the gaps between other drums.", shaker},
        {"cowbell", "Cowbell", "Drums", "You always need more of it.", cowbell},
        {"drumkit", "Drum kit (all in one)", "Drums", "Eight drums in a single instrument, a different one on each key.", drumKit},

        {"subbass", "Sub bass", "Bass", "A smooth, very low hum. You feel it more than you hear it.", subBass},
        {"sawbass", "Saw bass", "Bass", "A buzzy synth bass with a filter that closes on each note.", sawBass},
        {"pluckbass", "Pluck bass", "Bass", "Short and bouncy. Stops by itself, so no note offs are needed.", pluckBass},

        {"chipsquare", "Chip square", "Chiptune", "The classic hollow video game tone.", chipSquare},
        {"chippulse", "Chip pulse (thin)", "Chiptune", "A thin, nasal game tone. Good for arpeggios (effect J).", chipPulse},
        {"chiptri", "Chip triangle", "Chiptune", "A soft, round game tone. Traditionally plays the bass.", chipTriangle},
        {"chipnoise", "Chip noise", "Chiptune", "Hissy game drum. Low notes sound like a snare, high ones like a hat.", chipNoise},

        {"superlead", "Super lead", "Leads", "Five detuned saw waves. Wide and loud, for big melodies.", superLead},
        {"softlead", "Soft lead", "Leads", "A gentle, flute-like tone whose vibrato eases in on long notes.", softLead},

        {"epiano", "Electric piano", "Keys", "Warm and mellow. Good for chords.", electricPiano},
        {"bell", "Bell", "Keys", "Clear and ringing. Each note rings on under the next one.", bell},
        {"musicbox", "Music box", "Keys", "Small and sweet, for quiet melodies.", musicBox},
        {"marimba", "Marimba", "Keys", "Soft wooden bars. Good for quick patterns.", marimba},
        {"pluck", "Plucked string", "Keys", "Something between a guitar and a harp.", pluckedString},
        {"organ", "Organ", "Keys", "Holds for as long as you like. Put in a note off to stop it.", organ},

        {"pad", "Warm pad", "Pads", "Swells in slowly and fills the background. Use long notes.", warmPad},
        {"strings", "Strings", "Pads", "A string section. Lovely for chords held under a melody.", strings},
        {"choir", "Choir (aah)", "Pads", "Soft voices singing 'aah'.", choir},

        {"riser", "Riser", "Effects", "Three seconds of growing noise. Leads into a new part.", riser},
        {"laser", "Laser zap", "Effects", "Pew!", laser},
        {"coin", "Coin", "Effects", "A cheerful two-note pickup sound.", coin},
        {"wind", "Wind", "Effects", "Endless soft wind, for atmosphere.", wind},
        // --- recordings, see ../io/recorded_sounds.h ---
        {"real-kit", "Acoustic drum kit (all in one)", "Real drums", "A whole jazz drum kit. In every octave: C kick, C# side stick, D snare, D# rimshot, F low tom, F# closed hi-hat, G high tom, G# ride bell, A ride, A# open hi-hat, B crash.", acousticKit},
        {"real-kick", "Acoustic kick", "Real drums", "A real bass drum, hit with the pedal. Softer and rounder than the electronic kick.", [] { return Recorded::drum("Acoustic kick", "kick", 64); }},
        {"real-snare", "Acoustic snare", "Real drums", "A firm hit in the middle of a real snare drum. Usually on rows 4 and 12.", [] { return Recorded::drum("Acoustic snare", "snare", 56); }},
        {"real-rimshot", "Acoustic rimshot", "Real drums", "The stick hits the skin and the rim at once: the loudest, sharpest snare. Good for accents.", [] { return Recorded::drum("Acoustic rimshot", "rimshot", 56); }},
        {"real-sidestick", "Side stick", "Real drums", "The stick lies on the snare and taps the rim. A quiet, woody click for ballads and bossa nova.", [] { return Recorded::drum("Side stick", "sidestick", 50); }},
        {"real-toms", "Acoustic toms", "Real drums", "Two real toms: every C is the low one, every G the high one. For fills at the end of a pattern.", [] { return Recorded::kit("Acoustic toms", {{"Low tom", "lowtom", 0, 58}, {"High tom", "hightom", 7, 58}}); }},
        {"real-hat", "Acoustic hi-hat, closed", "Real drums", "Two real cymbals pressed together. Put it on every second row, and vary the volume to make it swing.", [] { return Recorded::drum("Acoustic hi-hat, closed", "closedhat", 54); }},
        {"real-openhat", "Acoustic hi-hat, open", "Real drums", "The same cymbals held apart, so they hiss. Follow it with a closed one in the same channel to stop it.", [] { return Recorded::drum("Acoustic hi-hat, open", "openhat", 50); }},
        {"real-ride", "Ride cymbal", "Real drums", "A large cymbal with a clear ping, used instead of the hi-hat in choruses and jazz.", [] { return Recorded::drum("Ride cymbal", "ride", 54); }},
        {"real-crash", "Acoustic crash", "Real drums", "A real crash cymbal. Marks the start of a new part of the song.", [] { return Recorded::drum("Acoustic crash", "crash", 46); }},

        {"real-claps", "Group of clapping hands", "Real percussion", "Several people clapping once, together.", [] { return Recorded::drum("Group clap", "claps", 52); }},
        {"real-tambourine", "Tambourine", "Real percussion", "A bright jingle. Often played together with the snare.", [] { return Recorded::drum("Tambourine", "tambourine", 44); }},
        {"real-shaker", "Hand shaker", "Real percussion", "A small shaker, moved once. Quiet steady rows of it make a rhythm flow.", [] { return Recorded::drum("Hand shaker", "shaker", 44); }},
        {"real-cowbell", "Acoustic cowbell", "Real percussion", "A real metal cowbell hit with a stick.", [] { return Recorded::drum("Acoustic cowbell", "cowbell", 46); }},
        {"real-bongos", "Bongos", "Real percussion", "A pair of small hand drums: every C is the low one, every G the high one.", [] { return Recorded::kit("Bongos", {{"Low bongo", "lowbongo", 0, 54}, {"High bongo", "highbongo", 7, 54}}); }},
        {"real-congas", "Congas", "Real percussion", "Tall hand drums, deeper than bongos: every C is the low one, every G the high one.", [] { return Recorded::kit("Congas", {{"Low conga", "lowconga", 0, 58}, {"High conga", "highconga", 7, 58}}); }},
        {"real-claves", "Claves", "Real percussion", "Two hardwood sticks struck together. The click that leads Cuban rhythms.", [] { return Recorded::drum("Claves", "claves", 44); }},
        {"real-woodblock", "Wood block", "Real percussion", "A dry, hollow knock. Tick-tock.", [] { return Recorded::drum("Wood block", "woodblock", 46); }},
        {"real-guiro", "Guiro", "Real percussion", "A ridged gourd scraped with a stick: rrrrip.", [] { return Recorded::drum("Guiro", "guiro", 46); }},
        {"real-triangle", "Triangle", "Real percussion", "A thin, silvery ring that carries over everything. A little is enough.", [] { return Recorded::drum("Triangle", "triangle", 36); }},
        {"real-timpani", "Timpani", "Real percussion", "Orchestral kettle drums, which play notes. Best in octaves 3 and 4.", [] { return Recorded::instrument("Timpani", "timpani", 60, 0); }, 49},
        {"real-gong", "Gong", "Real percussion", "A big gong that swells after the hit and rings for a long time.", [] { return Recorded::drum("Gong", "gong", 52); }},

        {"real-piano", "Grand piano", "Real instruments", "A concert grand piano. Suits any style, in every octave.", [] { return Recorded::instrument("Grand piano", "piano", 60, 60); }},
        {"real-harpsichord", "Harpsichord", "Real instruments", "The piano's older relative, with plucked strings. Instantly sounds like the 18th century.", [] { return Recorded::instrument("Harpsichord", "harpsichord", 46, 90); }},
        {"real-pipeorgan", "Church organ", "Real instruments", "A loud pipe organ. Holds a note for as long as you like.", [] { return holding(Recorded::instrument("Church organ", "pipeorgan", 44, 60)); }},
        {"real-vibraphone", "Vibraphone", "Real instruments", "Metal bars played with soft mallets. Mellow and jazzy.", [] { return ringing(Recorded::instrument("Vibraphone", "vibraphone", 52, 40)); }},
        {"real-glockenspiel", "Glockenspiel", "Real instruments", "Small steel bars: bright and sparkling. Double a melody with it, one octave higher.", [] { return ringing(Recorded::instrument("Glockenspiel", "glockenspiel", 40, 0)); }, 73},
        {"real-kalimba", "Kalimba", "Real instruments", "An African thumb piano, with metal tongues plucked by the thumbs. Warm and gentle.", [] { return ringing(Recorded::instrument("Kalimba", "kalimba", 58, 0)); }},
        {"real-harp", "Concert harp", "Real instruments", "Large plucked harp. Beautiful for broken chords, one note after the other.", [] { return ringing(Recorded::instrument("Concert harp", "harp", 56, 30)); }},
        {"real-strumstick", "Strumstick", "Real instruments", "A small folk guitar with three strings, plucked with the fingers. Stands in well for an acoustic guitar.", [] { return Recorded::instrument("Strumstick", "strumstick", 54, 70); }},
        {"real-doublebass", "Double bass, plucked", "Real instruments", "The bass of jazz and folk bands. Play it low, in octaves 2 and 3.", [] { return Recorded::instrument("Double bass", "doublebass", 64, 80); }, 37},
        {"real-violins", "Violins", "Real instruments", "A group of violins playing long notes. Best from octave 4 upwards.", [] { return holding(Recorded::instrument("Violins", "violins", 48, 40)); }},
        {"real-cellos", "Cellos", "Real instruments", "A group of cellos, deep and warm. Best in octaves 3 and 4, below the violins.", [] { return holding(Recorded::instrument("Cellos", "cellos", 54, 40)); }, 49},
        {"real-trumpet", "Trumpet", "Real instruments", "One trumpet, bright and proud. Good for fanfares and lead melodies.", [] { return Recorded::instrument("Trumpet", "trumpet", 56, 130); }},
        {"real-horn", "French horn", "Real instruments", "Round and noble. Long, slow notes with it sound like film music.", [] { return Recorded::instrument("French horn", "horn", 52, 90); }, 54},
        {"real-saxophone", "Tenor saxophone", "Real instruments", "Smooth and a little breathy, for melodies in octaves 3 to 5.", [] { return Recorded::instrument("Tenor saxophone", "saxophone", 48, 130); }, 54},
        {"real-flute", "Flute", "Real instruments", "Soft and airy, with a gentle natural vibrato. Plays from octave 5 upwards.", [] { return Recorded::instrument("Flute", "flute", 48, 110); }, 66},
        {"real-clarinet", "Clarinet", "Real instruments", "Smooth, woody and calm. Works in every octave from 4 to 6.", [] { return Recorded::instrument("Clarinet", "clarinet", 48, 130); }},
    };
    return list;
}

Instrument makeStarterSound(const QString &id)
{
    for (const StarterSound &s : starterSounds())
        if (s.id == id) return s.make();
    return {};
}
