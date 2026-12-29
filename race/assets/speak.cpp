// Speaks lines of text with sherpa-onnx, for make_codriver.py (which builds it; nothing of it is in the game).
//   speak FOLDER kokoro|piper    FOLDER: as ../number_please/tools/fetch_tts.sh --kokoro leaves external/tts
// Each line of input is "voice speed text"; each answer is two 32-bit integers, the sample rate and how many samples, then the samples as floats.
#include "sherpa-onnx/c-api/c-api.h"
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  const std::string engine = argv[2], root = argv[1];
  const std::string k = root + "/kokoro-multi-lang-v1_0/", p = root + "/vits-piper-en_US-libritts_r-medium/";
  const std::string km = k + "model.onnx", kv = k + "voices.bin", kt = k + "tokens.txt", kd = k + "espeak-ng-data", kx = k + "dict", kl = k + "lexicon-gb-en.txt";
  const std::string pm = p + "en_US-libritts_r-medium.onnx", pt = p + "tokens.txt", pd = p + "espeak-ng-data";
  SherpaOnnxOfflineTtsConfig c{};
  if (engine == "kokoro") {
    c.model.kokoro.model = km.c_str(); c.model.kokoro.voices = kv.c_str(); c.model.kokoro.tokens = kt.c_str();
    c.model.kokoro.data_dir = kd.c_str(); c.model.kokoro.dict_dir = kx.c_str(); c.model.kokoro.lexicon = kl.c_str();
    c.model.kokoro.length_scale = 1.f;
  } else {
    c.model.vits.model = pm.c_str(); c.model.vits.tokens = pt.c_str(); c.model.vits.data_dir = pd.c_str();
    c.model.vits.noise_scale = 0.4f; c.model.vits.noise_scale_w = 0.2f; c.model.vits.length_scale = 1.f;  // (its own are 0.667 and 0.8: calls are read evenly, a prior; not what is shipped)
  }
  c.model.num_threads = 4;
  c.model.provider = "cpu";
  c.max_num_sentences = 1;
  const SherpaOnnxOfflineTts* tts = SherpaOnnxCreateOfflineTts(&c);
  if (!tts) return 1;
  for (std::string line; std::getline(std::cin, line);) {
    std::istringstream in(line);
    int voice = 0;
    float speed = 1.f;
    std::string text;
    in >> voice >> speed;
    std::getline(in >> std::ws, text);
    const SherpaOnnxGeneratedAudio* a = SherpaOnnxOfflineTtsGenerate(tts, text.c_str(), voice, speed);
    const int32_t head[2] = {a ? a->sample_rate : 0, a ? a->n : 0};
    std::fwrite(head, 4, 2, stdout);
    if (a) { std::fwrite(a->samples, 4, size_t(a->n), stdout); SherpaOnnxDestroyOfflineTtsGeneratedAudio(a); }
    std::fflush(stdout);
  }
  SherpaOnnxDestroyOfflineTts(tts);
}
