// What the screen draws, as plain U8g2 drawing: Buddy's expressions
// (set_face), the plain eyes, and the bottom area under the eyes.
// face.h decides what is shown when; this file only draws.
//
// Screen 128x64, no border. Eyes are centred at x 36 and 92, y ~22,
// 32x26 when open. Under them is one bottom area (y 38-63) that only one
// thing uses at a time (BottomArea below): the talking wave, the listening
// bar, the thinking dots, a text, or the face's resting mouth (y ~40-52).
//
// Include U8g2 before this file (it uses U8g2's fonts).
#pragma once

#include <math.h>
#include <stdint.h>
#include <string.h>

// Looks the eyes can take (names match the server's set_face tool).
enum class Expr {
  Neutral, Happy, Sad, Angry, Surprised, Sleepy, Love, Wink, Cool, Dizzy, Laugh,
  Bored, Excited, Curious, Confused, Shy, Scared, Crying, Mischievous, Grumpy, Suspicious,
  Count
};
const char* const EXPR_NAMES[] = {
  "neutral", "happy", "sad", "angry", "surprised", "sleepy", "love", "wink", "cool", "dizzy", "laugh",
  "bored", "excited", "curious", "confused", "shy", "scared", "crying", "mischievous", "grumpy", "suspicious",
};

inline int exprFromName(const char* name) {
  for (int i = 0; i < (int)Expr::Count; i++) {
    const char *a = name, *b = EXPR_NAMES[i];
    while (*a && *a == *b) a++, b++;
    if (*a == *b) return i;
  }
  return -1;
}

