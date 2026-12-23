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

The folder `apt` is a repository for Ubuntu and Debian. Computers that use it get new versions with their system updates. GitHub adds Lavender Tracker to it with every release. To add another package, or one that you made yourself:

```bash
source/apt.py add some-program_1.0_amd64.deb
```

Then commit and push. `source/apt.py list` shows what is in it, and `source/apt.py remove some-program` takes something out. A few rules:

- Every change needs a new version number, or computers will not notice it.
- The three newest versions of each package are kept.
- A package can have up to 100 MB, and the whole website about 1 GB.
- Only add packages that you trust and may pass on. They are installed with full rights on every computer that asks for them.

The tool needs the secret key that signs the repository, in `gpg`. GitHub has a copy, as the secret `APT_SIGNING_KEY`. **Keep a backup of it.** If it is lost, everybody has to set up the repository again:

```bash
gpg --armor --export-secret-keys "dqfc package repository" > apt-signing-key.asc
```

Do not put that file in a repository. Whoever has it can sign packages that those computers trust.

## The CSS framework

`assets/widgets.css` makes ordinary HTML look like a Qt program in the Fusion style. It has no dependencies and can be used elsewhere together with `assets/theme.css`. Its class names are explained at the top of the file.
