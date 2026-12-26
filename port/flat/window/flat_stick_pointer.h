/*
 * A pad's crosshair over the panel (owner, 2026-12-26, a controller on the Apple TV: "have a
 * crosshair that they can use the analog stick to move around and point to the sections and
 * fields they want to directly ... but they could still use the d-pad to navigate").
 *
 * The left stick brings it out, on the item in focus, and moves it; A presses there, held it
 * drags (a slider); the right stick scrolls what is under it. The d-pad, the keys, a mouse or a
 * finger put it away. An A held belongs to whichever had it when it went down.
 * flat_launcher.cpp feeds it and gives ImGui the result; port/tests/test_stick_pointer.py plays it.
 */
#ifndef GEVR_FLAT_STICK_POINTER_H
#define GEVR_FLAT_STICK_POINTER_H

#include <cmath>

struct FlatStickPointer {
    bool on = false;
    float x = 0.0f, y = 0.0f;
    enum { A_UP, A_CLICKS, A_CHOOSES, A_SPENT } a = A_UP;   // chooses: the focused item, as without a crosshair
};

struct FlatStickInput {
    float lx = 0.0f, ly = 0.0f, ry = 0.0f;   // SDL's: down positive, -1..1
    bool a = false;
    bool step = false;                       // the d-pad or a key moved the focus
    bool otherPointer = false;               // the mouse moved or pressed, a finger touched
    float dt = 0.0f, w = 1.0f, h = 1.0f;     // the canvas
    float startX = 0.0f, startY = 0.0f;      // where it comes out
};

/* this frame's wheel; p says the rest */
static inline float flatStickPointerStep(FlatStickPointer &p, const FlatStickInput &in)
{
    const float dead = 0.2f;
    const float len = std::sqrt(in.lx * in.lx + in.ly * in.ly);

    if (!in.a) p.a = FlatStickPointer::A_UP;
    if (in.otherPointer || (in.step && p.a != FlatStickPointer::A_CLICKS)) p.on = false;
    else if (len > dead) {
        if (!p.on) {
            p.on = true;
            p.x = in.startX;
            p.y = in.startY;
        }
        // squared: a nudge is a pixel or two a frame, the whole stick crosses the canvas in about a second
        const float push = len >= 1.0f ? 1.0f : (len - dead) / (1.0f - dead);
        const float move = in.w * (0.05f + 0.95f * push * push) * (in.dt > 0.1f ? 0.1f : in.dt);
        p.x += in.lx / len * move;
        p.y += in.ly / len * move;
    }
    if (p.x < 0.0f) p.x = 0.0f;
    if (p.y < 0.0f) p.y = 0.0f;
    if (p.x > in.w - 1.0f) p.x = in.w - 1.0f;
    if (p.y > in.h - 1.0f) p.y = in.h - 1.0f;
    if (in.a && p.a == FlatStickPointer::A_UP) p.a = p.on ? FlatStickPointer::A_CLICKS : FlatStickPointer::A_CHOOSES;
    if (!p.on && p.a == FlatStickPointer::A_CLICKS) p.a = FlatStickPointer::A_SPENT;   // the mouse took over
    return p.on && std::fabs(in.ry) > 0.3f ? -in.ry * 10.0f * in.dt : 0.0f;
}

#endif
