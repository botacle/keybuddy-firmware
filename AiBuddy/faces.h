// Buddy's expressions (set_face): drawn over the eyes for a while, or as a
// character's resting look. Plain U8g2 drawing.
//
// Screen 128x64. Eyes are centred at x 40 and 88, y ~25, 26x22 when open.
// A face may have its own mouth (y ~40-52); while Buddy talks the talking
// mouth (face.h) is drawn instead, so the two never overlap.
#pragma once

#include <math.h>
#include <stdint.h>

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

// dx, dy: where the eyes look (from the mood), blink: 1 open .. 0 shut,
// now: ms (animations), talking: Buddy is speaking (no face mouth then).
template <class G>
void draw(G& g, Expr e, int dx, int dy, float blink, uint32_t now, bool talking) {
  const int cy = 25 + dy;
  const int w = 26, h = blink * 22 < 3 ? 3 : (int)(22 * blink);
  const float t = now / 1000.0f;
  for (int side = 0; side < 2; side++) {
    const int cx = (side ? 88 : 40) + dx;
    const int left = cx - w / 2, top = cy - h / 2;
    const int outer = side ? 1 : -1;  // towards the screen edge
    switch (e) {
      case Expr::Happy:
      case Expr::Laugh:
        // A smiling crescent: an eye with its lower part cut away.
        g.drawRBox(left, cy - 11, w, 22, 7);
        g.setDrawColor(0);
        g.drawDisc(cx, cy + 14, 17);
        g.setDrawColor(1);
        break;
      case Expr::Sad:
        g.drawRBox(left, top + 2, w, h, 6);
        g.setDrawColor(0);  // outer top corner cut: drooping
        if (side == 0) g.drawTriangle(left - 1, top, cx + 4, top, left - 1, cy + 2);
        else g.drawTriangle(left + w + 1, top, cx - 4, top, left + w + 1, cy + 2);
        g.setDrawColor(1);
        break;
      case Expr::Angry:
        g.drawRBox(left, top, w, h, 4);
        g.setDrawColor(0);  // inner top corner cut: frowning
        if (side == 0) g.drawTriangle(left + w + 1, top - 1, left - 2, top - 1, left + w + 1, cy + 3);
        else g.drawTriangle(left - 1, top - 1, left + w + 2, top - 1, left - 1, cy + 3);
        g.setDrawColor(1);
        break;
      case Expr::Surprised:
        g.drawDisc(cx, cy, 12);
        g.setDrawColor(0);
        g.drawDisc(cx + 3, cy - 3, 3);  // shine
        g.setDrawColor(1);
        if (side == 0 && !talking) g.drawCircle(64, 46, 4);
        break;
      case Expr::Sleepy:
        g.drawRBox(left, cy + 3, w, 3, 1);
        if (side == 1) {  // z, Z rising
          const int z = (now / 600) % 3;
          g.drawLine(104, 9 - z * 2, 108, 9 - z * 2);
          g.drawLine(108, 9 - z * 2, 104, 13 - z * 2);
          g.drawLine(104, 13 - z * 2, 108, 13 - z * 2);
          if (z > 0) {
            g.drawLine(111, 2 - z, 117, 2 - z);
            g.drawLine(117, 2 - z, 111, 8 - z);
            g.drawLine(111, 8 - z, 117, 8 - z);
          }
        }
        break;
      case Expr::Love:
        g.drawDisc(cx - 5, cy - 4, 6);
        g.drawDisc(cx + 5, cy - 4, 6);
        g.drawTriangle(cx - 11, cy - 2, cx + 11, cy - 2, cx, cy + 11);
        break;
      case Expr::Wink:
        if (side == 0) g.drawRBox(left, top, w, h, 6);
        else g.drawRBox(left, cy, w, 3, 1);
        break;
      case Expr::Cool:
        g.drawRBox(cx - 15, cy - 7, 30, 15, 3);
        if (side == 0) {
          g.drawLine(55, cy - 4, 73, cy - 4);
          g.drawLine(22, cy - 7, 106, cy - 7);
        }
        break;
      case Expr::Dizzy: {
        const float a = now / 150.0f;
        g.drawCircle(cx, cy, 11);
        g.drawCircle(cx, cy, 6);
        g.drawDisc(cx + (int)(8 * cosf(a)), cy + (int)(8 * sinf(a)), 2);
        break;
      }

      // ---- added Nov 22 ----
      case Expr::Bored: {
        // Heavy flat lids: only the lower half open, looking off to one side.
        const int look = 5;
        g.drawRBox(left + look, cy - 1, w - 2, 9, 3);
        g.drawBox(left + look - 2, cy - 4, w + 2, 2);  // the heavy lid
        if (side == 0 && !talking) g.drawHLine(57, 47, 14);  // flat mouth
        break;
      }
      case Expr::Excited: {
        // Big shiny eyes, bouncing, sparkles, a wide open grin.
        const int bob = (int)(2 * sinf(t * 9));
        g.drawRBox(cx - 13, cy - 13 + bob, 26, 26, 10);
        g.setDrawColor(0);
        g.drawDisc(cx + 4, cy - 5 + bob, 3);   // shine
        g.drawPixel(cx - 5, cy + 6 + bob);     // small shine
        g.drawPixel(cx - 4, cy + 6 + bob);
        g.setDrawColor(1);
        if ((now / 250) % 2 == side) sparkle(g, cx + outer * 19, cy - 12 + bob, 3);
        if (side == 0 && !talking) {  // open grin: the lower half of an oval
          g.drawFilledEllipse(64, 41 + bob, 12, 8, 0x0C);
          g.setDrawColor(0);
          g.drawFilledEllipse(64, 41 + bob, 8, 4, 0x0C);  // inside of the mouth
          g.setDrawColor(1);
          g.drawHLine(52, 41 + bob, 25);
        }
        break;
      }
      case Expr::Curious: {
        // One eye wider, a raised brow over it, a little question mark.
        if (side == 1) {
          g.drawRBox(cx - 14, cy - 13, 28, 26, 8);
          g.drawLine(cx - 11, cy - 19, cx + 11, cy - 22);  // raised brow
          question(g, 110, 3);
        } else {
          g.drawRBox(left + 2, cy - 7, w - 4, 16, 6);
        }
        if (side == 0 && !talking) g.drawCircle(66, 47, 2);  // small "o"
        break;
      }
      case Expr::Confused: {
        // Eyes at different heights, a wiggly mouth, a question mark.
        const int lift = side ? -4 : 3;
        g.drawRBox(left + 2, cy - 9 + lift, w - 4, 18, 6);
        if (side == 1) question(g, 110, 3);
        if (side == 0 && !talking) {
          for (int x = 54; x < 74; x++) g.drawPixel(x, 47 + (int)lroundf(2 * sinf((x - 54) * 0.63f)));
        }
        break;
      }
      case Expr::Shy: {
        // Looking down, with blush marks on the cheeks.
        g.drawRBox(left + 2, cy - 2, w - 4, 14, 6);
        for (int i = 0; i < 3; i++) g.drawLine(cx - 9 + i * 6, cy + 20, cx - 6 + i * 6, cy + 16);  // / / /
        break;
      }
      case Expr::Scared: {
        // Wide eyes with tiny pupils, trembling.
        const int shake = ((now / 60) % 2) ? 1 : -1;
        g.drawRFrame(cx - 13 + shake, cy - 12, 26, 24, 9);
        g.drawRFrame(cx - 12 + shake, cy - 11, 24, 22, 8);
        g.drawDisc(cx + shake, cy, 2);
        if (side == 0 && !talking) {  // zig-zag mouth
          for (int i = 0; i < 4; i++) g.drawLine(54 + i * 5, 47 + (i % 2) * 3, 59 + i * 5, 47 + ((i + 1) % 2) * 3);
        }
        break;
      }
      case Expr::Crying: {
        // Sad eyes, tears falling from the inner corners.
        g.drawRBox(left, top + 2, w, h, 6);
        g.setDrawColor(0);
        if (side == 0) g.drawTriangle(left - 1, top, cx + 4, top, left - 1, cy + 2);
        else g.drawTriangle(left + w + 1, top, cx - 4, top, left + w + 1, cy + 2);
        g.setDrawColor(1);
        const int tx = cx - outer * 8;
        const int drop = (int)((now / 40 + side * 9) % 26);
        g.drawDisc(tx, cy + 13 + drop, 2);
        g.drawTriangle(tx - 2, cy + 12 + drop, tx + 2, cy + 12 + drop, tx, cy + 8 + drop);
        break;
      }
      case Expr::Mischievous: {
        // Narrowed sly eyes (outer bottom cut), a sideways smirk.
        g.drawRBox(left, cy - 7, w, 15, 5);
        g.setDrawColor(0);
        if (side == 0) g.drawTriangle(left - 1, cy + 9, left - 1, cy - 1, cx + 6, cy + 9);
        else g.drawTriangle(left + w + 1, cy + 9, left + w + 1, cy - 1, cx - 6, cy + 9);
        g.setDrawColor(1);
        if (side == 0 && !talking) {
          g.drawLine(56, 46, 70, 46);
          g.drawLine(70, 46, 74, 42);
          g.drawLine(56, 47, 70, 47);
        }
        break;
      }
      case Expr::Grumpy: {
        // Flat heavy brows over half-open eyes, a frown.
        g.drawRBox(left, cy - 4, w, 13, 4);
        g.drawBox(left - 2, cy - 9, w + 4, 3);
        if (side == 0 && !talking) {  // frown: an upside-down arc
          g.drawCircle(64, 53, 7, 0x03);  // upper half of a circle
        }
        break;
      }
      case Expr::Suspicious: {
        // Narrow slits looking sideways.
        const int look = -6;
        g.drawRBox(left + look + 3, cy - 2, w - 6, 6, 2);
        g.drawLine(left + look, cy - 6 - (side ? 2 : 0), left + look + w, cy - 6 + (side ? 0 : -2));
        if (side == 0 && !talking) g.drawHLine(58, 46, 10);
        break;
      }
      default:
        g.drawRBox(left, top, w, h, 6);
    }
  }
  if (e == Expr::Laugh && !talking) g.drawRBox(50, 40, 28, 10, 4);
}

}  // namespace faces
