#include "audio.h"

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <cmath>

static constexpr size_t kRingFrames = 8192;

AudioEngine::AudioEngine() : m_ring(kRingFrames, 0.0f) {}

AudioEngine::~AudioEngine()
{
    close();
    if (m_sdlReady) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

bool AudioEngine::open(const QString &device, int bufferFrames)
{
    close();
    if (!m_sdlReady) {
        SDL_SetMainReady();
        SDL_SetHint(SDL_HINT_AUDIO_DEVICE_APP_NAME, "Lavender Tracker");
        // Otherwise SDL swallows Ctrl+C and "kill", and the program cannot be ended.
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            m_error = QString::fromUtf8(SDL_GetError());
            return false;
        }
        m_sdlReady = true;
    }
    SDL_AudioSpec want{}, have{};
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = Uint16(std::clamp(bufferFrames, 128, 8192));
    want.callback = &AudioEngine::callback;
    want.userdata = this;
    const QByteArray name = device.toUtf8();
    m_device = SDL_OpenAudioDevice(device.isEmpty() ? nullptr : name.constData(), 0, &want, &have,
                                   SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!m_device && !device.isEmpty())        // that device is gone: use the default
        m_device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!m_device) {
        m_error = QString::fromUtf8(SDL_GetError());
        return false;
    }
    m_error.clear();
    with([&](Player &p) { p.setSampleRate(have.freq); });
    SDL_PauseAudioDevice(m_device, 0);
    return true;
}

void AudioEngine::close()
{
    if (m_device) SDL_CloseAudioDevice(m_device);
    m_device = 0;
}

QStringList AudioEngine::deviceNames()
{
    QStringList names;
    const int n = SDL_GetNumAudioDevices(0);
    for (int i = 0; i < n; ++i) names << QString::fromUtf8(SDL_GetAudioDeviceName(i, 0));
    return names;
}

void AudioEngine::pumpSilently(int frames)
{
    if (m_device || frames <= 0) return;
    std::vector<float> nowhere(size_t(frames) * 2);
    fill(nowhere.data(), frames);
}

void AudioEngine::setMonitorVolume(float v)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_volume = v;
}

void AudioEngine::callback(void *self, uint8_t *stream, int bytes)
{
    static_cast<AudioEngine *>(self)->fill(reinterpret_cast<float *>(stream),
                                           bytes / int(2 * sizeof(float)));
}

void AudioEngine::fill(float *out, int frames)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_player.render(out, frames);
    for (int i = 0; i < frames; ++i) {
        float &l = out[2 * i], &r = out[2 * i + 1];
        m_peakL = std::max(m_peakL, std::abs(l));
        m_peakR = std::max(m_peakR, std::abs(r));
        m_ring[m_ringPos] = (l + r) * 0.5f;
        m_ringPos = (m_ringPos + 1) % kRingFrames;
        l *= m_volume;
        r *= m_volume;
    }
}

std::vector<float> AudioEngine::recentOutput(int frames)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<float> v(size_t(std::min<int>(frames, int(kRingFrames))));
    for (size_t i = 0; i < v.size(); ++i)
        v[i] = m_ring[(m_ringPos + kRingFrames - v.size() + i) % kRingFrames];
    return v;
}

void AudioEngine::takeMasterPeaks(float &left, float &right)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    left = std::exchange(m_peakL, 0.0f);
    right = std::exchange(m_peakR, 0.0f);
}
