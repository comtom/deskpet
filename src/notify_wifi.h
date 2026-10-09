#pragma once

// Register a callback that receives title+body from incoming HTTP POST /notify.
void notifyWifiBegin(void (*pushFn)(const char*, const char*));
// Call once per loop to accept connections and process requests.
void notifyWifiTick();
