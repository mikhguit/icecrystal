// The baseline: NeuralAmpModelerCore's A2 fast path, timed the way
// bench/host times the engines in this repository.
//
//   a2_fast_bench capture.nam lite|full [block...]     (default blocks: 16 32 48 64)
//
// capture.nam is an A2 capture as TONE3000 distributes it: a container with
// the A2-Lite and A2-Full models, of which this runs one. Same test signal,
// same 10 s of audio, best of 7 runs, same output as bench/host/host_bench.c,
// so the two can be read side by side.
//
// Built against a NeuralAmpModelerCore checkout with NAM_ENABLE_A2_FAST; see
// the Makefile.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include <vector>

#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

namespace
{
constexpr int kRate = 48000;
constexpr int kSeconds = 10;
constexpr int kRuns = 7;

double now()
{
  timespec ts;
  timespec_get(&ts, TIME_UTC);
  return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
}
} // namespace

int main(int argc, char** argv)
{
  if (argc < 3 || (std::strcmp(argv[2], "lite") != 0 && std::strcmp(argv[2], "full") != 0))
  {
    std::fprintf(stderr, "usage: %s capture.nam lite|full [block...]\n", argv[0]);
    return 2;
  }
  const bool lite = std::strcmp(argv[2], "lite") == 0;

  std::unique_ptr<nam::DSP> model;
  try
  {
    model = nam::get_dsp(std::filesystem::path(argv[1]));
  }
  catch (const std::exception& e)
  {
    std::fprintf(stderr, "%s: %s\n", argv[1], e.what());
    return 1;
  }
  auto* slimmable = dynamic_cast<nam::SlimmableModel*>(model.get());
  if (slimmable == nullptr)
  {
    std::fprintf(stderr, "%s: not a container of A2 models\n", argv[1]);
    return 1;
  }
  // The container's models, smallest first: A2-Lite below 0.5, A2-Full above.
  slimmable->SetSlimmableSize(lite ? 0.0 : 1.0);

  std::vector<NAM_SAMPLE> signal(static_cast<size_t>(kRate) * kSeconds);
  for (size_t i = 0; i < signal.size(); i++)
  {
    const float x = static_cast<float>(i);
    signal[i] = 0.5f * std::sin(x * 0.0131f) * (0.6f + 0.4f * std::sin(x * 0.00007f)) + 0.1f * std::sin(x * 0.37f);
  }

  static const char* default_blocks[] = {"16", "32", "48", "64"};
  const char** blocks = argc > 3 ? const_cast<const char**>(argv) + 3 : default_blocks;
  const int num_blocks = argc > 3 ? argc - 3 : 4;

  std::printf("%s, NeuralAmpModelerCore A2 fast path, %d s of audio, best of %d\n", lite ? "A2-Lite" : "A2-Full",
              kSeconds, kRuns);
  for (int b = 0; b < num_blocks; b++)
  {
    const int block = std::atoi(blocks[b]);
    if (block < 1)
      continue;
    const long n = static_cast<long>(kRate) * kSeconds / block * block;
    std::vector<NAM_SAMPLE> out(static_cast<size_t>(block));
    model->Reset(kRate, block); // also prewarms
    double best = 1e30, sum = 0.0;
    for (int run = 0; run < kRuns; run++)
    {
      const double t0 = now();
      for (long s = 0; s < n; s += block)
      {
        NAM_SAMPLE* in[1] = {signal.data() + s};
        NAM_SAMPLE* o[1] = {out.data()};
        model->process(in, o, block);
        sum += out[0];
      }
      const double t = now() - t0;
      if (t < best)
        best = t;
    }
    std::printf("  block %4d: %7.1f ns/sample  %6.3f%% of one core  (checksum %.6g)\n", block,
                best / static_cast<double>(n) * 1e9, 100.0 * best / kSeconds, sum);
  }
  return 0;
}