namespace faces {

constexpr int EYE_L = 36, EYE_R = 92, EYE_Y = 22;  // eye centres
constexpr int EYE_W = 32, EYE_H = 26;              // open eye size
constexpr int MOUTH_X = 64;                        // mouths are centred here

// A small "?" drawn with lines (no font needed): top-left corner x, y.
template <class G>
void question(G& g, int x, int y) {
  g.drawLine(x, y + 2, x + 2, y);
  g.drawLine(x + 2, y, x + 5, y);
  g.drawLine(x + 5, y, x + 7, y + 2);
  g.drawLine(x + 7, y + 2, x + 7, y + 4);
  g.drawLine(x + 7, y + 4, x + 4, y + 7);
  g.drawLine(x + 4, y + 7, x + 4, y + 9);
  g.drawBox(x + 4, y + 11, 2, 2);
}

// A 4-point sparkle around (x, y).
template <class G>
void sparkle(G& g, int x, int y, int r) {
  g.drawLine(x - r, y, x + r, y);
  g.drawLine(x, y - r, x, y + r);
  g.drawPixel(x - 1, y - 1);
  g.drawPixel(x + 1, y - 1);
  g.drawPixel(x - 1, y + 1);
  g.drawPixel(x + 1, y + 1);
}

// A line two pixels thick (one below the other).
template <class G>
void thickLine(G& g, int x0, int y0, int x1, int y1) {
  g.drawLine(x0, y0, x1, y1);
  g.drawLine(x0, y0 + 1, x1, y1 + 1);
}

// ---- Mouths: one shape per expression, centred at x 64, y ~46.
// oy pushes the mouth down while it slides back in after a text.
enum class Mouth : uint8_t { None, Smile, SmallSmile, Frown, Flat, ShortFlat, O, SmallO, Open, Grin, Smirk, Wavy, Zigzag };

inline Mouth mouthOf(Expr e) {
  switch (e) {
    case Expr::Happy:       return Mouth::Smile;
    case Expr::Sad:         return Mouth::Frown;
    case Expr::Angry:       return Mouth::Flat;
    case Expr::Surprised:   return Mouth::O;
    case Expr::Love:        return Mouth::Smile;
    case Expr::Wink:        return Mouth::Smile;
    case Expr::Cool:        return Mouth::ShortFlat;
    case Expr::Dizzy:       return Mouth::Wavy;
    case Expr::Laugh:       return Mouth::Open;
    case Expr::Bored:       return Mouth::Flat;
    case Expr::Excited:     return Mouth::Grin;
    case Expr::Curious:     return Mouth::SmallO;
    case Expr::Confused:    return Mouth::Wavy;
    case Expr::Shy:         return Mouth::SmallSmile;
    case Expr::Scared:      return Mouth::Zigzag;
    case Expr::Crying:      return Mouth::Frown;
    case Expr::Mischievous: return Mouth::Smirk;
    case Expr::Grumpy:      return Mouth::Frown;
    case Expr::Suspicious:  return Mouth::ShortFlat;
    default:                return Mouth::None;  // neutral, sleepy
  }
}

template <class G>
void mouth(G& g, Expr e, uint32_t now, int oy) {
  const int x = MOUTH_X, y = 46 + oy;
  switch (mouthOf(e)) {
    case Mouth::Smile:
      g.drawCircle(x, y - 7, 8, 0x0C);  // lower half of a ring, 2 px thick
      g.drawCircle(x, y - 7, 7, 0x0C);
      break;
    case Mouth::SmallSmile:
      g.drawCircle(x, y - 4, 5, 0x0C);
      g.drawCircle(x, y - 4, 4, 0x0C);
      break;
    case Mouth::Frown: {
      const int wob = e == Expr::Crying ? (int)((now / 220) % 2) : 0;
      g.drawCircle(x, y + 6 + wob, 7, 0x03);  // upper half of a ring
      g.drawCircle(x, y + 6 + wob, 6, 0x03);
      break;
    }
    case Mouth::Flat:
      g.drawRBox(x - 10, y - 1, 20, 3, 1);
      break;
    case Mouth::ShortFlat:
      g.drawRBox(e == Expr::Suspicious ? x - 12 : x - 2, y - 1, 12, 3, 1);  // off to one side
      break;
    case Mouth::O:
      g.drawCircle(x, y, 5);
      g.drawCircle(x, y, 4);
      break;
    case Mouth::SmallO:
      g.drawCircle(x + 2, y, 3);
      g.drawCircle(x + 2, y, 2);
      break;
    case Mouth::Open: {  // laughing: an open D, bouncing with the eyes
      const int bob = (now / 130) % 2 ? -1 : 0;
      g.drawFilledEllipse(x, y - 5 + bob, 13, 9, 0x0C);
      break;
    }
    case Mouth::Grin: {
      const int bob = (int)lroundf(2 * sinf(now / 1000.0f * 9.0f));
      g.drawRBox(x - 14, y - 3 + bob, 28, 7, 3);
      break;
    }
    case Mouth::Smirk:
      thickLine(g, x - 8, y + 1, x + 4, y + 1);
      thickLine(g, x + 4, y + 1, x + 9, y - 4);
      break;
    case Mouth::Wavy: {
      const float phase = e == Expr::Dizzy ? now / 160.0f : 0;
      for (int i = 0; i < 25; i++) g.drawBox(x - 12 + i, y + (int)lroundf(2.5f * sinf(i * 0.55f + phase)) - 1, 1, 2);
      break;
    }
    case Mouth::Zigzag:
      for (int i = 0; i < 4; i++) thickLine(g, x - 12 + i * 6, y - 2 + (i % 2) * 4, x - 6 + i * 6, y - 2 + ((i + 1) % 2) * 4);
      break;
    case Mouth::None:
      break;
  }
}

// The eyes with an expression, and its mouth.
// dx, dy: where the eyes look (from the mood), blink: 1 open .. 0 shut,
// now: ms (animations), mouthIn: 1 = the face's mouth shown, 0 = hidden
// (the bottom area is used by something else), in between = sliding in.
template <class G>
void draw(G& g, Expr e, int dx, int dy, float blink, uint32_t now, float mouthIn) {
  const int cy = EYE_Y + dy;
  const int w = EYE_W, h = blink * EYE_H < 4 ? 4 : (int)(EYE_H * blink);
  const float t = now / 1000.0f;
  for (int side = 0; side < 2; side++) {
    const int cx = (side ? EYE_R : EYE_L) + dx;
    const int left = cx - w / 2, top = cy - h / 2;
    const int outer = side ? 1 : -1;  // towards the screen edge
    switch (e) {
      case Expr::Happy:
        // A smiling crescent: an eye with its lower part cut away.
        g.drawRBox(left, cy - 13, w, 26, 9);
        g.setDrawColor(0);
        g.drawDisc(cx, cy + 17, 21);
        g.setDrawColor(1);
        break;
      case Expr::Laugh: {
        // Thinner crescents, bouncing, with sparkles.
        const int bob = (now / 130) % 2 ? -1 : 0;
        g.drawRBox(left, cy - 12 + bob, w, 22, 9);
        g.setDrawColor(0);
        g.drawDisc(cx, cy + 12 + bob, 19);
        g.setDrawColor(1);
        if ((now / 220) % 2 == (uint32_t)side) sparkle(g, cx + outer * 21, cy - 11, 3);
        break;
      }
      case Expr::Sad:
      case Expr::Crying:
        g.drawRBox(left, top + 2, w, h, 8);
        g.setDrawColor(0);  // outer top corner cut: drooping
        if (side == 0) g.drawTriangle(left - 1, top, cx + 5, top, left - 1, cy + 3);
        else g.drawTriangle(left + w + 1, top, cx - 5, top, left + w + 1, cy + 3);
        g.setDrawColor(1);
        if (e == Expr::Crying) {  // tears from the inner corners
          const int tx = cx - outer * 9;
          const int drop = (int)((now / 45 + side * 7) % 16);
          g.drawDisc(tx, cy + 15 + drop, 2);
          g.drawTriangle(tx - 2, cy + 14 + drop, tx + 2, cy + 14 + drop, tx, cy + 10 + drop);
        }
        break;
      case Expr::Angry:
        g.drawRBox(left, top, w, h, 6);
        g.setDrawColor(0);  // inner top corner cut: frowning
        if (side == 0) g.drawTriangle(left + w + 1, top - 1, left - 2, top - 1, left + w + 1, cy + 4);
        else g.drawTriangle(left - 1, top - 1, left + w + 2, top - 1, left - 1, cy + 4);
        g.setDrawColor(1);
        break;
      case Expr::Grumpy:
        // Half-open eyes under flat heavy brows.
        g.drawRBox(left, cy - 3, w, 14, 5);
        g.drawRBox(left - 2, cy - 9, w + 4, 3, 1);
        break;
      case Expr::Surprised:
        g.drawDisc(cx, cy, 14);
        g.setDrawColor(0);
        g.drawDisc(cx + 4, cy - 4, 4);  // shine
        g.setDrawColor(1);
        break;
      case Expr::Scared: {
        // Wide ringed eyes with tiny pupils, trembling.
        const int shake = (now / 60) % 2 ? 1 : -1;
        g.drawRFrame(cx - 15 + shake, cy - 14, 30, 28, 11);
        g.drawRFrame(cx - 14 + shake, cy - 13, 28, 26, 10);
        g.drawDisc(cx + shake, cy, 3);
        break;
      }
      case Expr::Sleepy:
        g.drawRBox(left, cy + 3, w, 4, 2);
        if (side == 1) {  // z, Z rising
          const int z = (now / 550) % 3;
          g.drawLine(106, 13 - z * 2, 111, 13 - z * 2);
          g.drawLine(111, 13 - z * 2, 106, 18 - z * 2);
          g.drawLine(106, 18 - z * 2, 111, 18 - z * 2);
          if (z > 0) {
            g.drawLine(114, 8 - z, 120, 8 - z);
            g.drawLine(120, 8 - z, 114, 14 - z);
            g.drawLine(114, 14 - z, 120, 14 - z);
          }
        }
        break;
      case Expr::Love: {
        const int r = (now / 400) % 2 ? 7 : 6;  // a slow heartbeat
        g.drawDisc(cx - 6, cy - 4, r);
        g.drawDisc(cx + 6, cy - 4, r);
        g.drawTriangle(cx - 6 - r, cy - 2, cx + 6 + r, cy - 2, cx, cy + 7 + r);
        break;
      }
      case Expr::Wink:
        if (side == 0) {
          g.drawRBox(left, top, w, h, 9);
        } else {  // closed: a happy arc
          g.drawCircle(cx, cy + 8, 13, 0x03);
          g.drawCircle(cx, cy + 8, 12, 0x03);
          g.drawCircle(cx, cy + 8, 11, 0x03);
        }
        break;
      case Expr::Cool:
        g.drawRBox(cx - 17, cy - 8, 34, 17, 4);
        g.setDrawColor(0);  // a glint on each lens
        g.drawLine(cx - 11, cy + 4, cx - 5, cy - 4);
        g.drawLine(cx - 8, cy + 4, cx - 3, cy - 3);
        g.setDrawColor(1);
        if (side == 0) {
          g.drawBox(53, cy - 5, 22, 3);
          g.drawHLine(16, cy - 8, 96);
        }
        break;
      case Expr::Dizzy: {
        const float a = now / 140.0f;
        g.drawCircle(cx, cy, 13);
        g.drawCircle(cx, cy, 7);
        g.drawDisc(cx + (int)(9 * cosf(a)), cy + (int)(9 * sinf(a)), 3);
        break;
      }
      case Expr::Bored:
        // Heavy flat lids, only the lower half open, looking off to one side.
        g.drawRBox(left + 4, cy - 1, w - 2, 11, 4);
        g.drawBox(left + 2, cy - 4, w + 2, 3);
        break;
      case Expr::Suspicious:
        // Narrow slits looking sideways, one lid lower than the other.
        g.drawRBox(left - 4, cy - 3, w - 4, 8, 3);
        thickLine(g, left - 6, cy - 9 + (side ? 3 : 0), left + w - 6, cy - 7 + (side ? 1 : 0));
        break;
      case Expr::Excited: {
        // Big shiny eyes, bouncing, with sparkles.
        const int bob = (int)lroundf(2 * sinf(t * 9.0f));
        g.drawRBox(cx - 16, cy - 14 + bob, 32, 28, 11);
        g.setDrawColor(0);
        g.drawDisc(cx + 5, cy - 5 + bob, 4);  // shine
        g.drawBox(cx - 7, cy + 6 + bob, 2, 2);
        g.setDrawColor(1);
        if ((now / 220) % 2 == (uint32_t)side) sparkle(g, cx + outer * 22, cy - 12 + bob, 3);
        break;
      }
      case Expr::Curious:
        // One eye wider with a raised brow, a little question mark.
        if (side == 1) {
          g.drawRBox(cx - 15, cy - 14, 30, 28, 10);
          thickLine(g, cx - 12, cy - 17, cx + 10, cy - 20);
          question(g, 112, 4);
        } else {
          g.drawRBox(left + 2, cy - 8, w - 4, 17, 7);
        }
        break;
      case Expr::Confused: {
        // Eyes at different heights, a question mark.
        const int lift = side ? -4 : 3;
        g.drawRBox(left + 2, cy - 9 + lift, w - 4, 18, 7);
        if (side == 1) question(g, 112, 4);
        break;
      }
      case Expr::Shy:
        // Looking down, with blush marks on the cheeks.
        g.drawRBox(left + 2, cy - 2, w - 4, 15, 6);
        for (int i = 0; i < 3; i++) g.drawLine(cx - 8 + i * 6 + outer * 4, cy + 20, cx - 5 + i * 6 + outer * 4, cy + 16);
        break;
      case Expr::Mischievous:
        // Narrowed sly eyes (outer bottom cut).
        g.drawRBox(left, cy - 8, w, 17, 6);
        g.setDrawColor(0);
        if (side == 0) g.drawTriangle(left - 1, cy + 10, left - 1, cy - 1, cx + 7, cy + 10);
        else g.drawTriangle(left + w + 1, cy + 10, left + w + 1, cy - 1, cx - 7, cy + 10);
        g.setDrawColor(1);
        break;
      default:
        g.drawRBox(left, top, w, h, 9);
    }
  }
  if (mouthIn > 0.05f) mouth(g, e, now, (int)lroundf((1 - mouthIn) * 12));
}

}  // namespace faces

