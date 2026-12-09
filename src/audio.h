// 8-bit 音效 + 背景音樂合成器（Windows / Android 共用）
#pragma once
#include <vector>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <utility>
#include <algorithm>

struct Track { int bpm, steps; const signed char* lead; const signed char* bass; const char* drums; };
// 0 = 休止，-1 = 延續上一個音
#define H -1
static const signed char T0_LEAD[64] = {   // 海灘（C 大調，輕快）
    76,H,79,H, 81,H,79,H, 76,H,74,H, 72,H,H,H,   74,H,76,H, 79,H,76,H, 74,H,H,H, 72,H,H,H,
    69,H,72,H, 74,H,76,H, 79,H,76,H, 74,H,72,H,   74,H,H,H, 76,H,74,H, 72,H,H,H, 0,0,0,0 };
static const signed char T0_BASS[64] = {
    48,H,H,H, 48,H,H,H, 43,H,H,H, 43,H,H,H,   41,H,H,H, 41,H,H,H, 43,H,H,H, 43,H,H,H,
    45,H,H,H, 45,H,H,H, 41,H,H,H, 41,H,H,H,   43,H,H,H, 43,H,H,H, 48,H,H,H, 48,H,H,H };
static const char T0_DRUM[] = "k.h.s.h.k.h.s.h.k.h.s.h.k.h.s.h.k.h.s.h.k.h.s.h.k.h.s.h.k.h.s.hh";
static const signed char T1_LEAD[32] = {   // 挑戰（A 小調，快）
    69,72,76,72, 79,76,72,76, 74,H,72,H, 71,H,69,H,   69,72,76,81, 79,H,76,H, 74,76,74,72, 71,H,H,H };
static const signed char T1_BASS[32] = {
    45,0,57,0, 45,0,57,0, 41,0,53,0, 41,0,53,0,   43,0,55,0, 43,0,55,0, 40,0,52,0, 40,0,52,0 };
static const char T1_DRUM[] = "k.h.s.h.k.k.s.h.k.h.s.h.k.k.s.ss";
static const signed char T2_LEAD[32] = {   // 夜晚（慢）
    76,H,H,H, 74,H,72,H, 74,H,H,H, 67,H,H,H,   69,H,H,H, 72,H,74,H, 72,H,H,H, 0,0,0,0 };
static const signed char T2_BASS[32] = {
    48,H,H,H, H,H,H,H, 43,H,H,H, H,H,H,H,   45,H,H,H, H,H,H,H, 41,H,H,H, H,H,H,H };
static const char T2_DRUM[] = "h.......h.......h.......h...h...";
static const signed char T3_LEAD[64] = {   // 聖誕（Jingle Bells，1857 年，公有領域）
    76,H,76,H, 76,H,H,H,  76,H,76,H, 76,H,H,H,  76,H,79,H, 72,H,H,74,  76,H,H,H, H,H,0,0,
    77,H,77,H, 77,H,H,77, 77,H,76,H, 76,H,76,76, 76,H,74,H, 74,H,76,H,  74,H,H,H, 79,H,H,H };
static const signed char T3_BASS[64] = {
    48,H,H,H, 55,H,H,H,  48,H,H,H, 55,H,H,H,  48,H,H,H, 55,H,H,H,  48,H,H,H, 52,H,H,H,
    41,H,H,H, 48,H,H,H,  48,H,H,H, 55,H,H,H,  43,H,H,H, 50,H,H,H,  43,H,H,H, 47,H,H,H };
static const char T3_DRUM[] = "k.hhs.hhk.hhs.hhk.hhs.hhk.hhs.hhk.hhs.hhk.hhs.hhk.hhs.hhk.hhs.hh";
#undef H
static const Track TRACKS[4] = {
    { 112, 64, T0_LEAD, T0_BASS, T0_DRUM }, { 150, 32, T1_LEAD, T1_BASS, T1_DRUM }, { 80, 32, T2_LEAD, T2_BASS, T2_DRUM }, { 132, 64, T3_LEAD, T3_BASS, T3_DRUM } };

struct Synth {
    int sr = 48000;
    std::vector<float> sfx[5];
    struct Voice { int s; size_t pos; };
    Voice voices[10]; int nv = 0;
    int cur = -2; double pos = 0; int lastStep = -1;
    float phL = 0, phB = 0, fL = 0, fB = 0, ampL = 0, ampB = 0, kickPh = 0, drumEnv = 0, lp = 0;
    int drumType = 0; uint32_t noise = 12345;
    float fade = 0;

