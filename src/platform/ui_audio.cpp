#include "platform.h"
#include <cstring>
#include <cstdio>

// Ring buffer for audio samples
#define AUDIO_BUFFER_SIZE 8192
static float audioBuffer[AUDIO_BUFFER_SIZE];
static int audioWritePos = 0;
static int audioReadPos = 0;

static SDL_AudioSpec audioSpec;

// SDL audio callback - pulls samples from ring buffer
static void audioCallback(void* userdata, Uint8* stream, int len) {
    (void)userdata;
    int samples = len / sizeof(int16_t);
    int16_t* out = (int16_t*)stream;

    for (int i = 0; i < samples; i++) {
        if (audioReadPos != audioWritePos) {
            float v = audioBuffer[audioReadPos];
            audioReadPos = (audioReadPos + 1) % AUDIO_BUFFER_SIZE;
            // Convert float to 16-bit PCM
            int sample = (int)(v * 32767.0f);
            if (sample > 32767) sample = 32767;
            if (sample < -32768) sample = -32768;
            out[i] = (int16_t)sample;
        } else {
            out[i] = 0;  // silence if buffer empty
        }
    }
}

void Audio_Init() {
    SDL_AudioSpec want;
    memset(&want, 0, sizeof(want));
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 2048;
    want.callback = audioCallback;

    g_platform.audioDevice = SDL_OpenAudioDevice(nullptr, 0, &want, &audioSpec, 0);
    if (g_platform.audioDevice > 0) {
        SDL_PauseAudioDevice(g_platform.audioDevice, 0);  // start playing
        printf("Audio initialized: %d Hz, %d samples\n", audioSpec.freq, audioSpec.samples);
    } else {
        fprintf(stderr, "Failed to open audio: %s\n", SDL_GetError());
    }
}

void Audio_Shutdown() {
    if (g_platform.audioDevice > 0) {
        SDL_CloseAudioDevice(g_platform.audioDevice);
        g_platform.audioDevice = 0;
    }
}

// --- Core callback ---
extern "C" void UI_CreateAudioSample(float v) {
    int nextPos = (audioWritePos + 1) % AUDIO_BUFFER_SIZE;
    if (nextPos != audioReadPos) {  // don't overwrite unread data
        audioBuffer[audioWritePos] = v;
        audioWritePos = nextPos;
    }
}
