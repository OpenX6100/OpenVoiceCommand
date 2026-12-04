# OpenVoiceCommand

Spoken commands for the Xiegu X6100: say "forty meters", "u s b",
"power five watts" or "what frequency", and the radio does it and answers.
Part of OpenX6100 (github.com/OpenX6100). Kris SP2KMO, 2026.

OpenVoiceCommand is free software under the GNU General Public License,
version 3 or later (`COPYING`).

## How it works

`ovcd` is a separate program. The radio's GUI starts it once; it loads the
speech model (Vosk, English) and then waits, using no CPU. When the
OpenVoiceCommand key is pressed, the GUI sends it the microphone's audio,
and `ovcd` tells the GUI which command was said. The GUI carries it out.

- `ovcd` holds the phrases (`src/ovc_commands.c`), reads frequencies and
  powers said digit by digit, waits a moment when a command may go on
  ("bluetooth" ... "on"), and decides.
- The GUI (`src/voice_cmd.c` in x6100_gui) knows only the commands'
  tokens and what each does on the radio. It passes `ovcd` the tokens it
  has, so a window a build lacks is not listened for.

The protocol between them is at the top of `src/ovcd.c`.

## Files

| Path | What |
|---|---|
| `src/ovcd.c` | the program: Vosk, the protocol |
| `src/ovc_commands.c` | the phrases and the decisions |
| `src/vosk_api.h` | Vosk 0.3.45 API header (Apache-2.0, Alpha Cephei) |
| `runtime/` | what goes into the image: `bin/ovcd`, its libraries, the model (`runtime/README.md`) |
| `doc/COMMANDS.html` | every command, for users (print it to PDF to share) |
| `doc/OpenVoiceCommand.pdf` | `doc/COMMANDS.html` printed to A4 |
| `tools/build.sh` | builds `runtime/bin/ovcd` and the test tools |
| `tools/vosk_test.c` | recognises MP3/WAV files against the phrase list (minimp3: CC0) |
| `tools/fst_words.py` | writes `graph/words.txt` from `Gr.fst`, so `Gr.fst` can go |
| `tools/phrases.py` | the phrases, for `vosk_test` |
| `tools/run.sh`, `tools/info.sh` | start `vosk_test` with the package's libraries; memory, space and CPU of the radio |

## Building

    sh tools/build.sh

needs `gcc-arm-linux-gnueabihf` and `g++-arm-linux-gnueabihf` (Ubuntu
24.04). It writes `runtime/bin/ovcd`, copies the glibc and GCC runtime
into `runtime/lib`, and puts `vosk_test`, `run.sh`, `info.sh` and the
phrase list into `build/`.

In the image, the Buildroot package `openvoicecommand`
(OpenX6100/AetherX6100Buildroot, `br2_external/package/openvoicecommand`)
installs `runtime/` from a tag of this repository to
`/usr/share/openvoicecommand`. A new release: commit the rebuilt
`runtime/`, tag it, and move `OPENVOICECOMMAND_VERSION` to the tag.

## Testing the phrases on the radio

Copy `build/` into `/mnt/openvoicecommand/` next to a copy of `runtime/`,
then:

    sh /mnt/openvoicecommand/run.sh /mnt/openvoicecommand/model \
       /mnt/openvoicecommand/commands_voice.txt /mnt/msg/*.mp3

Words marked NOT IN MODEL cannot be heard. The model is
vosk-model-small-en-us-0.15 with `graph/Gr.fst` replaced by
`graph/words.txt` (grammar mode needs only `HCLr.fst` and `words.txt`):

    python3 tools/fst_words.py model/graph/Gr.fst model/graph/words.txt
    rm model/graph/Gr.fst

Measured on the X6100: model load 4.1 s, 68 MB (73 MB peak), real-time
factor 0.7-0.8, idle between commands without CPU.
