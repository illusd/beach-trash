// 把 C++ 版合成器的背景音樂和音效輸出成 WAV（給 Roblox 上傳用）
// 用法：g++ -O2 -std=c++17 tools/roblox_audio.cpp -o /tmp/ra && /tmp/ra roblox/audio
#include <cstdio>
#include <cstdint>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
typedef uint32_t u32;
#include "../src/audio.h"
static void WriteWav(const std::string& path, const std::vector<float>& s, int sr) {
    FILE* f = fopen(path.c_str(), "wb"); if (!f) { perror(path.c_str()); return; }
    uint32_t data = (uint32_t)s.size() * 2, riff = 36 + data, fmt = 16, rate = sr, br = sr * 2; uint16_t pcm = 1, ch = 1, ba = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    for (float v : s) { int16_t q = (int16_t)lroundf(std::max(-1.f, std::min(1.f, v)) * 32767); fwrite(&q, 2, 1, f); }
    fclose(f);
}
int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : ".";
    const int SR = 48000;
    for (int t = 0; t < 4; t++) {
        Synth s; s.Init(SR);
        double stepLen = SR * 60.0 / TRACKS[t].bpm / 4.0;
        int loop = (int)llround(stepLen * TRACKS[t].steps);
        std::vector<float> warm(loop); s.Render(warm.data(), loop, t, true, false);   // 第一圈讓淡入結束
        int loops = loop < SR * 10 ? 4 : 2;
        std::vector<float> out((size_t)loop * loops); s.Render(out.data(), (int)out.size(), t, true, false);
        WriteWav(dir + "/music" + std::to_string(t) + ".wav", out, SR);
        printf("music%d %.2fs (%d loops)\n", t, out.size() / (double)SR, loops);
    }
    Synth s; s.Init(SR);
    for (int k = 0; k < 5; k++) {
        std::vector<float> o = s.sfx[k];
        // 跟遊戲一樣經過最後的限幅
        for (auto& v : o) v = std::max(-1.f, std::min(1.f, v));
        o.resize(o.size() + SR / 50, 0.f);
        WriteWav(dir + "/sfx" + std::to_string(k) + ".wav", o, SR);
        printf("sfx%d %.3fs\n", k, o.size() / (double)SR);
    }
}
