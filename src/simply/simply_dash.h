#pragma once
#include "simply_msg.h"
#include "simply.h"
#include <pebble.h>
bool simply_dash_handle_packet(Simply *simply, Packet *packet);
void simply_dash_hide(void);
void simply_dash_unload(void);
