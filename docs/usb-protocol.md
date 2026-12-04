# USB control protocol

How a computer talks to the pedal: plain text over a USB serial port. The pedal's side is `firmware/core/control.h`, tested in `core_test`. The computer's side is `firmware/sim/lab/pedal_link.h`, behind the lab's **Send to pedal** button.

## Connection
- The pedal shows up as a USB serial device (USB CDC ACM). Linux, macOS and Windows 10/11 have the driver built in; nothing to install.
- Its USB product name is `Spidola`. The lab looks for the pedal:
  - **Linux:** names in `/dev/serial/by-id/` that contain `Spidola`;
  - **macOS:** `/dev/cu.usbmodem*`;
  - **Windows:** COM ports of the USB serial driver (`usbser`).

  It asks each one `hello` and uses the first that answers as a Spīdola.
- Baud rate, parity and stop bits do not matter over USB.
- A browser page could use the same protocol through Web Serial (Chrome and Edge).

## Messages
- The computer sends one command per line, ending in `\n` (a `\r` before it is ignored).
- The pedal answers each command with zero or more lines, then `ok` or `error <reason>` on a line of its own.
- Names may contain spaces: a name is always the last thing on its line.
  - Allowed: 1–63 characters, no `/` or `\`, and not starting with `.`.

| Command | Reply | What it does |
|---|---|---|
| `hello` | `spidola <protocol version>`, `ok` | identifies the pedal; the protocol version is 1 |
| `list` | one preset name per line, `ok` | the saved presets, sorted |
| `get <name>` | `text <bytes>`, then exactly that many bytes of preset text, then `ok` | reads a preset |
| `save <bytes> <name>` | `ok` once the text is saved | the next `<bytes>` bytes are the preset text (newlines included); replaces a preset of the same name |
| `load <name>` | `ok` once it plays | plays a saved preset, with the gap-free switch |
| `delete <name>` | `ok` | deletes a preset |

Errors:
- `error no such preset`
- `error bad name`: sent after the text of a `save`, so the text is never read as commands.
- `error bad size`: more than 8192 bytes. The pedal cannot tell the text from commands after this, so the computer should send `hello` to resynchronise.
- `error cannot save`
- `error unknown command`

Preset text is the lab's preset format: the first line `volume=… tempo=…`, then one line per block (`screamer drive=50 tone=50`). Example session (`>` from the computer, `<` from the pedal):

```
> hello
< spidola 1
< ok
> save 45 Band Night
> volume=0 tempo=120
> screamer drive=50 tone=50
< ok
> load Band Night
< ok
```

## Not yet decided
- The USB vendor and product ID (VID/PID). Open-source hardware can get a free PID from pid.codes. Until then the pedal is found by its product name and the `hello` answer.
- On macOS and Windows, asking `hello` opens every USB serial port once. That restarts an Arduino plugged in at the time (it resets when its port opens). A VID/PID filter would avoid that.