    static float Mtof(int m) { return 440.f * powf(2.f, (m - 69) / 12.f); }
    void MakeSfx(std::vector<float>& out, std::initializer_list<std::pair<float, int>> notes, float vol) {
        out.clear();
        for (auto& n : notes) {
            int len = sr * n.second / 1000;
            for (int i = 0; i < len; i++) {
                float env = 1.f - (float)i / len, ph = fmodf(i * n.first / sr, 1.f);
                out.push_back((ph < 0.5f ? 1.f : -1.f) * env * vol);
            }
        }
    }
    void Init(int rate) {
        sr = rate > 0 ? rate : 48000;
        MakeSfx(sfx[0], { {988, 70}, {1319, 160} }, 0.18f);                        // 錢
        MakeSfx(sfx[1], { {523, 70}, {659, 70}, {784, 70}, {1047, 180} }, 0.16f);   // 升級
        MakeSfx(sfx[2], { {196, 90}, {147, 140} }, 0.15f);                         // 錯誤
        MakeSfx(sfx[3], { {1568, 35} }, 0.09f);                                    // 撿起
        sfx[4].clear();                                                            // 落水
        float y = 0; uint32_t n = 777; int len = sr * 220 / 1000;
        for (int i = 0; i < len; i++) { n = n * 1664525u + 1013904223u; float w = ((n >> 9) & 0xFFFF) / 32768.f - 1.f; y = y * 0.85f + w * 0.15f; sfx[4].push_back(y * 0.5f * (1.f - (float)i / len)); }
        nv = 0;
    }
    void Play(int k) { if (k >= 0 && k < 5 && nv < 10) voices[nv++] = { k, 0 }; }
    float Noise() { noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5; return (noise & 0xFFFF) / 32768.f - 1.f; }
    void Render(float* out, int frames, int track, bool musicOn, bool sfxOn) {
        if (track != cur) { cur = track; pos = 0; lastStep = -1; ampL = ampB = drumEnv = 0; fade = 0; }
        const Track* T = (track >= 0 && track < 4) ? &TRACKS[track] : nullptr;
        double stepLen = T ? sr * 60.0 / T->bpm / 4.0 : 1;
        float dL = expf(-3.5f / sr), dB = expf(-1.2f / sr), dK = expf(-16.f / sr), dS = expf(-20.f / sr), dH = expf(-45.f / sr);
        float fadeStep = 1.f / (sr * 0.4f);
        for (int i = 0; i < frames; i++) {
            float m = 0;
            if (T) {
                int step = (int)(pos / stepLen) % T->steps;
                if (step != lastStep) {
                    lastStep = step;
                    int n = T->lead[step]; if (n > 0) { fL = Mtof(n); ampL = 1; } else if (n == 0) ampL *= 0.3f;
                    int b = T->bass[step]; if (b > 0) { fB = Mtof(b); ampB = 1; } else if (b == 0) ampB *= 0.3f;
                    char d = T->drums[step];
                    if (d == 'k') { drumType = 1; drumEnv = 1; kickPh = 0; } else if (d == 's') { drumType = 2; drumEnv = 1; } else if (d == 'h') { drumType = 3; drumEnv = 0.7f; }
                }
                phL += fL / sr; if (phL >= 1) phL -= 1;
                phB += fB / sr; if (phB >= 1) phB -= 1;
                float l = (phL < 0.25f ? 1.f : -1.f) * ampL * 0.07f;
                float b = (4.f * fabsf(phB - 0.5f) - 1.f) * ampB * 0.14f;
                float d = 0;
                if (drumType == 1) { kickPh += (45.f + 90.f * drumEnv) / sr; d = sinf(6.2831853f * kickPh) * drumEnv * 0.28f; drumEnv *= dK; }
                else if (drumType == 2) { d = Noise() * drumEnv * 0.07f; drumEnv *= dS; }
                else if (drumType == 3) { d = Noise() * drumEnv * 0.03f; drumEnv *= dH; }
                ampL *= dL; ampB *= dB;
                m = l + b + d;
                pos += 1;
            }
            fade = musicOn ? std::min(1.f, fade + fadeStep) : std::max(0.f, fade - fadeStep);
            lp = lp * 0.6f + m * 0.4f;   // 稍微柔和一點
            out[i] = lp * fade;
        }
        for (int v = 0; v < nv;) {
            Voice& vo = voices[v];
            const std::vector<float>& s = sfx[vo.s];
            if (sfxOn) for (int i = 0; i < frames && vo.pos < s.size(); i++) out[i] += s[vo.pos++];
            else vo.pos = s.size();
            if (vo.pos >= s.size()) voices[v] = voices[--nv]; else v++;
        }
        for (int i = 0; i < frames; i++) out[i] = out[i] > 1.f ? 1.f : (out[i] < -1.f ? -1.f : out[i]);
    }
};
