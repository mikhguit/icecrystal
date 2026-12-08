#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace wav
{

inline void put16 (std::vector<uint8_t>& b, uint16_t v)
{
  b.push_back ((uint8_t) (v & 0xff));
  b.push_back ((uint8_t) ((v >> 8) & 0xff));
}

inline void put32 (std::vector<uint8_t>& b, uint32_t v)
{
  b.push_back ((uint8_t) (v & 0xff));
  b.push_back ((uint8_t) ((v >> 8) & 0xff));
  b.push_back ((uint8_t) ((v >> 16) & 0xff));
  b.push_back ((uint8_t) ((v >> 24) & 0xff));
}

inline uint16_t get16 (const uint8_t* p)
{
  return (uint16_t) (p[0] | (p[1] << 8));
}
inline uint32_t get32 (const uint8_t* p)
{
  return (uint32_t) (p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

/// Writes interleaved 16-bit PCM. Channels must all have the same length.
inline bool write16 (const std::string& path, const std::vector<std::vector<float>>& channels, int sampleRate)
{
  if (channels.empty())
    return false;

  const int nch = (int) channels.size();
  const size_t frames = channels[0].size();
  const uint32_t dataBytes = (uint32_t) (frames * (size_t) nch * 2);

  std::vector<uint8_t> header;
  header.reserve (44);
  header.insert (header.end(), { 'R', 'I', 'F', 'F' });
  put32 (header, 36 + dataBytes);
  header.insert (header.end(), { 'W', 'A', 'V', 'E' });
  header.insert (header.end(), { 'f', 'm', 't', ' ' });
  put32 (header, 16);
  put16 (header, 1);
  put16 (header, (uint16_t) nch);
  put32 (header, (uint32_t) sampleRate);
  put32 (header, (uint32_t) (sampleRate * nch * 2));
  put16 (header, (uint16_t) (nch * 2));
  put16 (header, 16);
  header.insert (header.end(), { 'd', 'a', 't', 'a' });
  put32 (header, dataBytes);

  FILE* f = std::fopen (path.c_str(), "wb");
  if (f == nullptr)
    return false;
  std::fwrite (header.data(), 1, header.size(), f);

  std::vector<int16_t> interleaved (frames * (size_t) nch);
  for (size_t i = 0; i < frames; ++i)
  {
    for (int ch = 0; ch < nch; ++ch)
    {
      float v = channels[(size_t) ch][i];
      v = std::max (-1.0f, std::min (1.0f, v));
      interleaved[i * (size_t) nch + (size_t) ch] = (int16_t) std::lround (v * 32767.0f);
    }
  }
  std::fwrite (interleaved.data(), sizeof (int16_t), interleaved.size(), f);
  std::fclose (f);
  return true;
}

} // namespace wav
