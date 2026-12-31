#include <SDL3/SDL.h>
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_stdinc.h>
#include <corecrt_search.h>
#include <math.h>
#include <sndfile.h>
#include <stdio.h>
#include <stdlib.h>

#define evenize(x) ((x) - (x)%2)
#define fourvenize(x) ((x) - (x)%4)

int width = 480;
int height = 360;

static void print_format(SF_INFO sfinfo) {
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

static float length(float x1, float y1, float x2, float y2) {
    return sqrtf((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1));
}

/*
Given the last played sample pair, the array of samples, it must render based on these factors:
- Beam energy
- Phosphor decay rate
*/
static void osci(SDL_Renderer *renderer, float* samples, float* pos, int samplerate) {

    SDL_SetRenderDrawColorFloat(renderer, 0.0, 0.0, 0.0, 1.0);
    SDL_RenderClear(renderer);

    float time_ago = 0.0;
    const float timestep = 1.0/samplerate;

    const float absorption_rate = 0.01;
    const float decay_rate = 20;

    const float sample_rate_adjustment = 44100.0 / samplerate;

    while (pos > samples) {
        float len = length(pos[0], pos[1], pos[2], pos[3]);

        float brightness = (1.0 - expf(- absorption_rate / len)) * expf(-decay_rate * time_ago) * sample_rate_adjustment;

        if (brightness < 0.5 / 255.0) 
            break;

        SDL_SetRenderDrawColorFloat(renderer, 0.0, 1.0, 0.0, brightness);
        SDL_RenderLine(renderer, width * pos[0] * 0.2 + width/2.0, height * pos[1] * 0.2 + height/2.0, width * pos[2] * 0.2 + width/2.0, height * pos[3] * 0.2 + height/2.0);


        time_ago += timestep;
        pos -= 2;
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
    // const char *fname = "test2.wav";

    SNDFILE* sf = sf_open(fname, SFM_READ,  &sfinfo);

    if (!sf) {
        fprintf(stderr, "Failed to open %s because %s\n", fname, sf_strerror(NULL));
        goto quit;
    }
    printf("Channels: %d\nFrames: %lld\nSamplerate: %d\nSections: %d\nSeekable: %d\n", sfinfo.channels, sfinfo.frames, sfinfo.samplerate, sfinfo.sections, sfinfo.seekable);
    print_format(sfinfo);

    if (sfinfo.channels != 2) {
        fprintf(stderr, "This audio file %s has %d channels instead of 2. I don't know what to do.", fname, sfinfo.channels);
        sf_close(sf);
        goto quit;
    }

    float *audiodata = calloc(sfinfo.frames * sfinfo.channels, sizeof(float));
    sf_count_t amount_read = sf_read_float(sf, audiodata, sfinfo.frames * sfinfo.channels);
    
    if (amount_read < sfinfo.frames * sfinfo.channels) {
        fprintf(stderr, "Failed to read all of the audio file (%lld/%lld) because %s.\n", amount_read, sfinfo.frames * sfinfo.channels, sf_strerror(sf));
        goto quit;
    }

    // Create window
    SDL_Window *window = SDL_CreateWindow(
        "Osciviz",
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

    long long amount_put = 882;
    if (!SDL_PutAudioStreamData(
        stream,
        audiodata,
        (int)(882 * sizeof(float))
    )) {
        SDL_Log("PutAudioStreamData: %s", SDL_GetError());
    }

    SDL_Log("Queued audio: %d bytes",
        SDL_GetAudioStreamQueued(stream));

    SDL_Log("Stream device: %s",
        SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(stream)));
    
    SDL_ResumeAudioStreamDevice(stream);
    
    if (!SDL_ResumeAudioStreamDevice(stream)) {
        SDL_Log("Resume failed: %s", SDL_GetError());
    }

    SDL_Log("Device paused: %d",
        SDL_AudioDevicePaused(SDL_GetAudioStreamDevice(stream)));
    
    // Main loop
    bool running = true;
    SDL_Event event;

    SDL_Renderer* renderer = SDL_CreateRenderer(window, NULL);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    double sync = SDL_GetTicksNS() / 1e9;
    
    while (running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT)
                running = false;

            if (event.type == SDL_EVENT_WINDOW_RESIZED) {
                width = event.window.data1;
                height = event.window.data2;
            }
        }

        int stream_available = SDL_GetAudioStreamAvailable(stream);

        if (stream_available < 4000 * (long long)sizeof(float)) {
            if (!SDL_PutAudioStreamData(
                stream,
                audiodata + amount_put,
                (int)(882 * 8 * sizeof(float))
            )) {
                SDL_Log("PutAudioStreamData: %s", SDL_GetError());
            }
            else {
                amount_put += 882 * 8;
            }
            sync = SDL_GetTicksNS() / 1e9;
        }

        double sync2 = SDL_GetTicksNS() / 1e9 ;
        osci(renderer, audiodata, audiodata + fourvenize(amount_put + (long long)((sync2 - sync) * sfinfo.samplerate)), sfinfo.samplerate);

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
