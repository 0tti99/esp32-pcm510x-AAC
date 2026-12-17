#include <Arduino.h>
#include "AudioTools.h"
#include "BluetoothA2DPSink.h"
#include "AudioTools/AudioCodecs/CodecAACHelix.h"
#include "A2DPDecoderAAC.h"
#include "esp_heap_caps.h"
#include "esp_rom_sys.h"


I2SStream i2s;                       // audio output to the DAC
BluetoothA2DPSink a2dp_sink(i2s);    // Bluetooth receiver, sends audio to i2s
AACDecoderHelix aac_decoder_helix;   // decodes AAC into raw audio (libhelix)
A2DPDecoderAAC a2dp_decoder_aac(aac_decoder_helix);  // offers AAC to the phone


// The ESP32 Arduino core (4.x) frees the Classic Bluetooth memory at boot,
// before setup(), unless something reports that it is needed. The A2DP
// library doesn't report it, so we do: this replaces the core's default
// ("weak") version of this function, which would return false.
extern "C" bool btClassicInUse() {
  return true;
}

// Calling the phone after power-on. The library does this only once: its first
// call comes before the Bluetooth audio profile is ready (error 259), and it
// takes an unanswered call for a disconnect on purpose and gives up. So loop()
// keeps calling until a phone has connected. After that we stop, so that
// disconnecting on the phone is respected until the next power-on.
volatile bool keep_calling = true;       // no phone connected since power-on
volatile bool bt_busy = false;           // connecting or connected right now
volatile uint32_t next_call_ms = 0;      // earliest time for the next call

// Callback: the library calls this function whenever the Bluetooth
// connection state changes. We never call it ourselves.
// - state: the new state (disconnected, connecting, connected, disconnecting)
// - obj:   optional extra data we could hand to the library; unused here
void on_connection_changed(esp_a2d_connection_state_t state, void *obj) {
  bt_busy = (state != ESP_A2D_CONNECTION_STATE_DISCONNECTED);
  if (state == ESP_A2D_CONNECTION_STATE_CONNECTED) keep_calling = false;
  // Pause between calls, so the phone also gets a chance to connect to us.
  if (!bt_busy) next_call_ms = millis() + 2000;

  Serial.print("Bluetooth: ");
  Serial.println(a2dp_sink.to_str(state));
}

// Turns the codec number the library reports into readable text.
const char* codec_name(esp_a2d_mct_t type) {
  switch (type) {
    case ESP_A2D_MCT_SBC: return "SBC";
    case ESP_A2D_MCT_M12: return "MP3 (MPEG-1,2)";
    case ESP_A2D_MCT_M24: return "AAC (MPEG-2,4)";
    default:              return "other/unknown";
  }
}

// Second callback: called when audio starts/stops streaming. The codec is
// negotiated after the connection is made, so "Started" is a good moment
// to ask which one the phone picked.
void on_audio_changed(esp_a2d_audio_state_t state, void *obj) {
  Serial.print("Audio: ");
  Serial.println(a2dp_sink.to_str(state));
  if (state == ESP_A2D_AUDIO_STATE_STARTED) {
    Serial.print("Codec: ");
    Serial.println(codec_name(a2dp_sink.get_audio_type()));
  }
}

// Called by ESP-IDF whenever a memory request can't be fulfilled. Uses the
// low-level ROM print, which needs no memory itself.
void on_alloc_failed(size_t size, uint32_t caps, const char *function_name) {
  esp_rom_printf("ALLOC FAILED: %u bytes, caps 0x%x, in %s\n", (unsigned)size,
                 (unsigned)caps, function_name);
}

void setup() {
  Serial.begin(115200);
  heap_caps_register_failed_alloc_callback(on_alloc_failed);

  auto cfg = i2s.defaultConfig();
  cfg.pin_bck  = 27;
  cfg.pin_ws   = 25;
  cfg.pin_data = 26;
  i2s.begin(cfg);

  a2dp_sink.add_decoder(a2dp_decoder_aac);
  // Register the callback: pass the function's name, without (),
  // so the library gets the function itself instead of calling it now.
  // Must happen before start(), so no state change is missed.
  a2dp_sink.set_on_connection_state_changed(on_connection_changed);
  a2dp_sink.set_on_audio_state_changed(on_audio_changed);

  a2dp_sink.start("BOMB", true);       // true = reconnect to the last phone
  Serial.println("Setup done, waiting for a phone to connect...");
}

// Calls the last phone if it is time to. Does nothing if no phone is saved.
void call_phone_if_needed() {
  if (!keep_calling || bt_busy) return;
  if ((int32_t)(millis() - next_call_ms) < 0) return;
  // Accepted: wait for the result. Refused (still starting): retry shortly.
  next_call_ms = millis() + 2000;
  if (!a2dp_sink.reconnect()) next_call_ms = millis() + 200;
}

// Prints the memory status once per second. "low" is the lowest value seen
// during that second, so short dips (e.g. at a song change) show up too.
void loop() {
  call_phone_if_needed();

  const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
  static size_t low = SIZE_MAX;
  static uint32_t last_print = 0;

  low = min(low, heap_caps_get_free_size(caps));
  if (millis() - last_print >= 1000) {
    last_print = millis();
    Serial.printf("Heap: free %u, low %u, lowest ever %u, largest block %u\n",
                  (unsigned)heap_caps_get_free_size(caps), (unsigned)low,
                  (unsigned)heap_caps_get_minimum_free_size(caps),
                  (unsigned)heap_caps_get_largest_free_block(caps));
    low = SIZE_MAX;
  }
  delay(10);
}