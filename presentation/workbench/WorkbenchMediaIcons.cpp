#include "workbench/WorkbenchMediaIcons.hpp"

#include <lvgl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "platform/LargeBuffer.hpp"

namespace player::presentation {
namespace {

constexpr uint16_t kAtlasSize = 24;
constexpr std::size_t kIconCount = static_cast<std::size_t>(MediaIcon::Count);
constexpr float kPi = 3.14159265358979323846f;

struct Vec2 {
    float x;
    float y;
};

float DistToSegment(Vec2 p, Vec2 a, Vec2 b) {
    const float abx = b.x - a.x;
    const float aby = b.y - a.y;
    const float lenSq = abx * abx + aby * aby;
    const float t = (lenSq > 1e-6f)
                        ? std::clamp(((p.x - a.x) * abx + (p.y - a.y) * aby) / lenSq, 0.0f, 1.0f)
                        : 0.0f;
    const float dx = p.x - (a.x + t * abx);
    const float dy = p.y - (a.y + t * aby);
    return std::sqrt(dx * dx + dy * dy);
}

float SdRoundedBox(Vec2 p, Vec2 center, Vec2 halfSize, float radius) {
    const float qx = std::fabs(p.x - center.x) - (halfSize.x - radius);
    const float qy = std::fabs(p.y - center.y) - (halfSize.y - radius);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - radius;
}

float SdPolygon(Vec2 p, const Vec2* verts, std::size_t count) {
    float d = DistToSegment(p, verts[count - 1], verts[0]);
    bool inside = false;
    for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
        const Vec2 a = verts[i];
        const Vec2 b = verts[j];
        d = std::min(d, DistToSegment(p, b, a));
        const bool cond = ((a.y > p.y) != (b.y > p.y)) &&
                          (p.x < (b.x - a.x) * (p.y - a.y) / ((b.y - a.y) + 1e-7f) + a.x);
        if (cond) {
            inside = !inside;
        }
    }
    return inside ? -d : d;
}

float SdPlay(Vec2 p) {
    const Vec2 tri[3] = {{0.28f, 0.19f}, {0.28f, 0.81f}, {0.80f, 0.50f}};
    return SdPolygon(p, tri, 3) - 0.045f;
}

float SdPause(Vec2 p) {
    const float left = SdRoundedBox(p, {0.33f, 0.50f}, {0.105f, 0.34f}, 0.045f);
    const float right = SdRoundedBox(p, {0.67f, 0.50f}, {0.105f, 0.34f}, 0.045f);
    return std::min(left, right);
}

float SdNext(Vec2 p) {
    const Vec2 tri[3] = {{0.20f, 0.24f}, {0.20f, 0.76f}, {0.64f, 0.50f}};
    const float dTri = SdPolygon(p, tri, 3) - 0.030f;
    const float dBar = SdRoundedBox(p, {0.75f, 0.50f}, {0.062f, 0.29f}, 0.030f);
    return std::min(dTri, dBar);
}

float SdPrev(Vec2 p) {
    return SdNext({1.0f - p.x, p.y});
}

float SdShuffle(Vec2 p) {
    const float hw = 0.044f;
    float d = DistToSegment(p, {0.13f, 0.30f}, {0.34f, 0.30f}) - hw;
    d = std::min(d, DistToSegment(p, {0.34f, 0.30f}, {0.66f, 0.70f}) - hw);
    d = std::min(d, DistToSegment(p, {0.66f, 0.70f}, {0.84f, 0.70f}) - hw);
    d = std::min(d, DistToSegment(p, {0.13f, 0.70f}, {0.34f, 0.70f}) - hw);
    d = std::min(d, DistToSegment(p, {0.34f, 0.70f}, {0.66f, 0.30f}) - hw);
    d = std::min(d, DistToSegment(p, {0.66f, 0.30f}, {0.84f, 0.30f}) - hw);
    // Arrowheads at top-right and bottom-right.
    d = std::min(d, DistToSegment(p, {0.73f, 0.19f}, {0.86f, 0.30f}) - hw);
    d = std::min(d, DistToSegment(p, {0.73f, 0.41f}, {0.86f, 0.30f}) - hw);
    d = std::min(d, DistToSegment(p, {0.73f, 0.59f}, {0.86f, 0.70f}) - hw);
    d = std::min(d, DistToSegment(p, {0.73f, 0.81f}, {0.86f, 0.70f}) - hw);
    return d;
}

float SdRepeatBase(Vec2 p) {
    const float hw = 0.044f;
    // Top horizontal + left vertical curving up.
    float d = DistToSegment(p, {0.26f, 0.28f}, {0.76f, 0.28f}) - hw;
    d = std::min(d, DistToSegment(p, {0.18f, 0.38f}, {0.18f, 0.56f}) - hw);
    d = std::min(d, DistToSegment(p, {0.18f, 0.38f}, {0.26f, 0.28f}) - hw);
    // Bottom horizontal + right vertical curving down.
    d = std::min(d, DistToSegment(p, {0.24f, 0.72f}, {0.74f, 0.72f}) - hw);
    d = std::min(d, DistToSegment(p, {0.82f, 0.44f}, {0.82f, 0.62f}) - hw);
    d = std::min(d, DistToSegment(p, {0.74f, 0.72f}, {0.82f, 0.62f}) - hw);
    // Top-right and bottom-left arrowheads.
    d = std::min(d, DistToSegment(p, {0.66f, 0.17f}, {0.79f, 0.28f}) - hw);
    d = std::min(d, DistToSegment(p, {0.66f, 0.39f}, {0.79f, 0.28f}) - hw);
    d = std::min(d, DistToSegment(p, {0.34f, 0.61f}, {0.21f, 0.72f}) - hw);
    d = std::min(d, DistToSegment(p, {0.34f, 0.83f}, {0.21f, 0.72f}) - hw);
    return d;
}

float SdRepeatOne(Vec2 p) {
    float d = SdRepeatBase(p);
    d = std::min(d, DistToSegment(p, {0.51f, 0.40f}, {0.51f, 0.61f}) - 0.036f);
    d = std::min(d, DistToSegment(p, {0.44f, 0.45f}, {0.51f, 0.40f}) - 0.032f);
    return d;
}

float SdStar(Vec2 p, bool filled) {
    Vec2 verts[10]{};
    const float outerR = 0.44f;
    const float innerR = 0.19f;
    for (int i = 0; i < 10; ++i) {
        const float angle = -kPi * 0.5f + static_cast<float>(i) * (kPi / 5.0f);
        const float r = (i % 2 == 0) ? outerR : innerR;
        verts[i] = {0.50f + std::cos(angle) * r, 0.52f + std::sin(angle) * r};
    }
    const float d = SdPolygon(p, verts, 10);
    return filled ? (d - 0.01f) : (std::fabs(d) - 0.036f);
}

float SdQueueList(Vec2 p) {
    const float hw = 0.044f;
    float d = DistToSegment(p, {0.31f, 0.27f}, {0.86f, 0.27f}) - hw;
    d = std::min(d, DistToSegment(p, {0.31f, 0.50f}, {0.86f, 0.50f}) - hw);
    d = std::min(d, DistToSegment(p, {0.31f, 0.73f}, {0.86f, 0.73f}) - hw);
    d = std::min(d, std::hypot(p.x - 0.17f, p.y - 0.27f) - 0.055f);
    d = std::min(d, std::hypot(p.x - 0.17f, p.y - 0.50f) - 0.055f);
    d = std::min(d, std::hypot(p.x - 0.17f, p.y - 0.73f) - 0.055f);
    return d;
}

float SdChevronLeft(Vec2 p) {
    const float hw = 0.052f;
    return std::min(DistToSegment(p, {0.64f, 0.20f}, {0.34f, 0.50f}) - hw,
                    DistToSegment(p, {0.34f, 0.50f}, {0.64f, 0.80f}) - hw);
}

float SdChevronRight(Vec2 p) {
    return SdChevronLeft({1.0f - p.x, p.y});
}

float SdPlus(Vec2 p) {
    const float hw = 0.052f;
    return std::min(DistToSegment(p, {0.22f, 0.50f}, {0.78f, 0.50f}) - hw,
                    DistToSegment(p, {0.50f, 0.22f}, {0.50f, 0.78f}) - hw);
}

float SdArtist(Vec2 p) {
    const float head = std::hypot(p.x - 0.50f, p.y - 0.30f) - 0.16f;
    // Rounded shoulders arc at bottom.
    const float bodyOuter = std::hypot((p.x - 0.50f) * 0.88f, p.y - 0.86f) - 0.33f;
    const float bodyClip = 0.50f - p.y;
    const float body = std::max(bodyOuter, bodyClip);
    return std::min(head, std::max(body, p.y - 0.85f));
}

float SdAlbumDisc(Vec2 p) {
    const float dist = std::hypot(p.x - 0.50f, p.y - 0.50f);
    const float outer = dist - 0.38f;
    const float hole = 0.11f - dist;
    const float groove = std::fabs(dist - 0.25f) - 0.015f;
    return std::max(std::max(outer, hole), -groove);
}

float SdMusicNote(Vec2 p) {
    const float h1 = std::hypot((p.x - 0.30f) * 0.90f, p.y - 0.72f) - 0.115f;
    const float h2 = std::hypot((p.x - 0.70f) * 0.90f, p.y - 0.65f) - 0.115f;
    const float s1 = DistToSegment(p, {0.39f, 0.71f}, {0.39f, 0.26f}) - 0.042f;
    const float s2 = DistToSegment(p, {0.79f, 0.64f}, {0.79f, 0.20f}) - 0.042f;
    const float beam = DistToSegment(p, {0.38f, 0.26f}, {0.80f, 0.19f}) - 0.062f;
    return std::min({h1, h2, s1, s2, beam});
}

float SdTag(Vec2 p) {
    const Vec2 verts[5] = {
        {0.18f, 0.20f}, {0.50f, 0.20f}, {0.84f, 0.54f}, {0.54f, 0.84f}, {0.18f, 0.50f},
    };
    const float body = SdPolygon(p, verts, 5) - 0.025f;
    const float hole = 0.065f - std::hypot(p.x - 0.34f, p.y - 0.35f);
    return std::max(body, hole);
}

float SdClock(Vec2 p) {
    const float ring = std::fabs(std::hypot(p.x - 0.50f, p.y - 0.50f) - 0.35f) - 0.045f;
    const float hHand = DistToSegment(p, {0.50f, 0.50f}, {0.50f, 0.29f}) - 0.040f;
    const float mHand = DistToSegment(p, {0.50f, 0.50f}, {0.66f, 0.58f}) - 0.038f;
    return std::min({ring, hHand, mHand});
}

float SdSun(Vec2 p) {
    float d = std::hypot(p.x - 0.50f, p.y - 0.50f) - 0.18f;
    for (int i = 0; i < 8; ++i) {
        const float a = static_cast<float>(i) * (kPi * 0.25f);
        const Vec2 r0{0.50f + std::cos(a) * 0.28f, 0.50f + std::sin(a) * 0.28f};
        const Vec2 r1{0.50f + std::cos(a) * 0.40f, 0.50f + std::sin(a) * 0.40f};
        d = std::min(d, DistToSegment(p, r0, r1) - 0.036f);
    }
    return d;
}

float SdInfoCircle(Vec2 p) {
    const float ring = std::fabs(std::hypot(p.x - 0.50f, p.y - 0.50f) - 0.36f) - 0.044f;
    const float dot = std::hypot(p.x - 0.50f, p.y - 0.33f) - 0.052f;
    const float stem = DistToSegment(p, {0.50f, 0.48f}, {0.50f, 0.69f}) - 0.048f;
    return std::min({ring, dot, stem});
}

float SdTerminal(Vec2 p) {
    const float hw = 0.050f;
    float d = DistToSegment(p, {0.20f, 0.30f}, {0.42f, 0.50f}) - hw;
    d = std::min(d, DistToSegment(p, {0.42f, 0.50f}, {0.20f, 0.70f}) - hw);
    d = std::min(d, DistToSegment(p, {0.52f, 0.69f}, {0.80f, 0.69f}) - hw);
    return d;
}

float SdHeartbeat(Vec2 p) {
    const float hw = 0.044f;
    float d = DistToSegment(p, {0.10f, 0.54f}, {0.29f, 0.54f}) - hw;
    d = std::min(d, DistToSegment(p, {0.29f, 0.54f}, {0.39f, 0.24f}) - hw);
    d = std::min(d, DistToSegment(p, {0.39f, 0.24f}, {0.53f, 0.78f}) - hw);
    d = std::min(d, DistToSegment(p, {0.53f, 0.78f}, {0.64f, 0.44f}) - hw);
    d = std::min(d, DistToSegment(p, {0.64f, 0.44f}, {0.72f, 0.54f}) - hw);
    d = std::min(d, DistToSegment(p, {0.72f, 0.54f}, {0.90f, 0.54f}) - hw);
    return d;
}

float SdPalette(Vec2 p) {
    // Artist palette silhouette with punched paint wells.
    const float body = std::hypot((p.x - 0.50f) * 0.96f, p.y - 0.50f) - 0.37f;
    const float cutout = 0.14f - std::hypot(p.x - 0.74f, p.y - 0.68f);
    const float d1 = 0.062f - std::hypot(p.x - 0.36f, p.y - 0.34f);
    const float d2 = 0.062f - std::hypot(p.x - 0.57f, p.y - 0.28f);
    const float d3 = 0.062f - std::hypot(p.x - 0.29f, p.y - 0.55f);
    const float d4 = 0.062f - std::hypot(p.x - 0.44f, p.y - 0.70f);
    return std::max({body, cutout, d1, d2, d3, d4});
}

float SdDumbbell(Vec2 p) {
    const float bar = SdRoundedBox(p, {0.50f, 0.50f}, {0.32f, 0.055f}, 0.030f);
    const float inL = SdRoundedBox(p, {0.26f, 0.50f}, {0.065f, 0.27f}, 0.035f);
    const float inR = SdRoundedBox(p, {0.74f, 0.50f}, {0.065f, 0.27f}, 0.035f);
    const float outL = SdRoundedBox(p, {0.14f, 0.50f}, {0.045f, 0.18f}, 0.028f);
    const float outR = SdRoundedBox(p, {0.86f, 0.50f}, {0.045f, 0.18f}, 0.028f);
    return std::min({bar, inL, inR, outL, outR});
}

float SdFlame(Vec2 p) {
    // Bold teardrop flame silhouette with warm tongue & inner hollow cutout.
    const float base = std::hypot((p.x - 0.50f) * 1.05f, (p.y - 0.60f) * 0.96f) - 0.30f;
    const Vec2 tip[3] = {{0.24f, 0.54f}, {0.76f, 0.54f}, {0.52f, 0.10f}};
    const float outer = std::min(base, SdPolygon(p, tip, 3) - 0.04f);
    const float notch = 0.11f - std::hypot((p.x - 0.68f) * 1.05f, p.y - 0.29f);
    const float inner = 0.115f - std::hypot((p.x - 0.50f) * 1.15f, (p.y - 0.68f) * 0.92f);
    return std::max({outer, notch, inner});
}

float SdTrash(Vec2 p) {
    const float lid = SdRoundedBox(p, {0.50f, 0.26f}, {0.34f, 0.045f}, 0.025f);
    const float handle = SdRoundedBox(p, {0.50f, 0.17f}, {0.12f, 0.045f}, 0.025f);
    const float bodyOuter = SdRoundedBox(p, {0.50f, 0.60f}, {0.26f, 0.28f}, 0.045f);
    const float bodyInner = -SdRoundedBox(p, {0.50f, 0.59f}, {0.18f, 0.21f}, 0.025f);
    const float body = std::max(bodyOuter, bodyInner);
    const float s1 = DistToSegment(p, {0.42f, 0.44f}, {0.42f, 0.74f}) - 0.032f;
    const float s2 = DistToSegment(p, {0.58f, 0.44f}, {0.58f, 0.74f}) - 0.032f;
    return std::min({lid, handle, body, s1, s2});
}

float SdBook(Vec2 p) {
    // Open two-page book silhouette (unmistakable vs a tall phone icon).
    const float spine = DistToSegment(p, {0.50f, 0.28f}, {0.50f, 0.78f}) - 0.036f;
    const float lTop = DistToSegment(p, {0.14f, 0.22f}, {0.50f, 0.29f}) - 0.036f;
    const float rTop = DistToSegment(p, {0.86f, 0.22f}, {0.50f, 0.29f}) - 0.036f;
    const float lSide = DistToSegment(p, {0.14f, 0.22f}, {0.14f, 0.70f}) - 0.036f;
    const float rSide = DistToSegment(p, {0.86f, 0.22f}, {0.86f, 0.70f}) - 0.036f;
    const float lBot = DistToSegment(p, {0.14f, 0.70f}, {0.50f, 0.78f}) - 0.036f;
    const float rBot = DistToSegment(p, {0.86f, 0.70f}, {0.50f, 0.78f}) - 0.036f;
    const float lLine = DistToSegment(p, {0.24f, 0.42f}, {0.40f, 0.45f}) - 0.025f;
    const float rLine = DistToSegment(p, {0.60f, 0.45f}, {0.76f, 0.42f}) - 0.025f;
    return std::min({spine, lTop, rTop, lSide, rSide, lBot, rBot, lLine, rLine});
}

float SdHistory(Vec2 p) {
    const float r = std::hypot(p.x - 0.52f, p.y - 0.52f);
    const float ring = std::fabs(r - 0.31f) - 0.045f;
    const float gap = (p.x < 0.44f && p.y < 0.42f) ? 1.0f : ring;
    const float arrow1 = DistToSegment(p, {0.22f, 0.24f}, {0.22f, 0.46f}) - 0.042f;
    const float arrow2 = DistToSegment(p, {0.22f, 0.46f}, {0.42f, 0.46f}) - 0.042f;
    const float h1 = DistToSegment(p, {0.52f, 0.34f}, {0.52f, 0.54f}) - 0.040f;
    const float h2 = DistToSegment(p, {0.52f, 0.54f}, {0.66f, 0.62f}) - 0.040f;
    return std::min({gap, arrow1, arrow2, h1, h2});
}

float SdHeadphones(Vec2 p) {
    // Clean arched headband + two rounded ear cups.
    const float archR = std::hypot(p.x - 0.50f, p.y - 0.52f);
    const float arch = (p.y <= 0.56f) ? (std::fabs(archR - 0.30f) - 0.052f) : 1.0f;
    const float cupL = SdRoundedBox(p, {0.21f, 0.64f}, {0.075f, 0.165f}, 0.055f);
    const float cupR = SdRoundedBox(p, {0.79f, 0.64f}, {0.075f, 0.165f}, 0.055f);
    return std::min({arch, cupL, cupR});
}

float SdSpeakerBase(Vec2 p) {
    const float box = SdRoundedBox(p, {0.27f, 0.50f}, {0.085f, 0.125f}, 0.028f);
    const Vec2 cone[4] = {{0.28f, 0.38f}, {0.52f, 0.21f}, {0.52f, 0.79f}, {0.28f, 0.62f}};
    return std::min(box, SdPolygon(p, cone, 4) - 0.020f);
}

float SdSpeaker(Vec2 p) {
    float d = SdSpeakerBase(p);
    if (p.x >= 0.58f) {
        const float r = std::hypot(p.x - 0.52f, p.y - 0.50f);
        const float w1 = (std::fabs(p.y - 0.50f) <= (p.x - 0.52f) * 1.15f)
                             ? (std::fabs(r - 0.18f) - 0.036f)
                             : 1.0f;
        const float w2 = (std::fabs(p.y - 0.50f) <= (p.x - 0.52f) * 0.95f)
                             ? (std::fabs(r - 0.31f) - 0.036f)
                             : 1.0f;
        d = std::min({d, w1, w2});
    }
    return d;
}

float SdSpeakerMute(Vec2 p) {
    float d = SdSpeakerBase(p);
    const float x1 = DistToSegment(p, {0.63f, 0.36f}, {0.86f, 0.64f}) - 0.044f;
    const float x2 = DistToSegment(p, {0.86f, 0.36f}, {0.63f, 0.64f}) - 0.044f;
    return std::min({d, x1, x2});
}

float SdBolt(Vec2 p) {
    const Vec2 top[3] = {{0.58f, 0.11f}, {0.24f, 0.54f}, {0.54f, 0.54f}};
    const Vec2 bot[3] = {{0.42f, 0.89f}, {0.76f, 0.46f}, {0.46f, 0.46f}};
    return std::min(SdPolygon(p, top, 3), SdPolygon(p, bot, 3)) - 0.015f;
}

float SdSdCard(Vec2 p) {
    // Classic notched microSD silhouette with 3 recessed contact pins.
    const Vec2 body[5] = {
        {0.34f, 0.14f}, {0.76f, 0.14f}, {0.76f, 0.86f}, {0.24f, 0.86f}, {0.24f, 0.28f}};
    const float outer = SdPolygon(p, body, 5) - 0.035f;
    const float pin1 = -SdRoundedBox(p, {0.42f, 0.31f}, {0.030f, 0.075f}, 0.012f);
    const float pin2 = -SdRoundedBox(p, {0.53f, 0.31f}, {0.030f, 0.075f}, 0.012f);
    const float pin3 = -SdRoundedBox(p, {0.64f, 0.31f}, {0.030f, 0.075f}, 0.012f);
    return std::max({outer, pin1, pin2, pin3});
}

float SdCheck(Vec2 p) {
    const float s1 = DistToSegment(p, {0.20f, 0.53f}, {0.41f, 0.74f}) - 0.072f;
    const float s2 = DistToSegment(p, {0.41f, 0.74f}, {0.80f, 0.30f}) - 0.072f;
    return std::min(s1, s2);
}

float SdWarning(Vec2 p) {
    // Crisp bold exclamation mark (paired inside amber circular badge).
    const float stem = DistToSegment(p, {0.50f, 0.23f}, {0.50f, 0.57f}) - 0.075f;
    const float dot = std::hypot(p.x - 0.50f, p.y - 0.75f) - 0.078f;
    return std::min(stem, dot);
}

float SdClose(Vec2 p) {
    const float s1 = DistToSegment(p, {0.28f, 0.28f}, {0.72f, 0.72f}) - 0.070f;
    const float s2 = DistToSegment(p, {0.72f, 0.28f}, {0.28f, 0.72f}) - 0.070f;
    return std::min(s1, s2);
}

float EvalIcon(MediaIcon icon, Vec2 p) {
    switch (icon) {
        case MediaIcon::Play:
            return SdPlay(p);
        case MediaIcon::Pause:
            return SdPause(p);
        case MediaIcon::Prev:
            return SdPrev(p);
        case MediaIcon::Next:
            return SdNext(p);
        case MediaIcon::Shuffle:
            return SdShuffle(p);
        case MediaIcon::Repeat:
            return SdRepeatBase(p);
        case MediaIcon::RepeatOne:
            return SdRepeatOne(p);
        case MediaIcon::StarFilled:
            return SdStar(p, true);
        case MediaIcon::StarOutline:
            return SdStar(p, false);
        case MediaIcon::QueueList:
            return SdQueueList(p);
        case MediaIcon::ChevronLeft:
            return SdChevronLeft(p);
        case MediaIcon::Plus:
            return SdPlus(p);
        case MediaIcon::Artist:
            return SdArtist(p);
        case MediaIcon::AlbumDisc:
            return SdAlbumDisc(p);
        case MediaIcon::MusicNote:
            return SdMusicNote(p);
        case MediaIcon::Tag:
            return SdTag(p);
        case MediaIcon::Clock:
            return SdClock(p);
        case MediaIcon::Sun:
            return SdSun(p);
        case MediaIcon::InfoCircle:
            return SdInfoCircle(p);
        case MediaIcon::Terminal:
            return SdTerminal(p);
        case MediaIcon::Heartbeat:
            return SdHeartbeat(p);
        case MediaIcon::Palette:
            return SdPalette(p);
        case MediaIcon::Dumbbell:
            return SdDumbbell(p);
        case MediaIcon::Flame:
            return SdFlame(p);
        case MediaIcon::Trash:
            return SdTrash(p);
        case MediaIcon::Book:
            return SdBook(p);
        case MediaIcon::History:
            return SdHistory(p);
        case MediaIcon::ChevronRight:
            return SdChevronRight(p);
        case MediaIcon::Headphones:
            return SdHeadphones(p);
        case MediaIcon::Speaker:
            return SdSpeaker(p);
        case MediaIcon::SpeakerMute:
            return SdSpeakerMute(p);
        case MediaIcon::Bolt:
            return SdBolt(p);
        case MediaIcon::SdCard:
            return SdSdCard(p);
        case MediaIcon::Check:
            return SdCheck(p);
        case MediaIcon::Warning:
            return SdWarning(p);
        case MediaIcon::Close:
            return SdClose(p);
        case MediaIcon::Count:
            return 1.0f;
    }
    return 1.0f;
}

struct AtlasEntry {
    std::array<uint8_t, kAtlasSize * kAtlasSize> pixels{};
    lv_image_dsc_t dsc{};
};

int CountCoveredSubpixels(MediaIcon icon, uint16_t pxX, uint16_t pxY, int samples) {
    int covered = 0;
    const float invSize = 1.0f / static_cast<float>(kAtlasSize);
    const float invSamples = 1.0f / static_cast<float>(samples);
    for (int sampleIdx = 0; sampleIdx < samples * samples; ++sampleIdx) {
        const int subX = sampleIdx % samples;
        const int subY = sampleIdx / samples;
        const float normU =
            (static_cast<float>(pxX) + (static_cast<float>(subX) + 0.5f) * invSamples) * invSize;
        const float normV =
            (static_cast<float>(pxY) + (static_cast<float>(subY) + 0.5f) * invSamples) * invSize;
        if (EvalIcon(icon, {normU, normV}) <= 0.0f) {
            ++covered;
        }
    }
    return covered;
}

void RasterizeIcon(MediaIcon icon, AtlasEntry& entry) {
    constexpr int kSamples = 4;
    constexpr uint32_t kSampleCount = static_cast<uint32_t>(kSamples * kSamples);
    for (uint16_t pxY = 0; pxY < kAtlasSize; ++pxY) {
        for (uint16_t pxX = 0; pxX < kAtlasSize; ++pxX) {
            const int covered = CountCoveredSubpixels(icon, pxX, pxY, kSamples);
            const uint32_t alpha = (static_cast<uint32_t>(covered) * 255U) / kSampleCount;
            entry.pixels[static_cast<std::size_t>(pxY) * kAtlasSize + pxX] =
                static_cast<uint8_t>(alpha);
        }
    }
    entry.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    entry.dsc.header.cf = LV_COLOR_FORMAT_A8;
    entry.dsc.header.flags = 0;
    entry.dsc.header.w = kAtlasSize;
    entry.dsc.header.h = kAtlasSize;
    entry.dsc.header.stride = kAtlasSize;
    entry.dsc.header.reserved_2 = 0;
    entry.dsc.data_size = static_cast<uint32_t>(entry.pixels.size());
    entry.dsc.data = entry.pixels.data();
}

// Allocated in PSRAM on ESP32-S3 via LargeVector (saves ~21.7 KB internal SRAM .bss)
// and initialized once thread-safely via C++11 magic static.
struct AtlasStorage {
    platform::LargeVector<AtlasEntry> entries;

