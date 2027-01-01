#pragma once

#include "simply_msg.h"
#include "simply.h"

#include <pebble.h>

typedef struct SimplyVoice SimplyVoice;

struct SimplyVoice {
  Simply *simply;
  AppTimer *timer;

  char title[20];
  char verb[8];
  bool in_progress;
};

SimplyVoice *simply_voice_create(Simply *simply);
void simply_voice_destroy(SimplyVoice *self);

bool simply_voice_handle_packet(Simply *simply, Packet *packet);

// The shared input screen's own messages (SD_*). True when the message was one of them.
bool simply_voice_inbox(DictionaryIterator *iter);

bool simply_voice_dictation_in_progress();