// ---- The rest of the screen: plain eyes, the bottom area, the overlay.
namespace screen {

// The plain eyes of the moods (no expression).
template <class G>
void eyes(G& g, float w, float h, int dx, int dy) {
  const int width = (int)(w + 0.5f);
  const int height = h < 4 ? 4 : (int)(h + 0.5f);
  const int cy = faces::EYE_Y + dy;
  int r = height / 2 - 1;
  r = r > 9 ? 9 : r < 1 ? 1 : r;
  for (int cx : {faces::EYE_L, faces::EYE_R}) g.drawRBox(cx + dx - width / 2, cy - height / 2, width, height, r);
}

// The error look: two bold crosses.
template <class G>
void crossEyes(G& g) {
  for (int cx : {faces::EYE_L, faces::EYE_R}) {
    for (int d = -1; d <= 1; d++) {
      g.drawLine(cx - 10, 12 + d, cx + 10, 32 + d);
      g.drawLine(cx + 10, 12 + d, cx - 10, 32 + d);
    }
  }
}

// Talking: a 9-bar sound wave that moves with Buddy's voice. bars holds
// each bar's height between frames; amp: 0..1.
template <class G>
void wave(G& g, float* bars, float amp, uint32_t now) {
  static const float weights[9] = {0.32f, 0.54f, 0.78f, 0.94f, 1.0f, 0.94f, 0.78f, 0.54f, 0.32f};
  const float t = now / 1000.0f;
  for (int i = 0; i < 9; i++) {
    const float harmonic = fabsf(sinf(t * 15.5f + i * 0.75f) * cosf(t * 7.2f - i * 0.42f));
    const float target = 3.0f + weights[i] * amp * (4.0f + harmonic * 12.0f);
    bars[i] += (target - bars[i]) * 0.45f;
    const int bh = bars[i] < 3 ? 3 : (int)lroundf(bars[i]);
    g.drawRBox(37 + i * 6, 46 - bh / 2, 4, bh, bh >= 6 ? 2 : 1);
  }
}

// Hearing: a pill bar that grows with your voice; amp 0..1.
template <class G>
void listening(G& g, float amp, uint32_t now) {
  int w = (int)lroundf(30.0f + amp * 66.0f + sinf(now / 1000.0f * 11.0f) * 5.0f * amp);
  w = w < 24 ? 24 : w > 100 ? 100 : w;
  g.drawRBox(64 - w / 2, 44, w, 5, 2);
}

// Thinking: three dots that rise in turn.
template <class G>
void dots(G& g, uint32_t t) {
  for (int i = 0; i < 3; i++) {
    const float phase = t / 260.0f - i * 0.65f;
    const float up = sinf(phase);
    g.drawDisc(52 + i * 12, 46 - (int)((up > 0 ? up : 0) * 4.5f), 3);
  }
}

// Talk window open: a thin bar on the top edge, shrinking toward the
// middle as its time runs out. w: width in pixels (0-124).
template <class G>
void windowBar(G& g, float w) {
  const int width = (int)lroundf(w);
  if (width >= 2) g.drawBox(64 - width / 2, 0, width, 2);
}

// ---- Text in the bottom area (6x12 font: 6 px a letter, 21 a line).
constexpr int TEXT_MS = 6000;         // a text that fits stays this long
constexpr int SCROLL_WAIT_MS = 900;   // a long one waits this long, then scrolls
constexpr int SCROLL_MS_PER_PX = 22;  // ~45 px a second
constexpr int TEXT_GAP = 36;          // space before it comes round again
constexpr int TEXT_ROOM = 122;        // usable width
constexpr int TEXT_BASE = 61;         // baseline
constexpr int TEXT_TOP = 50;          // text never draws above this
constexpr int CHAR_W = 6;

inline int textWidth(const char* s) { return (int)strlen(s) * CHAR_W; }

// How long a text keeps the bottom area: 6 s, or long enough to scroll
// twice (once if it is very long), ending where it started.
inline uint32_t textDuration(const char* s) {
  const int w = textWidth(s);
  if (w <= TEXT_ROOM) return TEXT_MS;
  const int travel = w + TEXT_GAP;
  const int passes = travel <= 420 ? 2 : 1;
  const uint32_t d = SCROLL_WAIT_MS + (uint32_t)passes * travel * SCROLL_MS_PER_PX;
  return d > (uint32_t)TEXT_MS ? d : TEXT_MS;
}

// Draws the text that has been showing for `ms`: slides up in 150 ms,
// centred if it fits, else scrolls. Only the visible letters are drawn
// (no negative coordinates).
template <class G>
void text(G& g, const char* s, uint32_t ms) {
  const int slide = ms < 150 ? (int)(150 - ms) * 10 / 150 : 0;
  const int y = TEXT_BASE + slide;
  g.setFont(u8g2_font_6x12_tr);
  g.setClipWindow(0, TEXT_TOP, 128, 64);
  const int len = (int)strlen(s), w = len * CHAR_W;
  if (w <= TEXT_ROOM) {
    g.drawStr((128 - w) / 2, y, s);
  } else {
    // Scrolls inside x 6-121. Only the letters that can be seen are drawn,
    // from x >= 0 (U8g2 coordinates are unsigned); the clip window hides
    // the part of a letter left of x 6, so the scroll stays smooth.
    const int travel = w + TEXT_GAP;
    const int offset = ms < (uint32_t)SCROLL_WAIT_MS ? 0 : (int)((ms - SCROLL_WAIT_MS) / SCROLL_MS_PER_PX) % travel;
    g.setClipWindow(6, TEXT_TOP, 122, 64);
    char part[24];
    for (int copy = 0; copy < 2; copy++) {  // the text, then its next copy after the gap
      const int start = 6 - offset + copy * travel;  // where letter 0 would be
      const int first = start < 0 ? (-start + CHAR_W - 1) / CHAR_W : 0;
      const int x = start + first * CHAR_W;
      if (first >= len || x >= 122) continue;
      int n = len - first;
      if (n > (int)sizeof(part) - 1) n = sizeof(part) - 1;
      memcpy(part, s + first, n);
      part[n] = 0;
      g.drawStr(x, y, part);
    }
  }
  g.setMaxClipWindow();
}

// What a BOOT tap just did ("TALK", "YOUR TURN", "END TALK"...): a short
// word in a white pill at the bottom, over whatever the bottom area holds.
// Fits 15 letters.
template <class G>
void action(G& g, const char* s) {
  g.setFont(u8g2_font_7x13B_tr);
  const int w = g.getStrWidth(s) + 12;
  const int x = (128 - w) / 2;
  g.setDrawColor(0);
  g.drawBox(0, TEXT_TOP - 1, 128, 64 - TEXT_TOP + 1);  // clear what was under it
  g.setDrawColor(1);
  g.drawRBox(x, TEXT_TOP, w, 64 - TEXT_TOP, 4);
  g.setDrawColor(0);
  g.drawStr(x + 6, 62, s);
  g.setDrawColor(1);
}

// Full screen of text: a title and up to 5 lines ('\n' between them).
// A line that starts with '#' is drawn big and centred (a pairing code).
// Same layout as before: 6 lines of up to 21 letters fit.
template <class G>
void overlay(G& g, char* text) {
  g.setFont(u8g2_font_6x10_tr);
  int y = 9;
  char* save = nullptr;
  char* line = strtok_r(text, "\n", &save);
  bool title = true;
  while (line && y <= 64) {
    if (line[0] == '#' && !title) {
      g.setFont(u8g2_font_10x20_tr);
      g.drawStr((128 - g.getStrWidth(line + 1)) / 2, y + 9, line + 1);
      g.setFont(u8g2_font_6x10_tr);
      y += 20;
      line = strtok_r(nullptr, "\n", &save);
      continue;
    }
    g.drawStr(title ? 2 : 4, y, line);
    if (title) g.drawHLine(0, y + 2, 128);
    y += title ? 13 : 10;
    title = false;
    line = strtok_r(nullptr, "\n", &save);
  }
}

// ---- Who has the bottom area. Highest first: talking wave, listening
// bar, thinking dots, text, the face's resting mouth.
enum class Bottom : uint8_t { Mouth, Text, Dots, Listen, Wave };

// Texts from setEvent. When the area is free a new text replaces the one
// showing. Texts that arrive while Buddy talks, listens or thinks wait
// (the newest 3: what you said, a tool, Buddy's reply) and are shown one
// after another when it ends; later texts queue behind them. A new turn
// (Buddy starts listening again) drops the old ones.
class BottomArea {
 public:
  void add(const char* text, bool busy) {
    if (!text[0]) {  // empty: clear
      n_ = 0;
      since_ = 0;
      queued_ = false;
      return;
    }
    if (busy || queued_) {
      if (n_ == SLOTS) drop(since_ ? 1 : 0);  // keep the one showing
      copy(n_++, text);
      if (busy) queued_ = true;
      return;
    }
    n_ = 1;
    copy(0, text);
    since_ = 0;
  }