    AtlasStorage() {
        entries.resize(kIconCount);
        for (std::size_t iconIdx = 0; iconIdx < kIconCount; ++iconIdx) {
            RasterizeIcon(static_cast<MediaIcon>(iconIdx), entries[iconIdx]);
        }
    }
};

const platform::LargeVector<AtlasEntry>& EnsureAtlas() {
    static const AtlasStorage s_storage;
    return s_storage.entries;
}

}  // namespace

const lv_image_dsc_t* GetMediaIconDsc(MediaIcon icon) {
    const auto idx = static_cast<std::size_t>(icon);
    const auto& atlas = EnsureAtlas();
    return (idx < kIconCount) ? &atlas[idx].dsc : &atlas[0].dsc;
}

lv_obj_t* CreateMediaIcon(lv_obj_t* parent, MediaIcon icon, uint32_t colorHex, int32_t sizePx) {
    lv_obj_t* img = lv_image_create(parent);
    SetMediaIcon(img, icon, colorHex);
    if (sizePx > 0 && sizePx != static_cast<int32_t>(kAtlasSize)) {
        lv_image_set_scale(img, (sizePx * 256) / static_cast<int32_t>(kAtlasSize));
        lv_obj_set_size(img, sizePx, sizePx);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CENTER);
    }
    lv_obj_set_clickable(img, false);
    return img;
}

void SetMediaIcon(lv_obj_t* img, MediaIcon icon, uint32_t colorHex) {
    if (img == nullptr) {
        return;
    }
    lv_image_set_src(img, GetMediaIconDsc(icon));
    lv_obj_set_style_image_recolor(img, lv_color_hex(colorHex), LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, LV_PART_MAIN);
}

}  // namespace player::presentation
