#include "effects.h"

#include <algorithm>

#include <cmath>

static QString semis(int count)
{
    if (count == 0) return QStringLiteral("no change");
    return QStringLiteral("%1 semitone%2").arg(count).arg(count == 1 ? "" : "s");
}

static QString percent(double part, double whole)
{
    return QStringLiteral("%1%").arg(std::lround(part * 100 / whole));
}

static QString panWords(double pan, double full)
{
    const double p = pan / full * 2 - 1;
    if (std::abs(p) < 0.05) return QStringLiteral("the middle");
    const QString side = p < 0 ? QStringLiteral("left") : QStringLiteral("right");
    if (std::abs(p) > 0.95) return QStringLiteral("the far %1").arg(side);
    return QStringLiteral("%1 to the %2").arg(percent(std::abs(p), 1), side);
}

static QString slideText(const QString &what, bool up, int amount, int speed, int full)
{
    const int perRow = amount * std::max(0, speed - 1);
    return QStringLiteral("Slides %1 %2 by %3 on every tick: %4 per row, out of %5.")
        .arg(what, up ? "up" : "down").arg(amount).arg(perRow).arg(full);
}

// How far a pitch slide of `units` goes, in semitones (64 units each).
static QString pitchAmount(double units)
{
    const double s = units / 64;
    if (s < 0.995) return QStringLiteral("%1 of a semitone").arg(percent(s, 1));
    return QStringLiteral("%1 semitones").arg(QString::number(s, 'g', 3));
}

