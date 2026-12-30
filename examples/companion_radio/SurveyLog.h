#pragma once

// Saved site survey readings and settings, in flash: a header, then fixed-size records in the order taken, read back
// one at a time so the log costs no RAM. Main loop only.

#if defined(FARSCAPE_WEB)

#include <FS.h>
#include <helpers/SiteSurvey.h>

class SurveyLog {
public:
  static constexpr unsigned kMaxPoints = 250;  // 40 KB

  void begin(fs::FS* fs, SiteSurvey& survey);  // loads the settings
  unsigned count() const { return _count; }    // records, deleted ones included
  uint32_t epoch() const { return _epoch; }    // changes when saved records change, rather than when one is added
  bool isFull() const;
  bool append(const SiteSurvey::Point& p);
  bool read(unsigned index, SiteSurvey::Point& p) const;
  bool rewrite(unsigned index, const SiteSurvey::Point& p);
  bool clear();
  bool saveSettings(const SiteSurvey& survey);

private:
  bool writeAt(size_t offset, const void* data, size_t len);
  bool create(const SiteSurvey& survey);

  fs::FS* _fs = nullptr;
  SiteSurvey* _survey = nullptr;
  unsigned _count = 0;
  uint32_t _epoch = 0;
};

extern SurveyLog survey_log;

#endif
