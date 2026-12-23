# The Instrument page

This page ({key:page-instrument}) decides how a sound behaves while a note lasts.

## Shapes (envelopes)

An **envelope** is a line that changes something during the note. You draw it by dragging dots. There are three:

| Shape | What it changes |
|---|---|
| Volume shape | Loudness: a quick pluck, a slow swell, a long fade |
| Left/right shape | Position between the speakers |
| Pitch or filter shape | The pitch, or with the filter, the brightness |

Start with **Ready-made shapes**, listen, and move the dots. Double-click adds a dot, right-click removes one.

### Waiting while the note is held

Tick **Wait at point** and the shape stops at that dot until a [note off](patterns#ending-a-note). An organ needs this: steady while the key is down, silent afterwards.

### Repeating a part

**Repeat points** goes round between two dots, for pulsing and wobbling sounds.

## When notes meet

What should happen to a note that is still ringing when the next one starts in the same channel?

| The old note... | Good for |
|---|---|
| stops at once | Basses, leads, most drums |
| rings on | Bells, pianos, cymbals |
| is released (note off) | Strings and pads with a soft ending |
| fades out | The same, but at the fade speed |

If notes ring on, they can pile up. **Already ringing** prevents that: for example, playing the *same note* again can stop the first one.

**Fade speed** says how quickly a released note dies away. 0 means it never does.

## Filter

A **filter** takes away high tones.

- **Brightness** (also called *cutoff*): 127 lets everything through. Lower values sound duller and softer.
- **Resonance** emphasises the tones right at the edge. High values whistle and squelch.

To make the brightness move, choose **Pitch or filter shape**, tick the box for the filter, and pick the ready-made shape *Bright start, then dark*. That is the classic synthesizer bass.

## Level and variation

- **Volume** is the best place to balance one instrument against the others.
- **Vary volume** and **Vary position** make every note a little different. A few percent make programmed drums sound alive.

## Key map

Decides which sample each key plays, so that one instrument can be a whole drum kit. Add samples on the Sound page with the **+** button, then assign them to keys here. The library's *Drum kit* shows how it works.
