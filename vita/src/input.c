/* The buttons that the Vita does not have are the corners of its rear touch
   pad, as in Sony's Remote Play:

       L2 | R2        seen from the front, through the console
       ---+---
       L3 | R3

   A finger counts from where it was put down. One that slides into a corner
   does nothing, so that holding the console is not dangerous. A PlayStation TV
   has no touch pad. Its controllers have the real buttons, and those work as
   well. */
#include <SDL3/SDL.h>
#include <stdlib.h>

static const float WIDE = 0.30f,
                   HIGH =
                       0.40f; /* size of a corner, as a part of the touch pad */
enum { REAR = 2 };            /* SDL's number for it; 1 is the screen */
enum { L2, R2, L3, R3, NOWHERE };
static const int RAW[] = {12, 13, 14,
                          15}; /* the same buttons of a controller, in the order
                                  of SDL's driver for the Vita */
static struct {
  SDL_FingerID id;
  int corner;
} finger[8];

static int corner(float x, float y) {
  if ((x > WIDE && x < 1 - WIDE) || (y > HIGH && y < 1 - HIGH)) return NOWHERE;
  return (y < 0.5f ? L2 : L3) + (x > 0.5f);
}
static bool held(int c) {
  for (int i = 0; i < (int)SDL_arraysize(finger); i++)
    if (finger[i].id && finger[i].corner == c) return true;
  return false;
}

/* L3 and R3 are pressed for the game, so they become events. L2 and R2 are
 * asked for, see below. */
static bool pressed(SDL_Event *e, int c, bool down) {
  int n = 0;
  SDL_JoystickID *pads = SDL_GetGamepads(&n);
  const SDL_JoystickID which = n ? pads[0] : 0;
  SDL_free(pads);
  if (!which) return false;
  const SDL_GamepadButtonEvent b = {
      .type =
          down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP,
      .timestamp = e->tfinger.timestamp,
      .which = which,
      .button = c == L3 ? SDL_GAMEPAD_BUTTON_LEFT_STICK
                        : SDL_GAMEPAD_BUTTON_RIGHT_STICK,
      .down = down};
  e->gbutton = b;
  return true;
}
/* Returns true if the event has become one for the game. */
static bool rear_pad(SDL_Event *e) {
  const SDL_TouchFingerEvent t = e->tfinger;
  if (e->type == SDL_EVENT_FINGER_DOWN) {
    const int c = corner(t.x, t.y);
    if (c == NOWHERE) return false;
    const bool already = held(c);
    for (int i = 0; i < (int)SDL_arraysize(finger); i++)
      if (!finger[i].id) {
        finger[i].id = t.fingerID;
        finger[i].corner = c;
        break;
      }
    return !already && c >= L3 && pressed(e, c, true);
  }
  if (e->type == SDL_EVENT_FINGER_UP || e->type == SDL_EVENT_FINGER_CANCELED)
    for (int i = 0; i < (int)SDL_arraysize(finger); i++)
      if (finger[i].id == t.fingerID) {
        const int c = finger[i].corner;
        finger[i].id = 0;
        return c >= L3 && !held(c) && pressed(e, c, false);
      }
  return false;
}
bool __real_SDL_PollEvent(SDL_Event *e);
bool __wrap_SDL_PollEvent(SDL_Event *e) {
  while (__real_SDL_PollEvent(e))
    if (e->type < SDL_EVENT_FINGER_DOWN ||
        e->type > SDL_EVENT_FINGER_CANCELED || e->tfinger.touchID != REAR ||
        rear_pad(e))
      return true;
  return false;
}

/* The Vita's driver never reports the triggers of the console itself, and SDL
 * then takes them for half pressed. */
Sint16 __real_SDL_GetGamepadAxis(SDL_Gamepad *g, SDL_GamepadAxis a);
Sint16 __wrap_SDL_GetGamepadAxis(SDL_Gamepad *g, SDL_GamepadAxis a) {
  if (a != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && a != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
    return __real_SDL_GetGamepadAxis(g, a);
  const int c = a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? L2 : R2;
  return held(c) || SDL_GetJoystickButton(SDL_GetGamepadJoystick(g), RAW[c])
             ? SDL_JOYSTICK_AXIS_MAX
             : 0;
}
/* SDL does not know what kind of controller this is. It decides about the
 * pictures of the buttons. */
SDL_GamepadType __wrap_SDL_GetGamepadType(SDL_Gamepad *g) {
  (void)g;
  return SDL_GAMEPAD_TYPE_PS3;
}