  Bottom pick(uint32_t now, bool speaking, bool hearing, bool thinking) {
    if (hearing && !wasHearing_) clear();  // a new turn: old texts are stale
    wasHearing_ = hearing;
    if (speaking || hearing || thinking) {
      since_ = 0;  // interrupted: shown again from the start afterwards
      return speaking ? Bottom::Wave : hearing ? Bottom::Listen : Bottom::Dots;
    }
    while (n_ > 0) {
      if (!since_) since_ = now ? now : 1;
      if (now - since_ < textDuration(slot_[0])) return Bottom::Text;
      drop(0);
      since_ = 0;
    }
    queued_ = false;
    return Bottom::Mouth;
  }

  const char* text() const { return slot_[0]; }
  uint32_t shownMs(uint32_t now) const { return since_ ? now - since_ : 0; }

 private:
  static constexpr int SLOTS = 3;
  char slot_[SLOTS][128] = {};
  int n_ = 0;
  uint32_t since_ = 0;   // when slot 0 started showing (0 = not yet)
  bool queued_ = false;  // slots hold texts from a busy time
  bool wasHearing_ = false;

  void clear() {
    n_ = 0;
    since_ = 0;
    queued_ = false;
  }
  void copy(int i, const char* text) {
    strncpy(slot_[i], text, sizeof(slot_[i]) - 1);
    slot_[i][sizeof(slot_[i]) - 1] = 0;
  }
  void drop(int i) {
    for (int k = i; k + 1 < n_; k++) memcpy(slot_[k], slot_[k + 1], sizeof(slot_[k]));
    n_--;
  }
};

}  // namespace screen
