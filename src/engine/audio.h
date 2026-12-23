// AudioEngine: plays a Player through the sound card, using SDL2.
//
// SDL calls us on its own thread whenever it needs more sound. A mutex keeps
// that thread and the window thread apart; the window thread only ever holds it
// for a moment (to swap a song pointer or start a note).
#pragma once

#include "player.h"

#include <QString>
#include <QStringList>
#include <mutex>
#include <vector>

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    AudioEngine(const AudioEngine &) = delete;
    AudioEngine &operator=(const AudioEngine &) = delete;

    // Opens the sound card. device "" means the system default. False on
    // failure, with a readable reason in lastError().
    bool open(const QString &device, int bufferFrames);
    void close();
    bool isOpen() const { return m_device != 0; }
    QString lastError() const { return m_error; }
    static QStringList deviceNames();

    // Run something on the player with the audio thread held off.
    template <class F> auto with(F &&f) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return f(m_player);
    }

    // Without a sound card nobody asks for sound, and playback would stand still.
    // This lets the window keep it moving, silently.
    void pumpSilently(int frames);

    void setMonitorVolume(float v);            // the speaker knob; not saved in songs
    // The last moments of sound, for the oscilloscope. Newest value last.
    std::vector<float> recentOutput(int frames);
    // Peak level since the last call.
    void takeMasterPeaks(float &left, float &right);

private:
    static void callback(void *self, uint8_t *stream, int bytes);
    void fill(float *out, int frames);

    std::mutex m_mutex;
    Player m_player;
    uint32_t m_device = 0;
    bool m_sdlReady = false;
    QString m_error;
    float m_volume = 1.0f;
    float m_peakL = 0, m_peakR = 0;
    std::vector<float> m_ring;
    size_t m_ringPos = 0;
};
