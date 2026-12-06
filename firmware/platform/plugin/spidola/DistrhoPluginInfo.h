// SPDX-License-Identifier: GPL-3.0-or-later
// Plugin metadata for the Spidola plugin: the whole chain with the lab's screen.
#pragma once

#define DISTRHO_PLUGIN_BRAND "Spidola"
#define DISTRHO_PLUGIN_NAME "Spidola"
#define DISTRHO_PLUGIN_URI "https://github.com/martinscaune/Spidola"
#define DISTRHO_PLUGIN_CLAP_ID "io.github.martinscaune.spidola"
#define DISTRHO_PLUGIN_BRAND_ID Spdl
#define DISTRHO_PLUGIN_UNIQUE_ID Spch // not hexadecimal, so it never equals an effect plugin's id
#define DISTRHO_PLUGIN_HAS_UI 1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1 // the window works on the plugin's chain directly, as the lab does
#define DISTRHO_PLUGIN_WANT_STATE 1
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1 // the DAW asks for the chain whenever it saves the project
#define DISTRHO_UI_USER_RESIZABLE 1
#define DISTRHO_UI_FILE_BROWSER 1 // Import a preset file
#define DISTRHO_UI_DEFAULT_WIDTH 1500  // px before display scaling, as the lab
#define DISTRHO_UI_DEFAULT_HEIGHT 860
#define DISTRHO_PLUGIN_IS_RT_SAFE 1
#define DISTRHO_PLUGIN_NUM_INPUTS 1
#define DISTRHO_PLUGIN_NUM_OUTPUTS 2 // stereo: the stereo effects' width
#define DISTRHO_PLUGIN_WANT_LATENCY 1
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx"
#define DISTRHO_PLUGIN_CLAP_FEATURES "audio-effect", "mono", "stereo"
