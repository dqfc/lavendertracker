# Recipes: how do I...?

## ...add an echo?

Put the cursor in the channel, or select some rows, and choose **Notes, Add an echo**. It copies the notes into the channel to the right, a few rows later and quieter. Make sure that channel is empty.

By hand: copy the channel, paste it three rows lower in the next one, and give the notes a volume of about {vol:v20}.

## ...play a chord?

{key:chord} writes the notes for you. The real chord uses several channels, the fake one uses the arpeggio effect:

```
 0    {note:A-4} {ins:01} ... {fx:J37}     A minor: the note, 3 and 7 semitones higher
 1    ... .. ... {fx:J00}
```

## ...fade the song out?

Put {fx:W01} in an unused channel on the first row of the last pattern, and {fx:W00} on all rows below. The whole song gets quieter and quieter.

## ...make a note fade in?

```
 0    {note:C-5} {ins:09} {vol:v00} {fx:D20}
 1    ... .. ... {fx:D00}
 2    ... .. ... {fx:D00}
```

## ...make a drum roll?

{fx:Q03} plays the note again every 3 ticks, which is twice per row. Add a first digit to change the volume while it rolls.

```
12    {note:C-5} {ins:02} {vol:v30} {fx:Q93}     9: louder each time
13    ... .. ... {fx:Q00}
```

## ...glide from one note to the next?

Give the second note the effect {fx:G}. It does not start again. Instead, the first note slides up or down to it.

```
 0    {note:C-4} {ins:05} ... ...
 4    {note:G-4} {ins:05} ... {fx:G20}
 5    ... .. ... {fx:G00}
```

## ...make drums sound less like a machine?

- Give hi-hats different volumes. Select them and press {key:humanize}.
- Set **Vary volume** on the Instrument page to 10%.
- Add very quiet snare hits ({vol:v12}) between the loud ones. Drummers call them ghost notes.
- Use the effect {fx:SD1} on a few notes to play them slightly late.

## ...get a swing feel?

Make rows alternately longer and shorter. In an unused channel, put {fx:A07} on every even row and {fx:A05} on every odd row. The tempo stays the same, but the beat starts to bounce. Set {fx:A06} to go back to normal.

## ...make the bass and kick work together?

Both are low and can blur into each other. Let the bass start one or two rows after the kick, or give the bass a low volume on the rows with a kick.

## ...play only part of a recording?

Effect {fx:O} starts further into the sound. {fx:O20} skips the first 8192 steps of the recording, which is about a fifth of a second. With a drum loop, different values play different hits, so you can put them together in a new order.

## ...use a drum loop at my tempo?

A recording that is 16 rows long must last exactly 16 rows. Change **Speed at C-5** on the Sound page until its end meets row 16. Or cut it into single drums with the Sound page, which is more work but gives you more freedom.

## ...make a sound move between left and right?

Use {fx:Y44} for a steady swing, or draw a **Left/right shape** on the Instrument page.

## ...let the song repeat for ever, but skip the intro?

Put the effect {fx:B} with the number of the block to jump to on the last row of the last pattern. {fx:B01} jumps to the second block, because counting starts at 00.

## ...build up to a chorus?

- Take the kick away for the last bar before it.
- Add a snare that plays more and more often: every 4 rows, then every 2, then every row.
- Add **Riser** from the sound library three seconds before the chorus.
- Put a **Crash cymbal** on the first row of the chorus.

## ...sound like an old game console?

Use only sounds from the *Chiptune* group. Three channels for notes and one for noise. No chords, but fast arpeggios with {fx:J}.
