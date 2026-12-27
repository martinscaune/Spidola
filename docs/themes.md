# Themes: change how the lab and the plugin look

A theme is a folder with a text file, `theme.txt`, and, if you like, a few fonts and pictures. It changes looks only, never what anything does. No programming and no rebuilding is needed.

## Make your own in five steps
1. In the lab or the plugin open **Settings → General** and press **Open the themes folder**.
2. Copy the folder of a built-in theme, for example `Spidola` (colours only), `Neon` (dark, with a font and pictures) or `Marble` (light, with fonts and pictures). Do not change the built-in folders themselves: the program writes them again, so changes there are lost.
3. Rename the copy, for example to `Night`.
4. Open `theme.txt` in the copy with a text editor, change some values and save.
5. In **Settings → General**, pick `Night` in **Theme**. Pick it again after every change to reload it.

Each line is `name = value`. A line that starts with `#` is a comment. A line you delete keeps the built-in value.

## Colours
A colour is six characters, `RRGGBB` (red, green, blue), as any colour picker shows it.

| Name | What it colours |
|---|---|
| `background` | the window |
| `panel` | the panels |
| `tile` | a pedal |
| `edge` | borders |
| `track` | the empty part of meters and graphs |
| `cord` | the cables, and a pedal's light when off |
| `button`, `hover`, `pressed` | buttons and fields: at rest, under the mouse, while clicked |
| `row`, `row_hover` | a line in a list: chosen, under the mouse |
| `line` | separator lines |
| `shadow` | the shadow under the large lettering and the sockets |
| `ink`, `ink_2`, `dim` | text: main, second, faint |
| `on_accent` | text on a filled, coloured surface |
| `accent` | the main highlight: sliders, ON buttons, the drop mark |
| `cream` | the name at the top and other light details |
| `good`, `bad` | all is well; a warning or error |
| `amp` | the amp panel's switches |
| `halo` | the glow around buttons, fields and sliders; a lit button and a slider's handle glow in their own colour |
| `tab`, `tab_selected` | tabs, and the open tab |
| `highlight` | the mouse over a tab, selected text, the keyboard's frame |
| `beam_1` to `beam_4` | the band at the top, the spectrum and the tuner, from the ends to the core |
| `utility`, `dynamics`, `overdrive`, `distortion`, `fuzz`, `octave`, `filter`, `chorus`, `flanger`, `phaser`, `tremolo`, `delay`, `rotary`, `reverb` | the pedals of that category |

## Shapes and glow
Sizes are in pixels of the window at its normal size. A value outside its range is pulled into it.

| Name | What it sets | Range |
|---|---|---|
| `font_size` | size of the text | 13 to 20 |
| `title_size` | size of the name at the top | 30 to 60 |
| `panel_rounding`, `control_rounding`, `popup_rounding`, `pedal_rounding` | corners of panels, buttons, pop-ups and pedals; 0 is square | 0 to 30 |
| `panel_border`, `pedal_border` | border width; 0 is none | 0 to 4 |
| `cable_width` | thickness of the cables | 1 to 8 |
| `panel_opacity` | the panels with text: 1 is solid; lower lets the background picture show through | 0 to 1 |
| `panel_blur` | blurs the background picture behind those panels, so the text stays readable; 0 is sharp | 0 to 40 |
| `chain_opacity` | the same as `panel_opacity`, for the panel with the pedals; it is never blurred | 0 to 1 |
| `glow` | strength of the halo around pedals that are on, their lights, the band at the top, the name and the tuner's note; 0 is off | 0 to 1 |
| `glow_size` | how far every halo reaches | 0 to 40 |
| `control_glow` | strength of the halo around buttons, fields and sliders; 0 is off | 0 to 1 |
| `breathe` | how much the halos slowly swell and fade; 0 is steady | 0 to 1 |
| `breathe_time` | seconds one breath takes | 1 to 30 |

## Fonts and pictures
Put the file in the theme's folder and write its name after the `=`. Only the name: no folders.

| Name | File | What it is |
|---|---|---|
| `font` | .ttf or .otf | all the text |
| `title_font` | .ttf or .otf | the name at the top and the tuner's note |
| `background_picture` | .png or .jpg | fills the window; the sides that do not fit are cut off equally |
| `pedal_picture` | .png or .jpg | a whole pedal, instead of its box and stripe. A pedal is 150 x 96 px; draw it at 300 x 192 |
| `pedal_light_picture` | .png | drawn over the pedal in its category's colour: paint it white on a transparent background, 300 x 192. It is faint when the pedal is off |
| `panel_corner_picture` | .png | an ornament over the top left corner of every panel, and turned half round at the bottom right. Draw it at twice its size; the panel's corner lies 24 px in from the picture's left and top edges |

Pictures may be up to 4096 px wide and high, and each file up to 32 MB.

## Mistakes
Nothing breaks. A bad line, font or picture falls back to the built-in value, and the rest of the theme still works. A missing folder or `theme.txt` shows the built-in theme. **Settings → General** shows the first problem in red, for example `theme.txt, line 12: unknown name "foo"`.

A damaged font file is the exception: it can close the program. A choice is saved only after the theme has been on screen for about a second, so the next start normally shows the theme you had before. If it does not, delete `theme.txt` in the settings folder (the one above `themes`) to get the built-in theme back.

## Sharing
Zip the theme's folder and send it; the other person unzips it into their themes folder. Include only fonts and pictures that you are allowed to share.
