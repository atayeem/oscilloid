#include <SDL3/SDL.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_stdinc.h>
#include <corecrt_search.h>
#include <sndfile.h>
#include <stdio.h>
#include <stdlib.h>

int width = 480;
int height = 360;

void print_format(SF_INFO sfinfo) {
    SF_FORMAT_INFO major_info;
    SF_FORMAT_INFO subtype_info;

    // 1. Get the Major Format (e.g., WAV, FLAC, AIFF)
    major_info.format = sfinfo.format & SF_FORMAT_TYPEMASK;
    sf_command(NULL, SFC_GET_FORMAT_INFO, &major_info, sizeof(major_info));

    // 2. Get the Subtype Format (e.g., Signed 16 bit PCM, Float)
    subtype_info.format = sfinfo.format & SF_FORMAT_SUBMASK;
    sf_command(NULL, SFC_GET_FORMAT_INFO, &subtype_info, sizeof(subtype_info));

    printf("Format: %s (%s)\n", major_info.name, subtype_info.name);
    printf("Extension: .%s\n", major_info.extension);
}

void osci(SDL_Renderer *renderer, float *samples, long long beg, long long end) {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_SetRenderDrawColor(renderer, 0, 255, 0, 255);
    

    for (long long i = beg; i < end - 1; i += 2) {
        float x1 = width * 0.5 + samples[i] * width * 0.2;
        float y1 = height * 0.5 - samples[i+1] * height * 0.2;

        SDL_RenderPoint(renderer, x1, y1);
    }
}

int main(void)
{
    // Initialize video and audio
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SF_INFO sfinfo;
    const char *fname = "test.opus";

    SNDFILE* sf = sf_open(fname, SFM_READ,  &sfinfo);

    if (!sf) {
        fprintf(stderr, "Failed to open %s because %s\n", fname, sf_strerror(NULL));
        goto quit;
    }
    printf("Channels: %d\nFrames: %lld\nSamplerate: %d\nSections: %d\nSeekable: %d\n", sfinfo.channels, sfinfo.frames, sfinfo.samplerate, sfinfo.sections, sfinfo.seekable);
    print_format(sfinfo);

    float *audiodata = calloc(sfinfo.frames * sfinfo.channels, sizeof(float));
    sf_count_t amount_read = sf_read_float(sf, audiodata, sfinfo.frames * sfinfo.channels);
    
    if (amount_read < sfinfo.frames * sfinfo.channels) {
        fprintf(stderr, "Failed to read all of the audio file (%lld/%lld) because %s.\n", amount_read, sfinfo.frames * sfinfo.channels, sf_strerror(sf));
        goto quit;
    }

    // Create window
    SDL_Window *window = SDL_CreateWindow(
        "Oscilloid",
        width, height,
        SDL_WINDOW_RESIZABLE
    );

    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_AudioSpec audiospec = {
        .format = SDL_AUDIO_F32,
        .channels = sfinfo.channels,
        .freq = sfinfo.samplerate
    };

    SDL_AudioStream *stream = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
        &audiospec,
        NULL,
        NULL
    );

    if (!stream) {
        printf("SDL error: %s\n", SDL_GetError());
        goto quit;
    }

    SDL_PutAudioStreamData(
        stream,
        audiodata,
        (int)(amount_read * sizeof(float))
    );

    if (!SDL_PutAudioStreamData(
        stream,
        audiodata,
        (int)(amount_read * sizeof(float))
    )) {
        SDL_Log("PutAudioStreamData: %s", SDL_GetError());
    }

    SDL_Log("Queued audio: %d bytes",
        SDL_GetAudioStreamQueued(stream));

    SDL_Log("Stream device: %s",
        SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(stream)));
    
    SDL_ResumeAudioStreamDevice(stream);
    Uint64 start = SDL_GetTicksNS();
    
    if (!SDL_ResumeAudioStreamDevice(stream)) {
        SDL_Log("Resume failed: %s", SDL_GetError());
    }

    SDL_Log("Device paused: %d",
        SDL_AudioDevicePaused(SDL_GetAudioStreamDevice(stream)));
    
    // Main loop
    bool running = true;
    SDL_Event event;

    SDL_Renderer* renderer = SDL_CreateRenderer(window, NULL);
    
    const long long sixtieth = (long long)(1/60.0 * sfinfo.samplerate);
    while (running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT)
                running = false;

            if (event.type == SDL_EVENT_WINDOW_RESIZED) {
                width = event.window.data1;
                height = event.window.data2;
            }
        }
        double elapsed_seconds = (SDL_GetTicksNS() - start) / 1e9;
        long long buffer_position = (long long)(elapsed_seconds * sfinfo.samplerate);

        osci(renderer, audiodata, SDL_max(buffer_position + buffer_position%2, 0), buffer_position + sixtieth);
        SDL_RenderPresent(renderer);
        SDL_Delay(1000/60.0);
    }

    // Cleanup
    SDL_DestroyWindow(window);
    free(audiodata);
    sf_close(sf);
quit:
    SDL_Quit();

    return 0;
}
