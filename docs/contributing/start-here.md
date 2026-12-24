# Start here

You get the ZyperOS launcher running in a window on your computer, drawn as a handheld, and you change one thing in it. You need no handheld. After this page you can try any change to a screen in a few seconds.

## 1. Install the tools

The launcher is a C program on SDL2. On a Mac you need Xcode's command-line tools and [Homebrew](https://brew.sh).

```sh title="Terminal, on a Mac"
xcode-select --install
brew install pkg-config sdl2 sdl2_image sdl2_ttf xz
```

```sh title="Terminal, on Debian or Ubuntu"
sudo apt install build-essential git pkg-config libsdl2-dev libsdl2-image-dev \
  libsdl2-ttf-dev libsqlite3-dev liblzma-dev zlib1g-dev libasound2-dev \
  libcurl4-openssl-dev libssl-dev
```

## 2. Get the code and run it

```sh title="Terminal"
git clone https://github.com/tarikbc/ZyperOS
cd ZyperOS
make desk
```

The clone is about 1 GB. The first run builds the launcher, Diatom and one NES core, which takes about a minute on a recent Mac. It also makes a sample card: the names of a few games on each system, and one small game that runs. Then a window opens: a GKD Pixel 2, drawn to its measures, with ZyperOS on its screen.

This is desk mode. It is the same code that runs on a handheld, built for your computer.

## 3. Press the buttons

Your keyboard is the handheld's buttons. The keys go by their place on a US keyboard.

| Key | Button |
|---|---|
| The arrow keys | The d-pad |
| <kbd>X</kbd> and <kbd>Z</kbd> | **A** and **B** |
| <kbd>S</kbd> and <kbd>A</kbd> | **X** and **Y** |
| <kbd>Q</kbd> and <kbd>W</kbd> | **L1** and **R1** |
| <kbd>E</kbd> and <kbd>R</kbd> | **L2** and **R2** |
| <kbd>Return</kbd> | **START** |
| <kbd>Right Shift</kbd> | **SELECT** |
| <kbd>Esc</kbd> or <kbd>M</kbd> | **MENU** |

Open the NES with **A**, go to ZyperOS Test, and press **A** again: the game starts. Press **MENU** over it. The in-game menu is the handheld's own.

ZyperOS Test is the one game on the sample card that runs. The other games are names with nothing in their files, so that the lists look as they do on a full card. They do not start.

## 4. See it as another handheld

```sh title="Terminal"
make desk-brick                # the TrimUI Brick, 1024 x 768
tools/desk --lang de           # in German
tools/desk --zoom 2            # two times the size
tools/desk --fresh             # a new sample card
```

`--lang xx` is a language that does not exist: every string is longer and has marks around it. Use it to find a text that does not fit its place.

A language stays on the sample card until you change it. `tools/desk --lang en` gives English back.

## 5. Change something

Every word on a screen is in `res/strings/`, one time, in every language. Change the English line of one string there. Then run `make desk` again. Only what changed is built, so this build takes a few seconds. The window opens with your word in it.

Put the line back when you have seen it. A real change of a string needs all of its languages.

## 6. What comes next

- [Find something to do](find-work.md) says how to pick an item on the Board, and how your pull request moves it.
- [Contributing to ZyperOS](../../CONTRIBUTING.md) says what a pull request needs: an item on the Board, the cause of the problem, and the checks you ran.
- [The parts](../system/parts.md) says what each folder of the repository is.
- [The checks](../reference/checks.md) lists every check. Run the ones that read what you changed: `make check-strings` after a change to a string.
- The whole system, with its start, its battery and its lights, runs in the Simulator on a Mac: [docs/simulator.md](../simulator.md).
- [Where to ask](ask.md) says where a question goes when you are stuck.