static std::vector<EffectInfo> build()
{
    using F = EffectField;
    const QString VOL = "Volume", PITCH = "Pitch", PAN = "Left / right", TIME = "Timing and rhythm",
                  SOUND = "Sound", FLOW = "Song flow";
    std::vector<EffectInfo> e;
    const auto add = [&e](EffectInfo i) { e.push_back(std::move(i)); };

    // ----------------------------------------------------------- volume ---
    add({"volume-same", 'D', VOL, "Slide volume (same as before)", "Carries on with the last volume slide used in this channel.",
         "Writing 00 after most effect letters means \"do the same again\". It saves typing on long slides.",
         "Put D04 on one row, then D00 on the rows below it.", 0xFF, 0x00, {},
         [](int, int) { return QString("Repeats the last volume slide used in this channel."); }});
    add({"volume-fine-down", 'D', VOL, "Nudge volume down once", "One small step down in volume at the start of the row.",
         "Unlike a slide, this happens once per row and does not depend on the song's speed.",
         "Good for very slow fades across a whole pattern.", 0xF0, 0xF0, {F{"Amount", 0, 1, 15, 1, "a hair", "a lot"}},
         [](int p, int) {
             if (p == 0xF0) return QString("Slides the volume up by 15 on every tick.");
             if (p == 0xFF) return QString("Raises the volume by 15 (out of 64), once.");
             return QString("Lowers the volume by %1 (out of 64), once.").arg(p & 15);
         }});
    add({"volume-fine-up", 'D', VOL, "Nudge volume up once", "One small step up in volume at the start of the row.",
         "Unlike a slide, this happens once per row and does not depend on the song's speed.",
         "Good for very slow fade-ins.", 0x0F, 0x0F, {F{"Amount", 4, 1, 15, 1, "a hair", "a lot"}},
         [](int p, int) {
             if ((p >> 4) == 0) return QString("Slides the volume down by 15 on every tick.");
             return QString("Raises the volume by %1 (out of 64), once.").arg(p >> 4);
         }});
    add({"volume-down", 'D', VOL, "Slide volume down (fade out)", "The note gets steadily quieter.",
         "Every tick after the first takes the given amount off the volume, so the higher the song's speed "
         "number, the further the slide goes in one row.",
         "Repeat it on several rows to fade a long note out.", 0xF0, 0x00, {F{"How fast", 0, 1, 14, 4, "slow", "fast"}},
         [](int p, int s) { return slideText("the volume", false, p & 15, s, 64); }});
    add({"volume-up", 'D', VOL, "Slide volume up (fade in)", "The note gets steadily louder.",
         "Every tick after the first adds the given amount to the volume. It never goes above 64.",
         "Start a note at volume 00 and use this to make it swell in.", 0x0F, 0x00, {F{"How fast", 4, 1, 15, 4, "slow", "fast"}},
         [](int p, int s) { return slideText("the volume", true, p >> 4, s, 64); }});
    add({"tremolo", 'R', VOL, "Tremolo (volume wobble)", "The volume wavers up and down, like a guitar amp's tremolo.",
         "The first digit is how fast it wobbles and the second how strongly. Keep it on every row where "
         "the wobble should continue.",
         "Gives long organ or guitar notes some movement.", 0x00, 0x00,
         {F{"Speed", 4, 0, 15, 6, "slow", "fast"}, F{"Strength", 0, 0, 15, 6, "gentle", "strong"}},
         [](int p, int) {
             return QString("Wobbles the volume: speed %1, strength %2 (of 15). A 0 keeps the last value.").arg(p >> 4).arg(p & 15);
         }});
    add({"tremor", 'I', VOL, "Tremor (stutter)", "Switches the note on and off very quickly.",
         "The note sounds for the first number of ticks, then is silent for the second number, over and over.",
         "Makes a machine-gun or broken-radio effect on held notes.", 0x00, 0x00,
         {F{"Ticks on", 4, 1, 15, 2, "short", "long"}, F{"Ticks off", 0, 1, 15, 2, "short", "long"}},
         [](int p, int) {
             if (!p) return QString("Repeats the last tremor used in this channel.");
             return QString("Stutters: on for %1 ticks, off for %2.").arg(std::max(1, p >> 4)).arg(std::max(1, p & 15));
         }});
    add({"channel-volume", 'M', VOL, "Set channel volume", "Turns this whole channel up or down, like a mixer slider.",
         "This is separate from the volume of single notes: every note in the channel is scaled by it "
         "until it is changed again.",
         "Lower a busy channel for the verse and bring it back for the chorus.", 0x00, 0x00,
         {F{"Channel volume", 0, 0, 64, 48, "silent", "full"}},
         [](int p, int) {
             if (p > 64) return QString("Does nothing: the channel volume can be at most 40 (hex), which is 64.");
             return QString("Sets this channel's volume to %1 of 64 (%2).").arg(p).arg(percent(p, 64));
         }});
    add({"channel-volume-slide", 'N', VOL, "Slide channel volume", "Fades the whole channel up or down.",
         "Works like the volume slide D, but on the channel's own volume, so it affects every note after it too.",
         "Fade out a channel while its notes keep their own dynamics.", 0x00, 0x00,
         {F{"Up by", 4, 0, 15, 0, "none", "fast"}, F{"Down by", 0, 0, 15, 2, "none", "fast"}},
         [](int p, int s) {
             if (!p) return QString("Repeats the last channel volume slide.");
             if ((p & 15) == 0) return slideText("the channel's volume", true, p >> 4, s, 64);
             if ((p >> 4) == 0) return slideText("the channel's volume", false, p & 15, s, 64);
             return QString("Nudges the channel's volume once.");
         }});
    add({"global-volume", 'V', VOL, "Set volume of the whole song", "Turns everything up or down at once.",
         "Affects all channels, wherever you write it. 80 (hex) is full volume.",
         "Set it low at the start and slide it up for a fade-in.", 0x00, 0x00,
         {F{"Song volume", 0, 0, 128, 128, "silent", "full"}},
         [](int p, int) {
             if (p > 128) return QString("Does nothing: the song volume can be at most 80 (hex), which is 128.");
             return QString("Sets the whole song's volume to %1.").arg(percent(p, 128));
         }});
    add({"global-volume-slide", 'W', VOL, "Slide volume of the whole song", "Fades the entire song up or down.",
         "Works like D, but on all channels together. The song volume goes from 0 to 128.",
         "Write W01 on every row of the last pattern for a classic fade-out ending.", 0x00, 0x00,
         {F{"Up by", 4, 0, 15, 0, "none", "fast"}, F{"Down by", 0, 0, 15, 1, "none", "fast"}},
         [](int p, int s) {
             if (!p) return QString("Repeats the last song volume slide.");
             if ((p & 15) == 0) return slideText("the whole song's volume", true, p >> 4, s, 128);
             if ((p >> 4) == 0) return slideText("the whole song's volume", false, p & 15, s, 128);
             return QString("Nudges the whole song's volume once.");
         }});

    // ------------------------------------------------------------ pitch ---
    add({"arpeggio", 'J', PITCH, "Arpeggio (fake chord)", "Flicks between three notes so quickly that you hear a chord.",
         "On each tick the pitch jumps: the note itself, then up by the first number of semitones, then up by the second. "
         "One channel can play a whole chord this way, which is where the classic video game sound comes from.",
         "J47 is a major (happy) chord and J37 a minor (sad) one.", 0x00, 0x00,
         {F{"2nd note, semitones up", 4, 0, 15, 4, "same note", "over an octave"},
          F{"3rd note, semitones up", 0, 0, 15, 7, "same note", "over an octave"}},
         [](int p, int) {
             if (!p) return QString("Repeats the last arpeggio used in this channel.");
             QString kind;
             if (p == 0x47) kind = " This is a major (happy) chord.";
             if (p == 0x37) kind = " This is a minor (sad) chord.";
             if (p == 0x57) kind = " This is a \"sus4\" (open, unresolved) chord.";
             if (p == 0x0C || p == 0xC0) kind = " This is an octave.";
             return QString("Fake chord: the note, then +%1, then +%2 semitones, very quickly.%3").arg(p >> 4).arg(p & 15).arg(kind);
         }});
    const auto pitchSlide = [](bool up) {
        return [up](int p, int s) {
            const QString dir = up ? "up" : "down";
            if (!p) return QString("Repeats the last pitch slide used in this channel.");
            if (p >= 0xF0) return QString("Bends the pitch %1 by %2, once.").arg(dir, pitchAmount((p & 15) * 4));
            if (p >= 0xE0) return QString("Bends the pitch %1 by %2, once (extra fine).").arg(dir, pitchAmount(p & 15));
            return QString("Bends the pitch %1 by %2 per row.").arg(dir, pitchAmount(p * 4.0 * std::max(0, s - 1)));
        };
    };
    add({"pitch-up", 'F', PITCH, "Bend pitch up", "The note slides upward, like bending a guitar string.",
         "Every tick after the first raises the pitch a little. Values from E0 upwards are special: E1-EF and F1-FF "
         "make one tiny bend at the start of the row instead of a slide.",
         "Use a large value on a short sound for a laser or a riser.", 0x00, 0x00, {F{"How fast", 0, 1, 223, 16, "slow", "very fast"}},
         pitchSlide(true)});
    add({"pitch-down", 'E', PITCH, "Bend pitch down", "The note slides downward.",
         "Every tick after the first lowers the pitch a little. Values from E0 upwards are special: E1-EF and F1-FF "
         "make one tiny bend at the start of the row instead of a slide.",
         "On a low drum this makes a big, falling tom sound.", 0x00, 0x00, {F{"How fast", 0, 1, 223, 16, "slow", "very fast"}},
         pitchSlide(false)});
    add({"glide", 'G', PITCH, "Glide to this note", "Slides from the note already playing to the new one, without restarting it.",
         "Write the new note as usual and put G next to it. The old note then moves smoothly to the new pitch and stops there. "
         "If it has not arrived by the end of the row, add G00 on the next rows to let it continue.",
         "Great for bass lines and expressive leads. Also called portamento.", 0x00, 0x00, {F{"How fast", 0, 1, 255, 24, "slow", "instant"}},
         [](int p, int s) {
             if (!p) return QString("Keeps gliding towards the last note, at the same speed as before.");
             return QString("Glides towards this row's note, by up to %1 per row.").arg(pitchAmount(p * 4.0 * std::max(0, s - 1)));
         }});
    add({"vibrato", 'H', PITCH, "Vibrato (pitch wobble)", "The pitch wavers up and down, as singers and violinists do.",
         "The first digit is how fast it wobbles and the second how far. Keep it on every row where the wobble should "
         "continue; H00 repeats the last setting.",
         "H44 is a good place to start. Leave the first row of a long note plain, then add vibrato.", 0x00, 0x00,
         {F{"Speed", 4, 0, 15, 4, "slow", "fast"}, F{"Depth", 0, 0, 15, 4, "subtle", "wild"}},
         [](int p, int) {
             if (!p) return QString("Continues the last vibrato used in this channel.");
             return QString("Wobbles the pitch: speed %1, depth %2 (of 15). A 0 keeps the last value.").arg(p >> 4).arg(p & 15);
         }});
    add({"fine-vibrato", 'U', PITCH, "Fine vibrato", "The same as vibrato, but four times gentler.",
         "Use it when even H41 is too much.", "U46 adds a barely noticeable warmth.", 0x00, 0x00,
         {F{"Speed", 4, 0, 15, 4, "slow", "fast"}, F{"Depth", 0, 0, 15, 6, "subtle", "stronger"}},
         [](int p, int) {
             if (!p) return QString("Continues the last vibrato used in this channel.");
             return QString("Wobbles the pitch very gently: speed %1, depth %2 (of 15).").arg(p >> 4).arg(p & 15);
         }});
    add({"vibrato-volume", 'K', PITCH, "Vibrato and volume slide together", "Keeps the current vibrato going while the volume slides.",
         "A cell has room for one effect only. K is a shortcut for \"H00 plus a volume slide\". Start the vibrato with H first.",
         "Fade out a long note without losing its vibrato.", 0x00, 0x00,
         {F{"Volume up by", 4, 0, 15, 0, "none", "fast"}, F{"Volume down by", 0, 0, 15, 2, "none", "fast"}},
         [](int p, int s) {
             return QString("Continues the vibrato. ") + (p ? describeEffect('D', p, s) : QString("Repeats the last volume slide as well."));
         }});
    add({"glide-volume", 'L', PITCH, "Glide and volume slide together", "Keeps the current glide going while the volume slides.",
         "A shortcut for \"G00 plus a volume slide\". Start the glide with G first.",
         "Fade a note while it is still moving to its new pitch.", 0x00, 0x00,
         {F{"Volume up by", 4, 0, 15, 0, "none", "fast"}, F{"Volume down by", 0, 0, 15, 2, "none", "fast"}},
         [](int p, int s) {
             return QString("Continues the glide. ") + (p ? describeEffect('D', p, s) : QString("Repeats the last volume slide as well."));
         }});

    // ---------------------------------------------------------- panning ---
    add({"pan", 'X', PAN, "Set position between the speakers", "Places the sound to the left, in the middle or to the right.",
         "00 is far left, 80 the middle and FF far right.",
         "Put a hi-hat slightly to one side and a shaker to the other, and the song sounds wider.", 0x00, 0x00,
         {F{"Position", 0, 0, 255, 128, "left", "right"}},
         [](int p, int) { return QString("Moves the sound to %1.").arg(panWords(p, 255)); }});
    add({"pan-slide", 'P', PAN, "Slide between the speakers", "The sound travels to the left or to the right.",
         "The first digit moves it left and the second one right; use only one of them.",
         "Let a riser or a laser fly across the room.", 0x00, 0x00,
         {F{"Leftwards", 4, 0, 14, 0, "none", "fast"}, F{"Rightwards", 0, 0, 14, 2, "none", "fast"}},
         [](int p, int) {
             if (!p) return QString("Repeats the last panning slide.");
             if ((p & 15) == 0) return QString("Moves the sound left by %1 on every tick (left to right is 64).").arg(p >> 4);
             if ((p >> 4) == 0) return QString("Moves the sound right by %1 on every tick (left to right is 64).").arg(p & 15);
             return QString("Nudges the sound sideways, once.");
         }});
    add({"panbrello", 'Y', PAN, "Panbrello (left-right wobble)", "The sound swings back and forth between the speakers.",
         "The first digit is how fast it swings and the second how far.",
         "Slow panbrello on a pad makes it feel spacious.", 0x00, 0x00,
         {F{"Speed", 4, 0, 15, 3, "slow", "fast"}, F{"Width", 0, 0, 15, 6, "narrow", "wide"}},
         [](int p, int) {
             return QString("Swings between the speakers: speed %1, width %2 (of 15). A 0 keeps the last value.").arg(p >> 4).arg(p & 15);
         }});

    // ----------------------------------------------------------- timing ---
    add({"retrigger", 'Q', TIME, "Retrigger (drum roll)", "Restarts the note again and again within the row.",
         "The second digit says how many ticks lie between repeats. The first digit can also change the volume on each repeat: "
         "0 leaves it alone, 1-5 get quieter, 9-D get louder.",
         "Q03 on a snare makes a quick roll. Q93 makes one that grows louder.", 0x00, 0x00,
         {F{"Volume change", 4, 0, 15, 0, "none", ""}, F{"Ticks between hits", 0, 1, 15, 3, "fast", "slow"}},
         [](int p, int) {
             if (!p) return QString("Repeats the last retrigger used in this channel.");
             static const char *const change[16] = {"at the same volume", "1 quieter each time", "2 quieter each time", "4 quieter each time",
                 "8 quieter each time", "16 quieter each time", "at two thirds of the volume each time", "at half the volume each time",
                 "at the same volume", "1 louder each time", "2 louder each time", "4 louder each time", "8 louder each time",
                 "16 louder each time", "one and a half times as loud each time", "twice as loud each time"};
             return QString("Restarts the note every %1 tick%2, %3.").arg(std::max(1, p & 15)).arg((p & 15) > 1 ? "s" : "").arg(change[p >> 4]);
         }});
    add({"note-delay", 'S', TIME, "Delay this note", "The note starts slightly after its row.",
         "Moves the start of the note by a number of ticks. If the delay is as long as the row, the note is not played at all.",
         "Delay every other hi-hat by one or two ticks to give the rhythm some swing.", 0xF0, 0xD0, {F{"Ticks late", 0, 1, 15, 2, "slightly", "a lot"}},
         [](int p, int s) {
             const int t = std::max(1, p & 15);
             if (t >= s) return QString("Delays the note by %1 ticks. A row is only %2 ticks long, so the note never plays!").arg(t).arg(s);
             return QString("Starts the note %1 tick%2 late (%3 of a row).").arg(t).arg(t == 1 ? "" : "s").arg(percent(t, s));
         }});
    add({"note-cut", 'S', TIME, "Cut this note short", "Stops the note partway through the row.",
         "Silences the note after a number of ticks.", "Makes tight, choppy chords and stuttering rhythms.", 0xF0, 0xC0,
         {F{"Ticks to play", 0, 1, 15, 3, "very short", "longer"}},
         [](int p, int s) {
             const int t = std::max(1, p & 15);
             if (t >= s) return QString("Would cut the note after %1 ticks, but a row is only %2 ticks long, so nothing happens.").arg(t).arg(s);
             return QString("Cuts the note after %1 tick%2 (%3 of a row).").arg(t).arg(t == 1 ? "" : "s").arg(percent(t, s));
         }});
    add({"row-delay", 'S', TIME, "Hold this row", "Makes this row last for several rows.",
         "Notes ring on and effects continue while the row is repeated.", "Makes a dramatic pause without needing empty rows.", 0xF0, 0xE0,
         {F{"Extra rows", 0, 1, 15, 1, "one", "many"}},
         [](int p, int) { return QString("Makes this row last %1 times as long.").arg((p & 15) + 1); }});
    add({"tick-delay", 'S', TIME, "Stretch this row a little", "Adds a few ticks to this row.",
         "A finer version of \"hold this row\".", "Loosens up the timing in small amounts.", 0xF0, 0x60, {F{"Extra ticks", 0, 1, 15, 1, "slightly", "a lot"}},
         [](int p, int s) { return QString("Makes this row %1 ticks longer (it normally has %2).").arg(p & 15).arg(s); }});
    add({"tempo-slide", 'T', TIME, "Slide the tempo", "The song gradually slows down or speeds up.",
         "T01-T0F slow the song down and T11-T1F speed it up, on every tick after the first.",
         "Slow the last few rows down for a natural ending.", 0xE0, 0x00,
         {F{"Direction", 4, 0, 1, 0, "slower", "faster"}, F{"Amount", 0, 1, 15, 1, "gently", "strongly"}},
         [](int p, int) {
             if (!p) return QString("Repeats the last tempo change.");
             return QString("%1 the song by %2 tempo steps on every tick.").arg((p >> 4) ? "Speeds up" : "Slows down").arg(p & 15);
         }});
    add({"tempo", 'T', TIME, "Set the tempo", "Changes how fast the song plays, from this row on.",
         "The tempo sets how long a tick is. With the usual speed of 6 it is the same as beats per minute.",
         "Use this for fine control, and A (speed) for big jumps.", 0x00, 0x00, {F{"Tempo", 0, 32, 255, 125, "slow", "fast"}},
         [](int p, int) { return QString("Sets the tempo to %1.").arg(p); }});
    add({"speed", 'A', TIME, "Set the speed (ticks per row)", "Changes how many ticks each row lasts, from this row on.",
         "Fewer ticks make a faster song. It is called \"speed\" for historical reasons, although a higher number is slower. "
         "Effects that slide also have fewer ticks to work with.",
         "Alternate A07 and A05 on every other row for a swing feel.", 0x00, 0x00, {F{"Ticks per row", 0, 1, 31, 6, "fast", "slow"}},
         [](int p, int) {
             if (!p) return QString("Does nothing: a row needs at least one tick.");
             return QString("Makes every row last %1 tick%2. Fewer is faster.").arg(p).arg(p == 1 ? "" : "s");
         }});

    // ------------------------------------------------------------ sound ---
    add({"offset", 'O', SOUND, "Start partway into the sound", "Skips the beginning of the sample.",
         "The parameter counts in blocks of 256 sample frames. O10 skips 4096 of them, about a tenth of a second "
         "for a sound recorded at 44100 Hz.",
         "Skip the attack of a sound, or play different slices of a drum loop.", 0x00, 0x00,
         {F{"How far in", 0, 1, 255, 16, "just after the start", "far in"}},
         [](int p, int) {
             if (!p) return QString("Starts the sample at the same place as last time.");
             return QString("Starts the sample %1 frames in, skipping its beginning.").arg(p * 256);
         }});
    add({"filter", 'Z', SOUND, "Filter: brightness", "Makes the sound darker or brighter by removing high tones.",
         "Lower values are darker and 7F is fully open. This is the classic electronic music filter.",
         "Raise it a little on every row to slowly open up a synth.", 0x80, 0x00, {F{"Brightness", 0, 0, 127, 64, "dark", "open"}},
         [](int p, int) { return QString("Sets the filter brightness to %1.").arg(percent(p, 127)); }});
    add({"resonance", 'Z', SOUND, "Filter: resonance", "Adds a whistling peak at the point where the filter cuts.",
         "Makes filter movements sound sharper and more synthetic. It works together with the brightness setting.",
         "Try Z8A on a saw bass, then move the brightness.", 0xF0, 0x80, {F{"Resonance", 0, 0, 15, 8, "none", "squelchy"}},
         [](int p, int) { return QString("Sets the filter resonance to %1.").arg(percent(p & 15, 15)); }});
    add({"surround", 'S', SOUND, "Surround", "Makes the sound seem to come from all around.",
         "Plays the right speaker upside down. It sounds wide on speakers and disappears on mono equipment, so use it sparingly.",
         "S91 switches it on, S90 off.", 0xFE, 0x90, {F{"Surround", 0, 0, 1, 1, "off", "on"}},
         [](int p, int) { return QString("Switches surround %1 for this channel.").arg((p & 1) ? "on" : "off"); }});
    add({"offset-high", 'S', SOUND, "Start much further into the sound", "Extends effect O for very long samples.",
         "Adds steps of 65536 frames to the offset effects (O) that follow in this channel.",
         "Only needed for samples longer than about a second and a half.", 0xF0, 0xA0, {F{"Extra distance", 0, 0, 15, 1, "none", "far"}},
         [](int p, int) { return QString("Later O effects start another %1 frames in.").arg((p & 15) * 65536); }});
    add({"nna", 'S', SOUND, "Old notes and envelopes", "Changes what happens to notes that are still ringing.",
         "S70-S72 stop, release or fade the notes left ringing in the background. S73-S76 choose what the next note does "
         "to this one: cut, continue, release or fade. S77-S7C switch envelopes off and on.",
         "S74 lets one single note ring on under the next.", 0xF0, 0x70, {F{"Action", 0, 0, 12, 4, "", ""}},
         [](int p, int) {
             static const char *const text[13] = {"Cuts all notes ringing in the background of this channel.", "Releases all notes ringing in the background.",
                 "Fades out all notes ringing in the background.", "The next note will cut this one.", "This note will ring on under the next one.",
                 "The next note will release this one.", "The next note will fade this one out.", "Switches the volume envelope off for this note.",
                 "Switches the volume envelope on for this note.", "Switches the panning envelope off for this note.", "Switches the panning envelope on for this note.",
                 "Switches the pitch/filter envelope off for this note.", "Switches the pitch/filter envelope on for this note."};
             return QString((p & 15) < 13 ? text[p & 15] : "Does nothing.");
         }});
    add({"waveform", 'S', SOUND, "Choose the wobble's shape", "Sets the shape used by vibrato, tremolo or panbrello.",
         "S3x is for vibrato, S4x for tremolo and S5x for panbrello. The last digit picks the shape: "
         "0 smooth, 1 falling, 2 square (jumps), 3 random.",
         "S32 together with vibrato makes a trill between two notes.", 0xF0, 0x30, {F{"Shape", 0, 0, 3, 2, "smooth", "random"}},
         [](int p, int) {
             static const char *const shape[4] = {"smooth", "falling", "square", "random"};
             return QString("Vibrato in this channel becomes %1.").arg(shape[p & 3]);
         }});
    const auto shapeOf = [](const char *what) {
        return [what](int p, int) {
            static const char *const shape[4] = {"smooth", "falling", "square", "random"};
            return QString("%1 in this channel becomes %2.").arg(what, shape[p & 3]);
        };
    };
    add({"waveform-tremolo", 'S', SOUND, "Tremolo shape", "Sets the shape used by tremolo (R).", "0 smooth, 1 falling, 2 square, 3 random.",
         "S42 makes tremolo switch hard between loud and quiet.", 0xF0, 0x40, {F{"Shape", 0, 0, 3, 2, "smooth", "random"}}, shapeOf("Tremolo")});
    add({"waveform-panbrello", 'S', SOUND, "Panbrello shape", "Sets the shape used by panbrello (Y).", "0 smooth, 1 falling, 2 square, 3 random.",
         "S52 makes the sound jump from side to side.", 0xF0, 0x50, {F{"Shape", 0, 0, 3, 2, "smooth", "random"}}, shapeOf("Panbrello")});
    add({"pan-coarse", 'S', PAN, "Set position (16 steps)", "A simpler way to place the sound between the speakers.",
         "The same as X, in 16 steps. Mostly found in older songs.", "S80 is far left and S8F far right.", 0xF0, 0x80,
         {F{"Position", 0, 0, 15, 8, "left", "right"}}, [](int p, int) { return QString("Moves the sound to %1.").arg(panWords(p & 15, 15)); }});
    add({"glissando", 'S', PITCH, "Stepped glide", "Makes glides (G) move in whole semitones, like a piano.",
         "S11 switches it on, S10 off.", "Turns a smooth glide into a quick run of notes.", 0xF0, 0x10, {F{"Stepped", 0, 0, 1, 1, "off", "on"}},
         [](int p, int) { return QString("Glides in this channel now move %1.").arg((p & 15) ? "in semitone steps" : "smoothly"); }});

    // ------------------------------------------------------------- flow ---
    add({"loop-start", 'S', FLOW, "Mark the start of a repeat", "The place a \"repeat from the mark\" (SBx) jumps back to.",
         "Put SB0 on the first row of the part to repeat, in the same channel as the SBx that ends it.",
         "SB0 on row 0 and SB3 on row 15 play the first 16 rows four times.", 0xFF, 0xB0, {},
         [](int, int) { return QString("Marks this row as the start of a repeat (end it with SB1-SBF)."); }});
    add({"loop-repeat", 'S', FLOW, "Repeat from the mark", "Jumps back to the SB0 mark a number of times.",
         "Everything between the mark and this row is played again. Without a mark, it repeats from the top of the pattern.",
         "Saves space when a short phrase repeats inside one pattern.", 0xF0, 0xB0, {F{"Extra times", 0, 1, 15, 1, "once", "15 times"}},
         [](int p, int) { return QString("Goes back to the SB0 mark, %1 more time%2.").arg(p & 15).arg((p & 15) == 1 ? "" : "s"); }});
    add({"macro", 'S', FLOW, "Choose Z meaning", "Chooses what effect Z controls. Lavender Tracker always uses the filter.",
         "Other trackers can assign Z to different things. It is kept in the file but does nothing here.", "Leave this one alone.", 0xF0, 0xF0,
         {F{"Number", 0, 0, 15, 0, "", ""}}, [](int, int) { return QString("Kept for other trackers; does nothing here."); }});
    add({"special-same", 'S', FLOW, "Special effect (same as before)", "Repeats the last S effect used in this channel.",
         "S is a family of small effects; its first digit picks which one.", "Prefer writing the full code, it is easier to read.", 0xFF, 0x00, {},
         [](int, int) { return QString("Repeats the last S effect used in this channel."); }});
    add({"jump", 'B', FLOW, "Jump to another place in the song", "After this row, continues from another block in the song order.",
         "The parameter is the position in the song order strip, not the pattern number.",
         "B00 at the very end makes a song that loops for ever.", 0x00, 0x00, {F{"Position in the order", 0, 0, 255, 0, "start", ""}},
         [](int p, int) { return QString("After this row, jumps to position %1 of the song order.").arg(p); }});
    add({"break", 'C', FLOW, "End this pattern early", "After this row, goes straight to the next pattern in the song.",
         "The parameter is the row to start on in the next pattern, and is nearly always 00.",
         "Cut a pattern short instead of changing its length.", 0x00, 0x00, {F{"Start on row", 0, 0, 255, 0, "top", ""}},
         [](int p, int) {
             if (!p) return QString("Ends the pattern after this row and starts the next one.");
             return QString("Ends the pattern after this row and starts the next one on row %1.").arg(p);
         }});
    return e;
}

