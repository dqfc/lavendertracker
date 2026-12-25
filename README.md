# The website of Lavender Tracker

This branch is the website at <https://dqfc.github.io/lavendertracker/>. GitHub publishes whatever is pushed here. The program itself is on the [main branch](https://github.com/dqfc/lavendertracker).

## Changing it

The pages in the top folder, `manual` and `examples` are generated, so do not edit them. Change these instead:

| To change | Edit |
|---|---|
| Text of the landing page, the file format and so on | `source/pages` |
| The manual | `resources/manual` on the main branch |
| The songs on the front page | `source/song`: the files, and `song.json` with their names and artists. Without that folder, the program's own demo song plays |
| The look | `assets/widgets.css` (controls) and `assets/site.css` (layout) |
| The colours | `src/app/theme.cpp` on the main branch |
| The menu, the footer and how everything is put together | `source/build.py` |

Then rebuild it. This needs a checkout of the main branch in another folder:

```bash
source/build.sh ../lavendertracker
```

After a release, replace the files in `download` with the new ones first. Visitors get the program from there, and the website does not link to GitHub.

The colours, the manual, the recordings of the songs, their explanations and the screenshots all come from the program, so rebuild the website after each release.

To look at it before pushing, run `python3 -m http.server` in this folder and open <http://localhost:8000>.

## The package repository

The repository for Ubuntu and Debian is in [dqfc/apt](https://github.com/dqfc/apt), together with our other programs. It looks for a new release of Lavender Tracker every hour and adds its `.deb` file by itself. Its README explains how to add another program.

If its key changes, change the fingerprint in `source/pages/index.html` too.

### The old address

Until 25 December 2026, the repository was in the folder `apt` here. Computers that were set up before then still look there, so GitHub keeps adding every release of Lavender Tracker to it with `source/apt.py`. Do not add anything else.

It is signed with a key of its own. GitHub has it as the secret `APT_SIGNING_KEY` of this repository. **Keep a backup of it** for as long as the old address is in use:

```bash
gpg --armor --export-secret-keys "dqfc package repository" > apt-signing-key.asc
```

Do not put that file in a repository. Whoever has it can sign packages that those computers trust.

## The CSS framework

`assets/widgets.css` makes ordinary HTML look like a Qt program in the Fusion style. It has no dependencies and can be used elsewhere together with `assets/theme.css`. Its class names are explained at the top of the file.
