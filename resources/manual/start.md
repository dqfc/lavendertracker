# What is a tracker?

A tracker is a program for making music by filling in a grid. You do not need to read sheet music, own a keyboard or play an instrument. You type notes into rows, press play, and hear the result at once.

Trackers were invented on home computers in the 1980s, and a lot of video game music was written with them. They are still loved because they are quick, precise, and show you everything that happens in a song.

> New here? The fastest way to learn is the **guided tour**: choose **Help, Guided tour**. It builds a beat with you in about five minutes. This manual is for looking things up afterwards.

## The big idea

This is a small piece of a **pattern**:

```
Row   Channel 1        Channel 2        Channel 3
 0    {note:C-5} {ins:01} ... ...   ... .. ... ...   {note:C-5} {ins:03} {vol:v40} ...
 1    ... .. ... ...   ... .. ... ...   ... .. ... ...
 2    ... .. ... ...   ... .. ... ...   {note:C-5} {ins:03} {vol:v20} ...
 3    ... .. ... ...   ... .. ... ...   ... .. ... ...
 4    {note:C-5} {ins:01} ... ...   {note:C-5} {ins:02} ... ...   {note:C-5} {ins:03} {vol:v40} ...
```

- **Time runs downwards.** When you press play, a line moves from row to row. Everything on that row is played.
- **Channels are side by side.** Each channel plays one note at a time. A new note in a channel replaces the old one.
- **Dots mean "nothing new here".** A note that is already sounding simply carries on.

Every cell has four parts, always in the same colours:

| Part | Example | Meaning |
|---|---|---|
| {note:Note} | {note:C-5} | Which key of the piano. C-5 is the C in the fifth octave. |
| {ins:Instrument} | {ins:01} | Which sound plays it: number 1 in the list on the left. |
| {vol:Volume} | {vol:v40} | How loud, from 00 to 64. Empty means the normal volume. |
| {fx:Effect} | {fx:D04} | Something extra: a slide, a wobble, an echo. Optional. |

## From notes to a song

1. **Instruments** are the sounds you use.
2. **Patterns** are pages of notes made with those sounds. Usually a few seconds long.
3. The **song order** says which pattern is played when. A pattern can be used many times.

That is all. Everything else in this manual is detail.

## Where to go from here

- [Your first beat, step by step](first-song), if you prefer reading to the guided tour
- [A tour of the window](window), to see what is where
- [Recipes](recipes), when you want to know how to do something particular
- [Coming from another tracker](other-trackers), if you know OpenMPT or Schism Tracker