const std::vector<EffectInfo> &effectCatalogue()
{
    static const std::vector<EffectInfo> list = build();
    return list;
}

int EffectInfo::defaultParam() const
{
    int p = value;
    for (const EffectField &f : fields) p |= f.initial << f.shift;
    return p & 0xFF;
}

const EffectInfo *findEffect(char letter, int param)
{
    // Entries are listed from specific to general, so the first match is best;
    // but among entries of one letter prefer the one with the strictest mask.
    const EffectInfo *best = nullptr;
    int bestBits = -1;
    for (const EffectInfo &e : effectCatalogue()) {
        if (!e.matches(letter, param)) continue;
        int bits = 0;
        for (int m = e.mask; m; m >>= 1) bits += m & 1;
        if (bits > bestBits) { bestBits = bits; best = &e; }
    }
    return best;
}

const EffectInfo *findEffectById(const QString &id)
{
    for (const EffectInfo &e : effectCatalogue())
        if (e.id == id) return &e;
    return nullptr;
}

QStringList effectCategories()
{
    return {"Volume", "Pitch", "Left / right", "Timing and rhythm", "Sound", "Song flow"};
}

QString effectCode(char letter, int param)
{
    if (!letter) return QStringLiteral("...");
    return QString(QLatin1Char(letter)) + QString::number(param, 16).rightJustified(2, '0').toUpper();
}

