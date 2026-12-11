#include <Arduino.h>
#include "AudioTools.h"
#include "BluetoothA2DPSink.h"
#include "AudioTools/AudioCodecs/CodecAACHelix.h"
#include "A2DPDecoderAAC.h"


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

// Callback: the library calls this function whenever the Bluetooth
// connection state changes. We never call it ourselves.
// - state: the new state (disconnected, connecting, connected, disconnecting)
// - obj:   optional extra data we could hand to the library; unused here
void on_connection_changed(esp_a2d_connection_state_t state, void *obj) {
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

void setup() {
  Serial.begin(115200);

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

  a2dp_sink.start("BOMB");
  Serial.println("Setup done, waiting for a phone to connect...");
}

void loop() {
}