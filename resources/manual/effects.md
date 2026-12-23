# Effects: how they work

Effects are what make a tracker special. They bend, wobble, chop and echo your notes. You can ignore them at first and add them bit by bit.

> You never have to learn the codes. Press {key:choose-effect} anywhere in the pattern: a list opens with explanations, sliders and a **Listen** button.

## Reading an effect

An effect is a letter and a two-digit number:

- {fx:D04}: the letter **D** says *what* happens (a volume slide), and **04** says *how much*.
- Many effects use the two digits separately. In {fx:H46}, **4** is how fast the vibrato is and **6** is how deep.

The effect works during its own row. To make a slide go on for longer, put it on several rows:

```
 0    {note:C-5} {ins:06} ... ...
 1    ... .. ... {fx:D02}      the note starts to fade
 2    ... .. ... {fx:D00}      00 means "same as before"
 3    ... .. ... {fx:D00}
```

## Why letters in the numbers?

Effect numbers are **hexadecimal**: after 9 come A, B, C, D, E and F. A stands for 10 and F for 15. This way one digit can count to 15, and two digits to 255.

| Decimal | Hex | Decimal | Hex |
|---|---|---|---|
| 10 | 0A | 64 | 40 |
| 15 | 0F | 100 | 64 |
| 16 | 10 | 125 | 7D |
| 32 | 20 | 128 | 80 |
| 48 | 30 | 255 | FF |

You do not need to convert anything yourself. The sliders in the effect list do it, and the Helper always says in words what a number means. All other numbers in the program are ordinary ones.

## 00 repeats

For most effects, 00 means "use the number I gave last time in this channel". It saves typing.

## One effect per cell

A cell has room for one effect. If you need two at once:

- the [volume column](volume-column) can do slides and vibrato as well;
- {fx:K} is vibrato plus volume slide, and {fx:L} is glide plus volume slide;
- effects for the whole song, such as the tempo, can go into any channel. Use an empty one.

## All effects at a glance

{{effect-summary}}

Each one is explained in [the complete list](effect-list).

## Five effects worth learning first

1. {fx:D} **Volume slide**: fade notes in and out.
2. {fx:H} **Vibrato**: bring long notes to life.
3. {fx:G} **Glide**: slide from one note to the next, great for basses.
4. {fx:Q} **Retrigger**: drum rolls.
5. {fx:J} **Arpeggio**: the sound of old video games.
