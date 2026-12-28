SOARIUS
An arpeggiator with a grid. Hold a chord, and it plays the notes in the order you draw. It sends MIDI
and makes no sound of its own.

What is in this folder, and where it goes:

  Soarius.vst3   VST 3 plugin.  Copy the whole folder to C:\Program Files\Common Files\VST3
  Soarius.clap   CLAP plugin.   Copy it to C:\Program Files\Common Files\CLAP
  Soarius.exe    The same as an app. Choose where its MIDI comes from and goes to under File,
                 Preferences.

The plugin itself is Soarius.vst3\Contents\x86_64-win\Soarius.vst3, which is a DLL. Hosts look for the
folder around it.

Then scan for plugins in your DAW and put Soarius on an instrument track, where you play the chords. Let
another track with a synthesizer take its MIDI from there.

Soarius is free software under the GNU General Public License, version 3: see LICENSE.txt. The licenses
folder has those of what it is built with. More about it, and the source code:
https://github.com/drsounds/soarius