bool effectRemembers(char letter)
{
    return letter && QByteArray("DEFGHIJKLNOPQRSTUWY").contains(letter);
}

QString describeEffect(char letter, int param, int speed)
{
    if (!letter) return QStringLiteral("No effect.");
    const EffectInfo *e = findEffect(letter, param);
    if (!e) return QStringLiteral("%1 is not a known effect, so it does nothing.").arg(effectCode(letter, param));
    return e->describe(param, speed);
}

const std::vector<VolumeCommandInfo> &volumeCommands()
{
    static const std::vector<VolumeCommandInfo> list = {
        {VolCmd::Volume, "Volume", "How loud the note is, from 00 (silent) to 64 (full)."},
        {VolCmd::Panning, "Panning", "Where the sound sits: 00 left, 32 middle, 64 right."},
        {VolCmd::FineUp, "Nudge volume up", "One small step louder, once."},
        {VolCmd::FineDown, "Nudge volume down", "One small step quieter, once."},
        {VolCmd::SlideUp, "Slide volume up", "Steadily louder during the row, like effect Dx0."},
        {VolCmd::SlideDown, "Slide volume down", "Steadily quieter during the row, like effect D0x."},
        {VolCmd::PitchDown, "Bend pitch down", "Slides the pitch down, like effect E but four times as strong."},
        {VolCmd::PitchUp, "Bend pitch up", "Slides the pitch up, like effect F but four times as strong."},
        {VolCmd::TonePorta, "Glide to note", "Glides to the new note, like effect G. 1 is slow, 9 instant."},
        {VolCmd::Vibrato, "Vibrato depth", "Pitch wobble. Set its speed first with effect H."},
    };
    return list;
}

