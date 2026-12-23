# Tempo, speed and beats

## The short version

Set the **Tempo** at the top to the number of beats per minute you want. Leave everything else alone.

| Style | Typical tempo |
|---|---|
| Ballad, ambient | 60 to 90 |
| Hip-hop | 80 to 100 |
| Pop, rock | 100 to 130 |
| House, techno | 120 to 135 |
| Drum and bass | 165 to 180 |

## Rows, beats and bars

Normally **four rows make a beat** and **four beats make a bar**, so a bar has 16 rows. The shading of the rows shows this: a light shade for each beat, a stronger one for each bar.

For a waltz, with three beats to the bar, set **Rows per bar** to 12 on the Mixer page, and make patterns 48 rows long.

**Rows per beat** and **Rows per bar** only change the shading and the numbers shown. They do not change what you hear.

## Ticks: what happens inside a row

Each row is divided into a number of short **ticks**, normally 6. You never see them, but effects work in ticks: a slide moves a bit on every tick, and a drum roll repeats a note every few ticks.

**Ticks per row** (trackers call it the *speed*) decides two things:

- how long a row lasts. Fewer ticks make shorter rows, so the song plays faster;
- how smooth effects are. More ticks give a slide more small steps.

With 6 ticks per row and 4 rows per beat, the tempo is exactly the beats per minute. With 3 ticks per row, everything runs twice as fast.

> Need faster notes than the grid allows? Set the ticks per row to 3 and use twice as many rows. The music sounds the same, but you have two rows where you had one.

## Changing speed during the song

The effects {fx:T} (tempo) and {fx:A} (ticks per row) change these settings from their row onwards. Putting {fx:T5A} on the first row sets the tempo to 90, because effect numbers are [hexadecimal](effects#why-letters-in-the-numbers).

Remember to put the tempo back if only one part should be different.
