#pragma once

#include "../engine/Arpeggiator.h"
#include "IPlugPluginBase.h"

namespace soarius {

/**
 * Everything the host can automate. Projects store the values in this order: new ones go last,
 * and none may be taken away.
 */
enum Param {
  kMeter,
  kGrid,
  kBars,
  kStart,
  kOrder,
  kMissing,
  kNoteLength,
  kOctave,
  kKeyVelocity,
  kHold,
  kInputChannel,
  kOutputChannel,
  kHostTempo,
  kTempo,
  kNumParams
};

void defineParams(iplug::IPluginBase& plugin);
/** What a parameter is for, in a sentence or two. */
const char* helpFor(int param);

Settings readSettings(const iplug::IPluginBase& plugin);
Meter readMeter(const iplug::IPluginBase& plugin);
int readBars(const iplug::IPluginBase& plugin);
/** How far apart the lines of the grid are, in ticks. */
int readGrid(const iplug::IPluginBase& plugin);

}  // namespace soarius