QString describeVolume(VolCmd cmd, int v, int speed)
{
    static const int kGlide[10] = {0, 1, 4, 8, 16, 32, 64, 96, 128, 255};
    switch (cmd) {
    case VolCmd::None: return "Not set: the note uses its instrument's normal volume.";
    case VolCmd::Volume: return QString("Volume %1 of 64 (%2).").arg(v).arg(percent(v, 64));
    case VolCmd::Panning: return QString("Moves the sound to %1.").arg(panWords(v, 64));
    case VolCmd::FineUp: return v ? QString("Raises the volume by %1, once.").arg(v) : QString("Repeats the last volume change.");
    case VolCmd::FineDown: return v ? QString("Lowers the volume by %1, once.").arg(v) : QString("Repeats the last volume change.");
    case VolCmd::SlideUp: return v ? slideText("the volume", true, v, speed, 64) : QString("Repeats the last volume change.");
    case VolCmd::SlideDown: return v ? slideText("the volume", false, v, speed, 64) : QString("Repeats the last volume change.");
    case VolCmd::PitchDown: return describeEffect('E', v * 4, speed);
    case VolCmd::PitchUp: return describeEffect('F', v * 4, speed);
    case VolCmd::TonePorta: return describeEffect('G', kGlide[std::min(v, 9)], speed);
    case VolCmd::Vibrato: return QString("Wobbles the pitch with depth %1 (set the speed with effect H).").arg(v);
    }
    return {};
}

