#include "simply_voice.h"

#include "simply_msg.h"
#include "simply_touch.h"

#include "simply.h"

#include <pebble.h>

// Everything typed or said in this app goes through pebble-shared's input screen, the one every one of
// our watch apps uses. scribe_dictate.h is a GENERATED copy: edit it in C:/PersonalCode/pebble-shared.
// JS callers still use Voice.dictate() and get the finished text, whether it was spoken or typed.
#include "scribe_dictate.h"

// DictationSessionStatus values on the JS side (simply-pebble.js).
#define STATUS_CANCELLED DictationSessionStatusFailureSystemAborted
#define STATUS_BUSY 64

typedef struct VoiceStartPacket VoiceStartPacket;

struct __attribute__((__packed__)) VoiceStartPacket {
  Packet packet;
  bool enable_confirmation;   // unused: the input screen always shows the words before sending
  char strings[];             // title, verb
};

typedef struct VoiceDataPacket VoiceDataPacket;

struct __attribute__((__packed__)) VoiceDataPacket {
  Packet packet;
  int8_t status;
  char result[];
};

static SimplyVoice *s_voice;

static bool send_voice_data(int status, const char *text) {
  size_t text_length = strlen(text) + 1;
  size_t packet_length = sizeof(VoiceDataPacket) + text_length;
  VoiceDataPacket *packet = malloc(packet_length);
  if (!packet) {
    return false;
  }
  *packet = (VoiceDataPacket) {
    .packet.type = CommandVoiceData,
    .packet.length = packet_length,
    .status = (int8_t) status,
  };
  memcpy(packet->result, text, text_length);
  bool sent = simply_msg_send_packet(&packet->packet);
  free(packet);
  return sent;
}

static void prv_done(const char *text, void *context) {
  s_voice->in_progress = false;
  send_voice_data(text ? 0 : STATUS_CANCELLED, text ? text : "");
}

static void prv_open(void *data) {
  s_voice->timer = NULL;
  sd_open_ex(&(SdOptions) {
    .title = s_voice->title,
    .verb = s_voice->verb,
    .key = "",
    .done = prv_done,
  });
}

static void handle_voice_start_packet(Simply *simply, Packet *data) {
  if (s_voice->in_progress) {
    send_voice_data(STATUS_BUSY, "");
    return;
  }
  const char *title = ((VoiceStartPacket *) data)->strings;
  const char *verb = title + strlen(title) + 1;
  strncpy(s_voice->title, title, sizeof(s_voice->title) - 1);
  strncpy(s_voice->verb, verb, sizeof(s_voice->verb) - 1);

  // Opened from a timer so the message handler returns first.
  s_voice->in_progress = true;
  s_voice->timer = app_timer_register(0, prv_open, NULL);
}

bool simply_voice_handle_packet(Simply *simply, Packet *packet) {
  switch (packet->type) {
    case CommandVoiceStart:
      handle_voice_start_packet(simply, packet);
      return true;
    case CommandVoiceStop:
      return true;   // the screen belongs to the person holding it: it closes by Send or BACK
  }

  return false;
}

bool simply_voice_inbox(DictionaryIterator *iter) {
  return sd_inbox(iter);
}

static void prv_focus(bool in_focus) {
  sd_focus(in_focus);   // listening picks up again after a notification
}

SimplyVoice *simply_voice_create(Simply *simply) {
  if (s_voice) {
    return s_voice;
  }

  SimplyVoice *self = malloc(sizeof(*self));
  *self = (SimplyVoice) {
    .simply = simply,
  };

#ifdef SIMPLY_HAS_TOUCH
  sd_touch_back = simply_touch_resume;
#endif
  app_focus_service_subscribe(prv_focus);

  s_voice = self;
  return self;
}

void simply_voice_destroy(SimplyVoice *self) {
  if (!self) {
    return;
  }

  app_focus_service_unsubscribe();
  free(self);
  s_voice = NULL;
}

bool simply_voice_dictation_in_progress() {
  return s_voice->in_progress;
}
