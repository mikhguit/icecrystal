// A host of NeuralAmpModelerCore that runs A2 models on this repository's
// engine: one call to install(), and get_dsp() does the rest.
//
//   a2_host capture.nam
//
// Renders a second of audio through each model of the capture three times:
// with core's own A2 implementation, with the engine installed, and with it
// uninstalled again. The engine must agree with core, and uninstalling must
// give core's output back exactly.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <vector>

#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

#include "a2_engine_install.h"

namespace
{
constexpr int kBlock = 480;
constexpr double kLimitDb = -100.0;

std::vector<NAM_SAMPLE> render(const char* path, const double size)
{
  auto model = nam::get_dsp(std::filesystem::path(path));
  if (auto* slimmable = dynamic_cast<nam::SlimmableModel*>(model.get()))
    slimmable->SetSlimmableSize(size); // A2-Lite below 0.5, A2-Full above
  model->Reset(48000.0, kBlock);
  model->prewarm();

  std::vector<NAM_SAMPLE> input(48000), output(input.size());
  for (size_t i = 0; i < input.size(); i++)
    input[i] = static_cast<NAM_SAMPLE>(0.5 * std::sin(0.0131 * static_cast<double>(i)));
  for (size_t at = 0; at < input.size(); at += kBlock)
  {
    NAM_SAMPLE* in[1] = {input.data() + at};
    NAM_SAMPLE* out[1] = {output.data() + at};
    model->process(in, out, kBlock);
  }
  return output;
}
} // namespace

int main(int argc, char** argv)
{
  if (argc != 2)
  {
    std::fprintf(stderr, "usage: %s capture.nam\n", argv[0]);
    return 2;
  }

  int failed = 0;
  for (const double size : {0.0, 1.0})
  {
    const auto core = render(argv[1], size);
    nam_a2_engine::install();
    const auto engine = render(argv[1], size);
    nam_a2_engine::uninstall();
    const bool restored = render(argv[1], size) == core;

    double error = 0.0, energy = 0.0;
    for (size_t i = 0; i < core.size(); i++)
    {
      error += (engine[i] - core[i]) * (engine[i] - core[i]);
      energy += core[i] * core[i];
    }
    const double esr = 10.0 * std::log10(error / energy);
    const bool ok = (error == 0.0 || esr < kLimitDb) && restored;
    failed += ok ? 0 : 1;
    if (error == 0.0)
      std::printf("%s: the engine's output is identical to core's", size == 0.0 ? "A2-Lite" : "A2-Full");
    else
      std::printf("%s: the engine agrees with core to %.1f dB", size == 0.0 ? "A2-Lite" : "A2-Full", esr);
    std::printf("; uninstalling %s   %s\n", restored ? "restores core's" : "does NOT restore core's", ok ? "ok" : "FAILED");
  }
  return failed ? 1 : 0;
}
