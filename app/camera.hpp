// The view of the bench: a camera that circles a point on it.
#pragma once

#include <algorithm>
#include <cmath>

#include <raylib.h>
#include <raymath.h>

struct OrbitCamera {
  float yaw = -0.5f, pitch = 0.8f, distance = 50.0f;
  Vector3 target = {13.0f, 0.0f, 2.5f};
  // Moves the picture up the screen, as a fraction of the distance: makes room for a panel docked below.
  float raise = 0.0f;

  Camera3D view() const {
    const Vector3 offset = {std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
    // Looking at a point nearer the camera puts the bench higher in the frame.
    const Vector3 at = Vector3Add(target, Vector3Scale({std::sin(yaw), 0.0f, std::cos(yaw)}, raise * distance));
    return {Vector3Add(at, Vector3Scale(offset, distance)), at, {0, 1, 0}, 40.0f, CAMERA_PERSPECTIVE};
  }

  void orbit(Vector2 mouseDelta) {
    yaw -= mouseDelta.x * 0.006f;
    pitch = std::clamp(pitch + mouseDelta.y * 0.006f, 0.12f, 1.5f);
  }

  // Home: the view the app starts with.
  void reset() {
    *this = OrbitCamera{};
    distance = 58.0f;
  }
  // Straight down on the board, row 1 at the left, as a plan view.
  void lookFromAbove() {
    yaw = 0.0f;
    pitch = 1.5f;
  }

  void zoom(float wheel) { distance = std::clamp(distance * std::pow(0.9f, wheel), 10.0f, 110.0f); }
};