QString describeNote(int note)
{
    switch (note) {
    case kNoteNone: return "No new note: whatever is playing carries on.";
    case kNoteOff: return "Note off: lets go of the note, as if lifting the finger from a piano key.";
    case kNoteCut: return "Note cut: silences the note at once.";
    case kNoteFade: return "Note fade: lets the note die away slowly.";
    default: break;
    }
    if (!isRealNote(note)) return {};
    static const char *const names[12] = {"C", "C sharp", "D", "D sharp", "E", "F", "F sharp", "G", "G sharp", "A", "A sharp", "B"};
    const int distance = note - kNoteMiddleC;
    QString where = "the sound's original pitch";
    if (distance) where = QString("%1 %2 the sound's original pitch").arg(semis(std::abs(distance)), distance > 0 ? "above" : "below");
    return QString("Plays %1 in octave %2: %3.").arg(names[(note - 1) % 12]).arg((note - 1) / 12).arg(where);
}

std::vector<const EffectInfo *> effectsIn(const QString &category)
{
    std::vector<const EffectInfo *> list;
    for (const EffectInfo &e : effectCatalogue())
        if (e.category == category) list.push_back(&e);
    const auto rarity = [](const EffectInfo *e) { return e->id.endsWith("-same") ? 2 : e->name.startsWith("Nudge") ? 1 : 0; };
    std::stable_sort(list.begin(), list.end(), [&](const EffectInfo *a, const EffectInfo *b) { return rarity(a) < rarity(b); });
    return list;
}
