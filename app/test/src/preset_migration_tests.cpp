// Optional smoke test for a real preset folder (used when verifying a
// TONE3000 -> IceCrystal migration). Skips unless ICECRYSTAL_PRESET_DIR is
// set, so normal CI is unaffected.

#include "PresetManager.h"
#include "PresetFile.h"

#include <gtest/gtest.h>

#include <cstdio>

TEST (PresetMigration, ListsPresetsInEnvDir)
{
  const auto dir = juce::SystemStats::getEnvironmentVariable ("ICECRYSTAL_PRESET_DIR", {});
  if (dir.isEmpty())
    GTEST_SKIP() << "set ICECRYSTAL_PRESET_DIR to a preset folder";

  const juce::File root (dir);
  ASSERT_TRUE (root.isDirectory()) << dir;

  for (const auto& f : root.findChildFiles (juce::File::findFiles, false, "*.t3kpreset"))
  {
    const auto header = t3k::presetfile::readHeader (f);
    std::printf ("  file %s valid=%d legacy=%d id=%s name=%s\n",
                 f.getFileName().toRawUTF8(), header.valid ? 1 : 0, header.legacy ? 1 : 0,
                 header.id.toRawUTF8(), header.name.toRawUTF8());
  }

  PresetManager manager (root, juce::File());
  const auto presets = manager.list();
  for (const auto& p : presets)
    std::printf ("  %s%s\n", p.factory ? "factory: " : "user: ", p.name.toRawUTF8());

  EXPECT_GE (presets.size(), 1u);
}
