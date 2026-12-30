#pragma once

// The site survey page on OLED, LCD and e-ink screens (companion-new).

#include <helpers/BaseChatMesh.h>
#include <helpers/SiteSurvey.h>
#include "DisplayDriver.h"

namespace survey_ui {

// "6>-3 5/5": SNR at the repeater > SNR here, in dB, then pings answered
inline void formatLink(char* out, size_t size, const SiteSurvey::Node& n) {
  char snr[12];
  if (n.outAvg == SiteSurvey::kNoSnr) strcpy(snr, "--");
  else snprintf(snr, sizeof(snr), "%d>%d", (int)lroundf(n.outAvg / 4.0f), (int)lroundf(n.inAvg / 4.0f));
  if (n.sent) snprintf(out, size, "%s %u/%u", snr, n.got, n.sent);
  else snprintf(out, size, "%s", snr);
}

inline void nodeName(char* out, size_t size, BaseChatMesh& mesh, const SiteSurvey::Node& n) {
  const ContactInfo* c = mesh.lookupContactByPubKey(n.key, SiteSurvey::kKeySize);
  if (c) snprintf(out, size, "%s", c->name);
  else snprintf(out, size, "%02X%02X%02X%02X", n.key[0], n.key[1], n.key[2], n.key[3]);
}

inline void formatStatus(char* out, size_t size) {
  if (survey.phase() == SiteSurvey::Discovering) snprintf(out, size, "Searching...");
  else if (survey.phase() == SiteSurvey::Pinging) snprintf(out, size, "Ping %u of %u", survey.pingsDone(), survey.pingsTotal());
  else if (survey.hasPoint) snprintf(out, size, "#%u %s", survey.saved, SiteSurvey::gradeName(SiteSurvey::grade(survey.point)));
  else snprintf(out, size, "%u readings", survey.saved);
}

// Draws below the title bar and page dots. Returns how long until the next refresh.
inline int draw(DisplayDriver& d, BaseChatMesh& mesh, int noise, const char* press) {
  constexpr int kTop = 20, kRow = 11;
  const int rows = (d.height() - kTop) / kRow;
  char line[48], name[40], shown[40];
  d.setTextSize(1);
  d.setColor(UIColor::primary_txt);
  formatStatus(line, sizeof(line));
  d.drawTextLeftAlign(0, kTop, line);
  snprintf(line, sizeof(line), survey.autoSecs ? "Auto %d" : "NF %d", survey.autoSecs ? survey.autoSecs : noise);
  d.drawTextRightAlign(d.width() - 1, kTop, line);

  if (!survey.active() && survey.error[0]) {
    d.setColor(UIColor::warning_txt);
    d.setCursor(0, kTop + kRow);
    d.printWordWrap(survey.error, d.width());
  } else if (survey.active() || survey.hasPoint) {
    const auto& p = survey.point;
    for (int i = 0; i < p.nodeCount && i + 1 < rows; ++i) {
      const int y = kTop + (i + 1) * kRow;
      formatLink(line, sizeof(line), p.nodes[i]);
      const int width = d.getTextWidth(line);
      nodeName(name, sizeof(name), mesh, p.nodes[i]);
      d.translateUTF8ToBlocks(shown, name, sizeof(shown));
      d.drawTextEllipsized(0, y, d.width() - width - 4, shown);
      d.drawTextRightAlign(d.width() - 1, y, line);
    }
    if (!p.nodeCount && !survey.active()) d.drawTextCentered(d.width() / 2, kTop + 2 * kRow, "No repeaters heard");
    if (!survey.active() && p.nodeCount + 2 < rows) {
      snprintf(line, sizeof(line), "%s: measure", press);
      d.drawTextCentered(d.width() / 2, kTop + (rows - 1) * kRow, line);
    }
  } else {
    d.drawTextCentered(d.width() / 2, kTop + 3 * kRow / 2, "Site survey");
    snprintf(line, sizeof(line), "%s: measure", press);
    d.drawTextCentered(d.width() / 2, kTop + 3 * kRow, line);
  }
  if (d.isEink()) return survey.active() ? 5000 : 10000;
  return survey.active() ? 500 : 2000;
}

}  // namespace survey_ui
