# Patterns: writing notes

## The keyboard is a piano

Two rows of keys form two octaves. The letters are the white keys, and the row above them holds the black keys:

```
 black      2   3       5   6   7       9   0
 white    Q   W   E   R   T   Y   U   I   O   P      one octave higher

 black      S   D       G   H   J       L   ;
 white    Z   X   C   V   B   N   M   ,   .   /      the current octave
```

**Z** is always a C. The panel at the bottom shows the same thing as a picture. The keys work by their position, so they form the same shape on every keyboard. If other letters are printed on yours, choose the layout under **File, Preferences** and the labels will match.

Change the octave with {key:octave-down} and {key:octave-up}.

## Moving around

| Key | Where it goes |
|---|---|
| Arrow keys | One row or one column |
| {key:channel-right} and {key:channel-left} | Next or previous channel |
| {key:bar-down} and {key:bar-up} | One bar (16 rows) down or up |
| {key:top} and {key:bottom} | First or last row |
| {key:order-next} and {key:order-previous} | Next or previous pattern in the song |

You can also click with the mouse and scroll with the wheel.

## The step

After you type a note, the cursor moves down by the **step**. Step 1 is for quick runs of notes. Step 4 puts a note on every beat. Step 0 stays in place, which is handy for trying out different notes. Set it with **Alt** and a number: {key:step-4} for 4.

## Typing in the other columns

| Column | What to type |
|---|---|
| {ins:Instrument} | Two digits. Usually filled in for you. |
| {vol:Volume} | A number from 00 to 64. A letter first makes it something else, see [the volume column](volume-column). |
| {fx:Effect} | A letter and two digits. Or press {key:choose-effect} and pick from a list. |

## Ending a note

Many sounds stop by themselves. Others, such as an organ or strings, go on until something ends them:

| Shown as | Name | Key | What happens |
|---|---|---|---|
| {note:===} | Note off | {key:note-off} | Like letting go of a piano key. The sound ends, or fades out if the instrument is made that way. |
| {note:^^^} | Note cut | {key:note-cut} | Silence at once. |
| {note:~~~} | Note fade | {key:note-fade} | Fades out at the instrument's fade speed. |

A new note in the same channel also ends the old one.

## Selecting

Hold **Shift** and move with the arrow keys, or drag with the mouse. {key:select-all} selects the channel, and pressing it again selects the whole pattern. {key:escape} lets go.

Most commands work on the selection. Without one, they work on the cell under the cursor.

| Key | What it does |
|---|---|
| {key:cut}, {key:copy}, {key:paste} | Cut, copy and paste, as everywhere else |
| {key:paste-gaps} | Paste, but only into empty cells |
| {key:duplicate} | Repeat the selected rows right below |
| {key:clear} | Empty the cells |
| {key:nudge-up} and {key:nudge-down} | Notes: one semitone up or down. Numbers: a little more or less. |
| {key:nudge-up-big} and {key:nudge-down-big} | Notes: a whole octave. Numbers: a bigger step. |
| {key:interpolate} | Fill in the values between the first and last selected row |
| {key:humanize} | Vary the volumes slightly |
| {key:apply-instrument} | Give the notes the instrument selected on the left |

> Copied notes are ordinary text in the format that OpenMPT uses, so you can paste them into a message, a forum post, or OpenMPT itself.

## Making room

{key:insert-row} pushes the rest of the channel down by one row. {key:remove-row} pulls it up. Add **Shift** to do the same in all channels: {key:insert-row-all} and {key:remove-row-all}.

## Playing live

While the music plays and **Write** is on, notes you play are written at the row that is sounding. Turn on practice mode ({key:write-mode}) to play along without writing.

If you move the cursor during playback, the view stops following so that you can work in peace. Press {key:follow} to follow again.

## Channels

- The **M** button above a channel mutes it, and **S** plays only that channel. The keys are {key:mute} and {key:solo}.
- Double-click a channel's name to change it. Good names make a song much easier to read.
- The number of channels is set on the [Mixer page](mixer).
