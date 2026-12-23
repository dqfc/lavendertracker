# Coming from another tracker

If you know Impulse Tracker, Schism Tracker or OpenMPT, you already know most of this program. Effects use the Impulse Tracker letters, and patterns have the same columns.

## Use the keys you know

Choose **Help, Change shortcuts** and set *Set of keys* to **Classic tracker**. You get F5 to F8 for playback, Alt+Q and Alt+A for transposing, Alt+C, Alt+O and Alt+Z for copy, paste and cut, and so on. Any key can be changed.

## What moved in the Lavender keys

| You want to | Impulse Tracker | Lavender keys |
|---|---|---|
| Play the song | F5 | Ctrl+Space |
| Play the pattern | F6 | Space |
| Play from the cursor | F7 | Shift+Space |
| Stop | F8 | Space, or F8 |
| Pattern, samples, instruments | F2, F3, F4 | F2, F3, F4 |
| Song settings | F12 | F5 |
| Transpose | Alt+Q, Alt+A | Alt+Up, Alt+Down |
| Set the step | Alt+0 to Alt+9 | Alt+0 to Alt+9 |
| Note off, note cut | ` and 1 | 1 and Shift+1 |
| Delete and pull up | Delete | Ctrl+Backspace |
| Clear a field | . (full stop) | Delete |

## What is different

- **There is one list of sounds.** Instruments own their samples, so there is no separate sample list and no sample mode. When an IT file is saved, a sample list is made for you.
- **Instrument numbers are decimal**, as in Impulse Tracker. OpenMPT shows them in decimal too, FastTracker in hexadecimal.
- **The view stops following** when you move the cursor during playback. {key:follow} resumes.
- **Undo goes back hundreds of steps** and covers everything, including samples and the order list.
- **Copy and paste is compatible with OpenMPT**, in both directions.

## Terms

| Elsewhere | Here |
|---|---|
| Speed | Ticks per row |
| Order list, sequence | Song order |
| Mixing volume, sample pre-amp | Loudness |
| New Note Action (NNA) | "The old note..." on the Instrument page |
| Duplicate Check Type | "Already ringing" |
| Sustain loop | "While held" |
| Compatible Gxx | Separate glide memory |
| Row highlight | Rows per beat, rows per bar |

## What is not supported

- VST and other plug-ins
- MIDI keyboards and MIDI output
- MIDI macros. Effect {fx:Z} always controls the filter: 00 to 7F the cutoff, 80 to 8F the resonance.
- Saving in formats other than .lavender and .it

## Will my old songs sound the same?

Nearly. IT files are played closest to the original. In MOD, XM and S3M files, notes, tuning, volumes and the common effects are right, but a few habits of the old programs are not copied. You may hear a difference in retriggered notes, tremor, and pitch slides that go to the very top of the Amiga's range.
