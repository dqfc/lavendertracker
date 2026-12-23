#include "sample_ops.h"

#include <algorithm>
#include <cmath>

namespace SampleOps {

static int16_t toPcm(double v)
{
    return int16_t(std::lround(std::clamp(v, -1.0, 1.0) * 32767));
}

SampleDataPtr make(std::vector<int16_t> pcm, int channels)
{
    auto d = std::make_shared<SampleData>();
    d->pcm = std::move(pcm);
    d->channels = channels;
    return d;
}

SampleDataPtr fromFloats(const std::vector<double> &mono, double wantedPeak)
{
    double scale = 1;
    if (wantedPeak > 0) {
        double top = 1e-9;
        for (double v : mono) top = std::max(top, std::abs(v));
        scale = wantedPeak / top;
    }
    std::vector<int16_t> pcm(mono.size());
    for (size_t i = 0; i < mono.size(); ++i) pcm[i] = toPcm(mono[i] * scale);
    return make(std::move(pcm), 1);
}

static std::vector<int16_t>::const_iterator at(const SampleData &s, int frame)
{
    return s.pcm.begin() + std::ptrdiff_t(frame) * s.channels;
}

SampleDataPtr crop(const SampleData &s, int from, int to)
{
    return make({at(s, from), at(s, to)}, s.channels);
}

SampleDataPtr remove(const SampleData &s, int from, int to)
{
    std::vector<int16_t> out(s.pcm.begin(), at(s, from));
    out.insert(out.end(), at(s, to), s.pcm.end());
    return make(std::move(out), s.channels);
}

SampleDataPtr insert(const SampleData &s, int where, const SampleData &what)
{
    std::vector<int16_t> out(s.pcm.begin(), at(s, where));
    for (int i = 0; i < what.frames(); ++i)
        for (int c = 0; c < s.channels; ++c)
            out.push_back(what.pcm[size_t(i) * size_t(what.channels) + size_t(std::min(c, what.channels - 1))]);
    out.insert(out.end(), at(s, where), s.pcm.end());
    return make(std::move(out), s.channels);
}

SampleDataPtr gain(const SampleData &s, int from, int to, double g0, double g1)
{
    std::vector<int16_t> out = s.pcm;
    const double span = std::max(1, to - from - 1);
    for (int i = from; i < to; ++i) {
        const double g = g0 + (g1 - g0) * (i - from) / span;
        for (int c = 0; c < s.channels; ++c) {
            int16_t &v = out[size_t(i) * size_t(s.channels) + size_t(c)];
            v = int16_t(std::clamp(std::lround(v * g), -32768L, 32767L));
        }
    }
    return make(std::move(out), s.channels);
}

SampleDataPtr silence(const SampleData &s, int from, int to) { return gain(s, from, to, 0, 0); }

SampleDataPtr reverse(const SampleData &s, int from, int to)
{
    std::vector<int16_t> out = s.pcm;
    for (int i = from, j = to - 1; i < j; ++i, --j)
        for (int c = 0; c < s.channels; ++c)
            std::swap(out[size_t(i) * size_t(s.channels) + size_t(c)],
                      out[size_t(j) * size_t(s.channels) + size_t(c)]);
    return make(std::move(out), s.channels);
}

double peak(const SampleData &s, int from, int to)
{
    int top = 0;
    for (auto it = at(s, from); it != at(s, to); ++it) top = std::max(top, std::abs(int(*it)));
    return top / 32767.0;
}

SampleDataPtr normalize(const SampleData &s, int from, int to)
{
    const double p = peak(s, from, to);
    if (p <= 0) return make(s.pcm, s.channels);
    return gain(s, from, to, 1 / p, 1 / p);
}

SampleDataPtr toMono(const SampleData &s)
{
    if (s.channels == 1) return make(s.pcm, 1);
    std::vector<int16_t> out(size_t(s.frames()));
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = int16_t((int(s.pcm[2 * i]) + int(s.pcm[2 * i + 1])) / 2);
    return make(std::move(out), 1);
}

SampleDataPtr removeDcOffset(const SampleData &s)
{
    std::vector<int16_t> out = s.pcm;
    for (int c = 0; c < s.channels; ++c) {
        double sum = 0;
        for (size_t i = size_t(c); i < out.size(); i += size_t(s.channels)) sum += out[i];
        const long mean = std::lround(sum / std::max(1, s.frames()));
        for (size_t i = size_t(c); i < out.size(); i += size_t(s.channels))
            out[i] = int16_t(std::clamp(out[i] - mean, -32768L, 32767L));
    }
    return make(std::move(out), s.channels);
}

SampleDataPtr crossfadeLoop(const SampleData &s, const Loop &loop, int length)
{
    std::vector<int16_t> out = s.pcm;
    length = std::min({length, loop.start, loop.end - loop.start});
    for (int i = 0; i < length; ++i) {
        const double t = double(i + 1) / length;
        // Equal-power curves keep the loudness steady through the blend.
        const double a = std::cos(t * M_PI / 2), b = std::sin(t * M_PI / 2);
        for (int c = 0; c < s.channels; ++c) {
            const size_t tail = size_t(loop.end - length + i) * size_t(s.channels) + size_t(c);
            const size_t lead = size_t(loop.start - length + i) * size_t(s.channels) + size_t(c);
            out[tail] = int16_t(std::clamp(std::lround(s.pcm[tail] * a + s.pcm[lead] * b), -32768L, 32767L));
        }
    }
    return make(std::move(out), s.channels);
}

int nearestZeroCrossing(const SampleData &s, int frame, int reach)
{
    const int n = s.frames();
    const auto value = [&](int i) { return int(s.pcm[size_t(i) * size_t(s.channels)]); };
    // Only upward crossings, so that two snapped points also match in slope.
    const auto crosses = [&](int i) { return i > 0 && i < n && value(i - 1) < 0 && value(i) >= 0; };
    for (int d = 0; d <= reach; ++d) {
        if (crosses(frame - d)) return frame - d;
        if (crosses(frame + d)) return frame + d;
    }
    return frame;
}

double detectPitch(const SampleData &s, int rate)
{
    // YIN: find the shortest shift at which the wave lines up with itself.
    const int n = s.frames();
    const int window = std::min(4096, n / 3);
    if (window < 256) return 0;
    // Skip the attack, which is often noisy.
    const int start = std::min(n / 8, n - 2 * window - 1);
    std::vector<double> x(size_t(2 * window));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = s.pcm[(size_t(start) + i) * size_t(s.channels)] / 32768.0;
    const int minLag = std::max(2, rate / 4000), maxLag = std::min(window - 1, rate / 30);
    std::vector<double> diff(size_t(maxLag + 1), 1.0);
    double running = 0;
    for (int lag = 1; lag <= maxLag; ++lag) {
        double sum = 0;
        for (int i = 0; i < window; ++i) {
            const double d = x[size_t(i)] - x[size_t(i + lag)];
            sum += d * d;
        }
        running += sum;
        diff[size_t(lag)] = running > 0 ? sum * lag / running : 1;
    }
    for (int lag = minLag; lag < maxLag; ++lag) {
        if (diff[size_t(lag)] > 0.15) continue;
        while (lag + 1 < maxLag && diff[size_t(lag + 1)] < diff[size_t(lag)]) ++lag;
        const double a = diff[size_t(lag - 1)], b = diff[size_t(lag)], c = diff[size_t(lag + 1)];
        const double bend = a - 2 * b + c;
        const double shift = bend != 0 ? 0.5 * (a - c) / bend : 0;
        return rate / (lag + shift);
    }
    return 0;
}

} // namespace SampleOps
