// The adapter against NeuralAmpModelerCore's own A2 implementation.
//
//   adapter_test capture.nam lite.namb full.namb di.raw
//
// capture.nam holds the A2-Lite and A2-Full models of one capture; the .namb
// files are the same two models. Each model runs through core (from the .nam)
// and through the adapter (weights from the .namb) on the same audio, in
// blocks smaller and larger than the engine's own, and the two must agree.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

#include "a2_engine_dsp.h"
extern "C" {
#include "namb_reader.h"
}

namespace
{
constexpr double kLimitDb = -100.0;

std::vector<char> read_file(const char* path)
{
  std::ifstream f(path, std::ios::binary);
  if (!f)
  {
    std::fprintf(stderr, "cannot read %s\n", path);
    std::exit(2);
  }
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

std::vector<NAM_SAMPLE> run(nam::DSP& model, const std::vector<NAM_SAMPLE>& in, const int block)
{
  std::vector<NAM_SAMPLE> signal = in, out(in.size());
  model.Reset(48000.0, block);
  model.prewarm();
  for (size_t at = 0; at < signal.size(); at += static_cast<size_t>(block))
  {
    const int n = static_cast<int>(std::min<size_t>(static_cast<size_t>(block), signal.size() - at));
    NAM_SAMPLE* i[1] = {signal.data() + at};
    NAM_SAMPLE* o[1] = {out.data() + at};
    model.process(i, o, n);
  }
  return out;
}
} // namespace

int main(int argc, char** argv)
{
  if (argc != 5)
  {
    std::fprintf(stderr, "usage: %s capture.nam lite.namb full.namb di.raw\n", argv[0]);
    return 2;
  }
  const std::vector<char> raw = read_file(argv[4]);
  std::vector<NAM_SAMPLE> di(raw.size() / sizeof(float));
  for (size_t i = 0; i < di.size(); i++)
  {
    float x;
    std::memcpy(&x, raw.data() + i * sizeof(float), sizeof x);
    di[i] = x;
  }

  int failed = 0;
  for (int which = 0; which < 2; which++)
  {
    const char* name = which == 0 ? "A2-Lite" : "A2-Full";
    auto core = nam::get_dsp(std::filesystem::path(argv[1]));
    auto* slimmable = dynamic_cast<nam::SlimmableModel*>(core.get());
    if (slimmable == nullptr)
    {
      std::fprintf(stderr, "%s: not a container of A2 models\n", argv[1]);
      return 2;
    }
    slimmable->SetSlimmableSize(which == 0 ? 0.0 : 1.0);

    const std::vector<char> file = read_file(argv[2 + which]);
    namb_model_t m;
    if (namb_parse(file.data(), file.size(), &m) != NAMB_OK)
    {
      std::fprintf(stderr, "%s: not a .namb file\n", argv[2 + which]);
      return 2;
    }
    auto engine = nam_a2_engine::create_dsp(which == 0 ? 3 : 8,
                                             std::vector<float>(m.weights, m.weights + m.weight_count), m.sample_rate);

    for (const int block : {1, 48, 64, 100, 512, 4096})
    {
      const std::vector<NAM_SAMPLE> want = run(*core, di, block), got = run(*engine, di, block);
      double error = 0.0, energy = 0.0;
      for (size_t i = 0; i < want.size(); i++)
      {
        error += (got[i] - want[i]) * (got[i] - want[i]);
        energy += want[i] * want[i];
      }
      const double esr = 10.0 * std::log10(error / energy);
      const bool ok = error == 0.0 || esr < kLimitDb;
      failed += ok ? 0 : 1;
      if (error == 0.0)
        std::printf("  %s, blocks of %4d: identical        ok\n", name, block);
      else
        std::printf("  %s, blocks of %4d: ESR %7.1f dB   %s\n", name, block, esr, ok ? "ok" : "FAILED");
    }
  }
  std::printf("adapter: %s (limit %.0f dB against NeuralAmpModelerCore)\n", failed ? "FAILED" : "PASS", kLimitDb);
  return failed ? 1 : 0;
}
